#if defined(__3DS__) || defined(__ANDROID__) || defined(RADIO_TEST)
#include "radio_stream.h"
#ifdef __ANDROID__
#include <media/NdkMediaCodec.h>
#endif
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#ifdef __3DS__
#include <3ds.h>
#define sleep_ms(ms) svcSleepThread((ms) * 1000000LL)
#else
#define sleep_ms(ms) usleep((ms) * 1000)
#endif

#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "../third_party/minimp3.h"

void radio_push(RadioAudio *a, const int16_t *mono, int n) {
    if (n < 0 || n > RADIO_QUEUE - a->buffered) return;
    int end = (a->read + a->buffered) % RADIO_QUEUE;
    int first = n < RADIO_QUEUE - end ? n : RADIO_QUEUE - end;
    memcpy(a->queue + end, mono, first * sizeof(*mono));
    memcpy(a->queue, mono + first, (n - first) * sizeof(*mono));
    a->buffered += n;
}

// Fractional queue consumption at Android output rates.
void radio_render_rate(RadioAudio *a, int16_t *out, int frames, int hz) {
    if (a->buffered >= SAMPLER_RATE / 2) a->playing = true;
    if (a->buffered < (frames * SAMPLER_RATE + hz - 1) / hz + 1) a->playing = false;
    if (!a->playing) {
        memset(out, 0, frames * 2 * sizeof(*out));
        return;
    }
    for (int i = 0; i < frames; i++) {
        int v = a->queue[a->read], next = (a->read + 1) % RADIO_QUEUE;
        int x = v + (int)((a->queue[next] - v) * (a->phase / (float)hz));
        *out++ = x;
        *out++ = x;
        a->phase += SAMPLER_RATE;
        if (a->phase < hz) continue;
        a->phase -= hz;
        a->history[a->write] = v;
        if (++a->write == SAMPLER_MAX_FRAMES) a->write = 0;
        if (a->heard < SAMPLER_MAX_FRAMES) a->heard++;
        a->read = next;
        a->buffered--;
    }
}

// The 3DS output rate is twice the sampler rate. Interpolate to stereo.
void radio_render(RadioAudio *a, int16_t *out, int frames) {
    if (a->buffered >= SAMPLER_RATE / 2) a->playing = true;
    if (a->buffered < frames / 2 + 1) a->playing = false;
    if (!a->playing) {
        memset(out, 0, frames * 2 * sizeof(*out));
        return;
    }
    for (int i = 0; i < frames / 2; i++) {
        int v = a->queue[a->read];
        if (++a->read == RADIO_QUEUE) a->read = 0;
        *out++ = v;
        *out++ = v;
        int mid = (v + a->queue[a->read]) / 2;
        *out++ = mid;
        *out++ = mid;
        a->history[a->write] = v;
        if (++a->write == SAMPLER_MAX_FRAMES) a->write = 0;
        if (a->heard < SAMPLER_MAX_FRAMES) a->heard++;
    }
    a->buffered -= frames / 2;
}

int radio_copy(const RadioAudio *a, int16_t *dst, int count) {
    if (count <= 0) return 0;
    if (count > a->heard) count = a->heard;
    int start = (a->write + SAMPLER_MAX_FRAMES - count) % SAMPLER_MAX_FRAMES;
    int first = count < SAMPLER_MAX_FRAMES - start ? count : SAMPLER_MAX_FRAMES - start;
    memcpy(dst, a->history + start, first * sizeof(*dst));
    memcpy(dst + first, a->history, (count - first) * sizeof(*dst));
    return count;
}

static bool ready(int fd, short events, RadioSink s) {
    struct pollfd p = {.fd = fd, .events = events};
    for (int i = 0; i < 200 && !s.cancel(s.context); ++i) {
        int n = poll(&p, 1, 50);
        if (n != 0) return n > 0 && (p.revents & events);
    }
    return false;
}

typedef struct {
#ifdef __ANDROID__
    AMediaCodec *codec;
    int channels, hz;
    uint64_t pts;
#endif
    mp3dec_t decoder;
    unsigned char input[12288];
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME], mono[2400];
    int phase;
    float sum;
} Decoder;

// Integrate each output interval, carrying its partial input across MP3
// frames. One input sample spans SAMPLER_RATE ticks, one output spans hz.
static int convert(Decoder *d, int frames, int channels, int hz) {
    int n = 0;
    for (int i = 0; i < frames; ++i) {
        int sample = d->pcm[i * channels];
        if (channels == 2) sample = (sample + d->pcm[i * 2 + 1]) / 2;
        int left = SAMPLER_RATE;
        while (left > 0) {
            int step = left < hz - d->phase ? left : hz - d->phase;
            d->sum += (float)sample * step;
            d->phase += step;
            left -= step;
            if (d->phase == hz) {
                float v = d->sum / hz;
                d->mono[n++] = v < -32768 ? -32768 : v > 32767 ? 32767 : (int)v;
                d->phase = 0;
                d->sum = 0;
            }
        }
    }
    return n;
}

#ifdef __ANDROID__
// The Rinse feeds carry ADTS AAC. Let Android handle AAC and SBR, then
// send decoded PCM through the same rate converter and history as MP3.
static const char *aac_frame(Decoder *d, RadioSink s, const unsigned char *p, int size) {
    static const int rates[] = {96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000};
    int index = (p[2] >> 2) & 15, channels = ((p[2] & 1) << 2) | (p[3] >> 6);
    if (index >= 12 || channels < 1 || channels > 2) return "Unsupported AAC";
    if (!d->codec) {
        d->codec = AMediaCodec_createDecoderByType("audio/mp4a-latm");
        if (!d->codec) return "AAC unavailable";
        AMediaFormat *fmt = AMediaFormat_new();
        d->channels = channels;
        d->hz = rates[index];
        unsigned char asc[] = {((1 + (p[2] >> 6)) << 3) | (index >> 1), ((index & 1) << 7) | (channels << 3)};
        AMediaFormat_setString(fmt, AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
        AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_SAMPLE_RATE, d->hz);
        AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_CHANNEL_COUNT, channels);
        AMediaFormat_setBuffer(fmt, "csd-0", asc, sizeof(asc));
        media_status_t rc = AMediaCodec_configure(d->codec, fmt, NULL, NULL, 0);
        AMediaFormat_delete(fmt);
        if (rc != AMEDIA_OK || AMediaCodec_start(d->codec) != AMEDIA_OK) return "AAC setup failed";
    }
    for (int attempt = 0; attempt < 100 && !s.cancel(s.context); attempt++) {
        AMediaCodecBufferInfo info;
        ssize_t out;
        while ((out = AMediaCodec_dequeueOutputBuffer(d->codec, &info, 0)) >= 0 ||
               out == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            if (out < 0) {
                AMediaFormat *fmt = AMediaCodec_getOutputFormat(d->codec);
                AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_SAMPLE_RATE, &d->hz);
                AMediaFormat_getInt32(fmt, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &d->channels);
                AMediaFormat_delete(fmt);
                if (d->hz < 8000 || d->channels < 1 || d->channels > 2) return "Unsupported AAC output";
                d->phase = 0;
                d->sum = 0;
                continue;
            }
            size_t cap;
            uint8_t *bytes = AMediaCodec_getOutputBuffer(d->codec, out, &cap);
            if (!bytes || info.offset < 0 || info.size < 0 || (size_t)info.offset + info.size > cap)
                return "Invalid AAC output";
            int stride = 2 * d->channels;
            for (int i = 0; i < info.size / stride; i += 1024) {
                int frames = info.size / stride - i;
                if (frames > 1024) frames = 1024;
                memcpy(d->pcm, bytes + info.offset + i * stride, frames * stride);
                int n = convert(d, frames, d->channels, d->hz);
                while (!s.cancel(s.context) && !s.push(s.context, d->mono, n)) sleep_ms(15);
            }
            AMediaCodec_releaseOutputBuffer(d->codec, out, false);
        }
        ssize_t in = AMediaCodec_dequeueInputBuffer(d->codec, 10000);
        if (in < 0) continue;
        size_t cap;
        uint8_t *bytes = AMediaCodec_getInputBuffer(d->codec, in, &cap);
        int header = p[1] & 1 ? 7 : 9;
        if (!bytes || size <= header || (size_t)(size-header) > cap) return "Bad AAC frame";
        memcpy(bytes, p+header, size-header);
        if (AMediaCodec_queueInputBuffer(d->codec, in, 0, size-header, d->pts, 0) != AMEDIA_OK)
            return "AAC input failed";
        d->pts += 1024000000 / rates[index];
        return NULL;
    }
    return "AAC stalled";
}
#endif

static const char *decode(int fd, RadioSink s, Decoder *d) {
    int used = 0, offset = 0, skipped = 0, rate = 0;
    bool header = true;
#ifdef __ANDROID__
    bool aac = false;
#endif
    mp3dec_init(&d->decoder);
    while (!s.cancel(s.context)) {
        if (used < 4096 || header) {
            if (offset) memmove(d->input, d->input + offset, used);
            offset = 0;
            if (!ready(fd, POLLIN, s)) return "Stream stalled";
            int n = recv(fd, d->input + used, sizeof(d->input) - 1 - used, 0);
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) continue;
            if (n <= 0) return "Station offline";
            used += n;
        }
        if (header) {
            char *buf = (char *)d->input;
            buf[used] = 0;
            char *end = strstr(buf, "\r\n\r\n");
            if (!end) {
                if (used >= 8192) return "Bad station header";
                continue;
            }
            *end = 0;
            char *status = strchr(buf, ' ');
            if (!status || strncmp(status, " 200 ", 5)) return "Need direct MP3 URL";
            for (char *p = buf; (p = strstr(p, "\r\n")); ) {
                p += 2;
#ifdef __ANDROID__
                if (!strncasecmp(p, "content-type: audio/aac", 23)) aac = true;
#endif
                if (!strncasecmp(p, "icy-metaint:", 12) && atoi(p + 12) > 0) return "Metadata unsupported";
                if (!strncasecmp(p, "transfer-encoding:", 18)) return "Need plain MP3";
            }
            header = false;
            offset = end + 4 - buf;
            used -= offset;
            continue;
        }
        if (used < 4096) continue;
#ifdef __ANDROID__
        if (aac) {
            unsigned char *p = d->input + offset;
            int len = ((p[3] & 3) << 11) | (p[4] << 3) | (p[5] >> 5);
            if (p[0] != 255 || (p[1] & 0xf6) != 0xf0 || len < 10 || len > 4093 ||
                p[len] != 255 || (p[len+1] & 0xf6) != 0xf0) {
                offset++;
                used--;
                if (++skipped > 65536) return "No AAC audio";
                continue;
            }
            skipped = 0;
            const char *error = aac_frame(d, s, p, len);
            if (error) return error;
            offset += len;
            used -= len;
            continue;
        }
#endif
        mp3dec_frame_info_t info = {0};
        int frames = mp3dec_decode_frame(&d->decoder, d->input + offset, used, d->pcm, &info);
        int taken = info.frame_bytes > 0 ? info.frame_bytes : 1;
        offset += taken;
        used -= taken;
        if (!frames) {
            if ((skipped += taken) > 65536) return "No MP3 audio";
            continue;
        }
        skipped = 0;
        if (info.hz < 8000 || (rate && rate != info.hz)) return "Unsupported rate";
        rate = info.hz;
        int n = convert(d, frames, info.channels, rate);
        while (!s.cancel(s.context) && !s.push(s.context, d->mono, n)) sleep_ms(15);
    }
    return "Stopped";
}

const char *radio_stream(const char *url, RadioSink sink) {
    if (strncmp(url, "http://", 7) || strpbrk(url, " \r\n\t")) return "HTTP MP3 only";
    const char *path = strchr(url + 7, '/');
    if (!path || path - (url + 7) >= 128) return "Invalid address";
    char host[128], req[512];
    snprintf(host, sizeof(host), "%.*s", (int)(path - url - 7), url + 7);
    int len = snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: VibeMachine/1.0\r\nIcy-MetaData: 0\r\nConnection: close\r\n\r\n", path, host);
    if (len >= sizeof(req)) return "URL too long";
    char *port = strchr(host, ':');
    if (port) *port++ = 0;
    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *list = NULL;
    if (getaddrinfo(host, port ? port : "80", &hints, &list)) return "Check Wi-Fi / DNS";
    const char *err = "Cannot connect";
    int fd = -1;
    for (struct addrinfo *p = list; p && !sink.cancel(sink.context); p = p->ai_next) {
        fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) continue;
        if (fcntl(fd, F_SETFL, O_NONBLOCK) >= 0 &&
            (connect(fd, p->ai_addr, p->ai_addrlen) == 0 ||
             ((errno == EINPROGRESS || errno == EWOULDBLOCK) && ready(fd, POLLOUT, sink)))) {
            int sent = 0;
            while (sent < len && ready(fd, POLLOUT, sink)) {
                int n = send(fd, req + sent, len - sent, 0);
                if (n <= 0) break;
                sent += n;
            }
            if (sent == len) break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(list);
    if (fd >= 0) {
        Decoder *d = calloc(1, sizeof(*d));
        err = d ? decode(fd, sink, d) : "Low memory";
#ifdef __ANDROID__
        if (d && d->codec) {
            AMediaCodec_stop(d->codec);
            AMediaCodec_delete(d->codec);
        }
#endif
        free(d);
        close(fd);
    }
    return err;
}
#endif