// Exclusive radio and sample fitting. All socket calls and MP3 work stay on a worker.
// The audio thread consumes PCM only. Retuning invalidates the old producer.
#if (defined(__3DS__) || defined(__ANDROID__)) && !defined(VM_PERF)
#include "controls.h"
#include <3ds.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radio.h"
#include "radio_stream.h"
#include "core.h"
#include "shapes.h"
#include "ui.h"
#include "ui_style.h"

#define MAX_STATIONS 48
#define RADIO_FILE STORAGE_DIR "/radio.txt"
#define FAV_FILE STORAGE_DIR "/radio-favourites.txt"
#define SOC_SIZE (1024 * 1024)
typedef struct {
    char name[21], genre[19], url[256];
    bool fav;
} Station;
typedef struct {
    RadioAudio audio;
#ifdef __3DS__
    Thread thread;
#endif
    void *pool;
    int pad, hz, bpm, beats, source_frames, rendered, preview, phase;
    const int16_t *source;
    const char *hint;
    Station stations[MAX_STATIONS];
    int count, selected, generation;
    const char *error;
    int16_t clip[SAMPLER_MAX_FRAMES];
    float peaks[96];
} Radio;
static int selected, seconds = SAMPLER_SECONDS;
static LightLock lock;
static Radio *active;
static bool enabled;

// Called once per wave buffer. The inactive path is a single flag check.
bool radio_audio(int16_t *dst, int frames) {
    if (!__atomic_load_n(&enabled, __ATOMIC_ACQUIRE)) return false;
    LightLock_Lock(&lock);
    bool on = active != NULL;
    Radio *r = active;
    if (on && r->pad != LIVE_RADIO) {
        for (int i = 0; i < frames; i++) {
            int v = 0;
            if (r->preview >= 0) {
                int p = r->preview;
                v = r->clip[p];
                if (p + 1 < r->rendered)
                    v += (int)((r->clip[p+1] - v) * (r->phase / (float)r->hz));
                r->phase += SAMPLER_RATE;
                if (r->phase >= r->hz) {
                    r->phase -= r->hz;
                    if (++r->preview >= r->rendered) r->preview = -1;
                }
            }
            *dst++ = v;
            *dst++ = v;
        }
    } else if (on) {
#ifdef __ANDROID__
        radio_render_rate(&r->audio, dst, frames, r->hz);
#else
        radio_render(&r->audio, dst, frames);
#endif
    }
    LightLock_Unlock(&lock);
    return on;
}

static void stations(Radio *r, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[320];
    while (r->count < MAX_STATIONS && fgets(line, sizeof(line), f)) {
        if (*line == '#') continue;
        line[strcspn(line, "\r\n")] = 0;
        Station *s = &r->stations[r->count];
        if (sscanf(line, "%20[^|]|%18[^|]|%255s", s->name, s->genre, s->url) == 3 &&
            !strncmp(s->url, "http://", 7)) ++r->count;
    }
    fclose(f);
}

static void favourites(Radio *r, bool save) {
    FILE *f = fopen(FAV_FILE, save ? "w" : "r");
    if (!f) return;
    if (save) {
        for (int k = 0; k < r->count; k++)
            if (r->stations[k].fav) fprintf(f, "%s\n", r->stations[k].url);
    } else {
        char url[256];
        while (fscanf(f, "%255s", url) == 1)
            for (int k = 0; k < r->count; k++)
                if (!strcmp(url, r->stations[k].url)) r->stations[k].fav = true;
    }
    fclose(f);
}

typedef struct { Radio *r; int generation; } Session;
static bool cancelled(void *ptr) {
    Session *s = ptr;
    return __atomic_load_n(&s->r->generation, __ATOMIC_ACQUIRE) != s->generation;
}

static bool enqueue(void *ptr, const int16_t *pcm, int n) {
    Session *s = ptr;
    RadioAudio *a = &s->r->audio;
    LightLock_Lock(&lock);
    bool room = n <= RADIO_QUEUE - a->buffered;
    if (room && !cancelled(ptr)) radio_push(a, pcm, n);
    LightLock_Unlock(&lock);
    return room;
}

static void worker(void *ptr) {
    Radio *r = ptr;
    Session s = {r, 0};
    for (;;) {
        LightLock_Lock(&lock);
        int gen = __atomic_load_n(&r->generation, __ATOMIC_ACQUIRE);
        int index = r->selected;
        LightLock_Unlock(&lock);
        if (gen < 0) return;
        if (gen == s.generation) {
            svcSleepThread(25000000);
            continue;
        }
        s.generation = gen;
        const char *error = radio_stream(r->stations[index].url, (RadioSink){&s, cancelled, enqueue});
        LightLock_Lock(&lock);
        if (!cancelled(&s)) r->error = error;
        LightLock_Unlock(&lock);
    }
}

#ifdef __ANDROID__
// DNS can outlive a screen. On Android the worker owns the allocation
// once the UI has unplugged playback and signalled shutdown.
static void *phone_worker(void *ptr) {
    worker(ptr);
    free(ptr);
    return NULL;
}
#endif

static void tune(Radio *r, int index) {
    selected = (index + r->count) % r->count;
    LightLock_Lock(&lock);
    r->selected = selected;
    r->error = NULL;
    // Discard both queues logically. No old station samples survive GRAB.
    r->hint = NULL;
    r->audio.phase = r->audio.read = r->audio.write = r->audio.buffered = r->audio.heard = 0;
    r->audio.playing = false;
    __atomic_add_fetch(&r->generation, 1, __ATOMIC_RELEASE);
    LightLock_Unlock(&lock);
    memset(r->peaks, 0, sizeof(r->peaks));
}

typedef struct {
    int heard, buffered;
    bool playing;
    const char *error;
} Display;

static Display snapshot(Radio *r) {
    RadioAudio *a = &r->audio;
    LightLock_Lock(&lock);
    Display d = {a->heard, a->buffered, a->playing, r->error};
    for (int i = 0; i < 96; i++) {
        int back = (96 - i) * SAMPLER_MAX_FRAMES / 96;
        int peak = 0;
        if (back <= a->heard) {
            int at = (a->write + SAMPLER_MAX_FRAMES - back) % SAMPLER_MAX_FRAMES;
            for (int j = 0; j < 16; j++) {
                int v = abs(a->history[at]);
                if (v > peak) peak = v;
                at += SAMPLER_MAX_FRAMES / (96 * 16);
                if (at >= SAMPLER_MAX_FRAMES) at -= SAMPLER_MAX_FRAMES;
            }
        }
        r->peaks[i] = peak / 32768.0f;
    }
    LightLock_Unlock(&lock);
    return d;
}

static int grab(Radio *r) {
    LightLock_Lock(&lock);
    int n = radio_copy(&r->audio, r->clip, seconds * SAMPLER_RATE);
    LightLock_Unlock(&lock);
    int peak = 0;
    for (int i = 0; i < n; ++i) if (abs(r->clip[i]) > peak) peak = abs(r->clip[i]);
    if (n >= SAMPLER_RATE / 10 && peak >= 300) {
        sampler_normalise(r->clip, n);
        return n;
    }
    r->hint = n ? "Too quiet or short" : "Wait for audio";
    return 0;
}

static int target_frames(Radio *r, int beats) {
    return (60 * beats * SAMPLER_RATE + r->bpm / 2) / r->bpm;
}

static void fit_select(Radio *r, int beats) {
    if (target_frames(r, beats) > SAMPLER_MAX_FRAMES) {
        r->hint = "Over 8 seconds";
        return;
    }
    LightLock_Lock(&lock);
    r->preview = -1;
    r->rendered = 0;
    LightLock_Unlock(&lock);
    r->beats = beats;
    r->hint = NULL;
}

static int fit_render(Radio *r, bool preview) {
    if (!r->rendered) {
        int n = sampler_stretch(r->source, r->source_frames, r->clip, target_frames(r, r->beats));
        if (!n) return 0;
        LightLock_Lock(&lock);
        r->rendered = n;
        LightLock_Unlock(&lock);
    }
    if (preview) {
        LightLock_Lock(&lock);
        r->preview = r->phase = 0;
        LightLock_Unlock(&lock);
        r->hint = "Preview";
    }
    return r->rendered;
}

static const char *const lengths[] = {"1 beat", "2 beats", "1 bar", "2 bars", "4 bars"};

#ifdef __3DS__
static void label(int x, int y, float scale, uint32_t color, const char *text) {
    ui_text(x, y, scale, rgba(color, 255), C2D_AlignCenter, "%s", text);
}

static void button(int x, int y, int w, int h, uint32_t color, const char *text) {
    const Theme *t = ui_theme();
    sh_card(x, y, w, h, rgba(color, 255), rgba(t->ink, 255), 3);
    label(x + w / 2, y + h / 2 - 10, 0.46f, ink_on(t, color), text);
}

static void action_button(int x, int y, int w, int h, uint32_t color, int action, const char *verb) {
    char text[32];
    snprintf(text, sizeof(text), "%s  %s", controls_short(action), verb);
    const Theme *t = ui_theme();
    sh_card(x, y, w, h, rgba(color, 255), rgba(t->ink, 255), 3);
    label(x + w / 2, y + h / 2 - 8, strlen(text) > 11 ? .37f : .46f, ink_on(t, color), text);
}

static void dial(Radio *r) {
    const Theme *t = ui_theme();
    const Station *s = &r->stations[selected];
    const u32 ink = rgba(t->ink, 255);
    sh_rect(0, 0, 400, 240, rgba(t->bg_a, 255));
    sh_card(15, 15, 366, 205, rgba(t->card, 255), ink, 5);
    label(200, 24, 0.41f, ink_on(t, t->card), "V I B E   /   R A D I O");
    // A short peak meter on either side of the title.
    float level = 0;
    for (int i = 92; i < 96; ++i) if (r->peaks[i] > level) level = r->peaks[i];
    for (int k = 0; k < 10; ++k) {
        u32 c = k < level * 14 ? rgba(t->pal[k < 7 ? 2 : 0], 255) : rgba(t->ink, 45);
        sh_rect(35 + 8 * k, 29, 6, 9, c);
        sh_rect(355 - 8 * k, 29, 6, 9, c);
    }
    sh_card(34, 51, 328, 102, rgba(0x142331, 255), ink, 2);
    label(198, 56, 0.70f, 0xFAEDBD, s->name);
    label(198, 88, 0.44f, 0x84EAC6, s->genre);
    for (int i = 0; i <= 60; ++i) {
        int h = i % 5 ? 7 : 16;
        sh_rect(48 + i * 5, 139 - h, 1, h, rgba(0x84EAC6, 230));
    }
    int x = 48 + (r->count == 1 ? 150 : selected * 300 / (r->count - 1));
    sh_rect(x - 1, 112, 3, 34, rgba(0xFF704D, 255));
    sh_tri(x, 112, 5, 1.57f, rgba(0xFF704D, 255));
    for (int i = 0; i < 96; ++i) {
        float h = 1 + r->peaks[i] * 21;
        uint32_t color = i >= 96 - seconds * 96 / SAMPLER_SECONDS ? t->pal[2] : t->ink;
        sh_rect(55 + i * 3, 185 - h, 2, 2 * h, rgba(color, 255));
    }
}

static void controls(Radio *r, Display d, const char *hint) {
    const Theme *t = ui_theme();
    Station *s = &r->stations[selected];
    sh_rect(0, 0, 320, 240, rgba(t->bg_b, 255));
    char line[64];
    snprintf(line, sizeof(line), "STATION   %02d / %02d", selected + 1, r->count);
    label(160, 7, 0.42f, t->on_bg, line);
    button(10, 33, 47, 36, t->pal[3], "<");
    button(65, 33, 88, 36, t->card, "RANDOM");
    button(161, 33, 92, 36, s->fav ? t->pal[1] : t->card, s->fav ? "FAV ON" : "FAV");
    button(261, 33, 47, 36, t->pal[3], ">");
    if (d.playing) snprintf(line, sizeof(line), "ON AIR   /   %.1f s", d.heard / (float)SAMPLER_RATE);
    else if (d.error) snprintf(line, sizeof(line), "%s  /  %s retry", d.error, controls_short(CTL_Y));
    else if (d.buffered) snprintf(line, sizeof(line), "Buffering   %d%%", d.buffered * 100 / (SAMPLER_RATE / 2));
    else snprintf(line, sizeof(line), "Connecting...");
    label(160, 80, 0.44f, t->on_bg, hint ? hint : line);
    for (int i = 0; i < 4; ++i) {
        snprintf(line, sizeof(line), "%d SEC", 1 << i);
        button(10 + i * 76, 109, 69, 32, seconds == (1 << i) ? t->pal[2] : t->card, line);
    }
    action_button(10, 155, 95, 46, t->card, CTL_B, "EXIT");
    action_button(111, 155, 196, 46, d.heard ? t->pal[0] : t->card, CTL_A, "GRAB");
    snprintf(line, sizeof(line), "%s  Next favourite       %s  Reconnect", controls_name(CTL_X), controls_name(CTL_Y));
    label(160, 213, 0.36f, t->on_bg, line);
}

static int listen_ui(Radio *r, C3D_RenderTarget *top, C3D_RenderTarget *right, C3D_RenderTarget *bottom) {
    const char *hint = NULL;
    int hint_frames = 0;
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = controls_translate(hidKeysDown());
        if (down & KEY_TOUCH) {
            touchPosition tp;
            hidTouchRead(&tp);
            int x = tp.px, y = tp.py;
            if (y >= 30 && y <= 73) {
                if (x < 62) down |= KEY_DLEFT;
                else if (x < 158) down |= KEY_R;
                else if (x < 258) {
                    Station *st = &r->stations[selected];
                    st->fav = !st->fav;
                    favourites(r, true);
                } else down |= KEY_DRIGHT;
            } else if (y >= 105 && y <= 146) {
                if (x >= 7 && x < 311) seconds = 1 << ((x - 7) / 76);
            } else if (y >= 152 && y <= 205) down |= x < 108 ? KEY_B : KEY_A;
        }
        if (down & KEY_B) return 0;
        if (down & (KEY_DLEFT | KEY_DRIGHT | KEY_Y | KEY_R | KEY_X)) hint_frames = 0;
        if (down & KEY_DLEFT) tune(r, selected - 1);
        else if (down & KEY_DRIGHT) tune(r, selected + 1);
        else if (down & KEY_Y) tune(r, selected);
        else if (down & KEY_R) tune(r, selected + 1 + (int)(svcGetSystemTick() % (r->count > 1 ? r->count - 1 : 1)));
        else if (down & KEY_X) {
            int i = 1;
            while (i <= r->count && !r->stations[(selected + i) % r->count].fav) ++i;
            if (i <= r->count) tune(r, selected + i);
            else { hint = "Tap FAV to save a station"; hint_frames = 90; }
        }
        else if (down & KEY_A) {
            int n = grab(r);
            if (n) return n;
            hint = r->hint;
            hint_frames = 60;
        }
        Display display = snapshot(r);
        AudioStats stats = {0};
        ui_update(&g_app, &stats);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TargetClear(top, rgba(0, 255));
        C2D_SceneBegin(top);
        dial(r);
        if (osGet3DSliderState() > 0) {
            C2D_TargetClear(right, rgba(0, 255));
            C2D_SceneBegin(right);
            dial(r);
        }
        C2D_TargetClear(bottom, rgba(0, 255));
        C2D_SceneBegin(bottom);
        controls(r, display, hint_frames ? hint : NULL);
        C3D_FrameEnd(0);
        if (hint_frames) hint_frames--;
    }
    return -1;
}

static int fit_ui(Radio *r, C3D_RenderTarget *top, C3D_RenderTarget *right, C3D_RenderTarget *bottom) {
    const Theme *t = ui_theme();
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = controls_translate(hidKeysDown());
        if (down & KEY_TOUCH) {
            touchPosition p;
            hidTouchRead(&p);
            if (p.py >= 64 && p.py < 113) fit_select(r, 1 << (p.px / 64));
            if (p.py >= 157 && p.py < 210) down |= p.px < 105 ? KEY_B : p.px < 215 ? KEY_X : KEY_A;
        }
        if (down & KEY_B) return 0;
        if (down & KEY_A) return fit_render(r, false);
        if (down & KEY_X) fit_render(r, true);
        AudioStats stats = {0};
        ui_update(&g_app, &stats);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        for (int eye = 0; eye < (osGet3DSliderState() > 0 ? 2 : 1); eye++) {
            C3D_RenderTarget *screen = eye ? right : top;
            C2D_TargetClear(screen, rgba(t->bg_a, 255));
            C2D_SceneBegin(screen);
            label(200, 35, .62f, t->on_bg, "TIME STRETCH");
            char line[64];
            snprintf(line, sizeof(line), "%.2f s   >   %.2f s", (float)r->source_frames / SAMPLER_RATE,
                     (float)target_frames(r, r->beats) / SAMPLER_RATE);
            label(200, 96, .78f, t->on_bg, line);
            label(200, 160, .4f, t->on_bg, r->pad < 0 ? "Apply replaces take and resets trim" : "Apply replaces pad and resets trim + tune");
        }
        C2D_TargetClear(bottom, rgba(t->bg_b, 255));
        C2D_SceneBegin(bottom);
        char line[48];
        snprintf(line, sizeof(line), "FIT TO   /   %d BPM", r->bpm);
        label(160, 18, .49f, t->on_bg, line);
        for (int i = 0; i < 5; i++)
            button(3 + 64*i, 65, 57, 44, r->beats == (1 << i) ? t->pal[2] : t->card,
                   target_frames(r, 1 << i) > SAMPLER_MAX_FRAMES ? "-" : lengths[i]);
        label(160, 122, .4f, t->on_bg, r->hint ? r->hint : "Pitch preserved");
        action_button(6, 160, 94, 44, t->card, CTL_B, "Cancel");
        action_button(110, 160, 98, 44, t->pal[3], CTL_X, "Preview");
        action_button(218, 160, 94, 44, t->pal[0], CTL_A, "Apply");
        C3D_FrameEnd(0);
    }
    return -1;
}
#endif

static Radio *begin_tool(int pad) {
    if (active || !g_app.audio_ok || engine_sample_rate() < SAMPLER_RATE) {
        notice("CHECK AUDIO OUTPUT");
        return NULL;
    }
    if (g_app.mic_rec || g_app.mixdown || g_app.tape.recording || g_app.tape_armed ||
        bounce_state(NULL) != BOUNCE_OFF || g_app.busy || (g_app.seq.playing && g_app.seq.recording)) {
        notice("FINISH RECORDING FIRST");
        return NULL;
    }
    Radio *r = calloc(1, sizeof(*r));
    if (!r) { notice("NOT ENOUGH MEMORY"); return NULL; }
    static bool initialized;
    if (!initialized) { LightLock_Init(&lock); initialized = true; }
    r->pad = pad;
    r->hz = engine_sample_rate();
    if (pad != LIVE_RADIO) {
        r->source = stretch_source(pad, &r->source_frames);
        if (r->source_frames < 64) {
            free(r);
            notice("LOAD A LONGER SAMPLE");
            return NULL;
        }
        r->bpm = g_app.seq.bpm;
        int beats = 1;
        while (beats < 16 && target_frames(r, beats*2) <= SAMPLER_MAX_FRAMES &&
               abs(target_frames(r, beats*2) - r->source_frames) < abs(target_frames(r, beats) - r->source_frames)) beats *= 2;
        fit_select(r, beats);
    } else {
#ifdef __3DS__
        r->pool = memalign(4096, SOC_SIZE);
        if (!r->pool || R_FAILED(socInit(r->pool, SOC_SIZE))) {
            free(r->pool);
            free(r);
            notice("RADIO: CHECK WIFI AND MEMORY");
            return NULL;
        }
#endif
        stations(r, RADIO_FILE);
        if (!r->count) {
#ifdef __ANDROID__
            r->stations[r->count++] = (Station){"Rinse FM", "UK / Underground", "http://admin.stream.rinse.fm/proxy/rinse_uk/stream", false};
            r->stations[r->count++] = (Station){"Kool FM", "Jungle / DnB", "http://admin.stream.rinse.fm/proxy/kool/stream", false};
            stations(r, vm_romfs_path("radio.txt"));
#else
            stations(r, "romfs:/radio.txt");
#endif
        }
        favourites(r, false);
        bool started = false;
        if (r->count) {
            tune(r, selected);
#ifdef __ANDROID__
            pthread_t thread;
            started = pthread_create(&thread, NULL, phone_worker, r) == 0;
            if (started) pthread_detach(thread);
#else
            s32 priority = 0x30;
            svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
            r->thread = threadCreate(worker, r, 96 * 1024, priority, -2, false);
            started = r->thread != NULL;
#endif
        }
        if (!started) {
            notice(r->count ? "RADIO WORKER FAILED" : "NO RADIO STATIONS");
#ifdef __3DS__
            socExit();
#endif
            free(r->pool);
            free(r);
            return NULL;
        }
    }
    release_all();
    shots_hush();
    if (seq_status().playing) seq_toggle_play();
    tape_play(false);
    LightLock_Lock(&lock);
    active = r;
    __atomic_store_n(&enabled, true, __ATOMIC_RELEASE);
    LightLock_Unlock(&lock);
    return r;
}

static void finish_tool(Radio *r, int n) {
    LightLock_Lock(&lock);
    __atomic_store_n(&enabled, false, __ATOMIC_RELEASE);
    active = NULL;
    LightLock_Unlock(&lock);
    if (n > 0) {
        if (r->pad != LIVE_RADIO) notice(stretch_apply(r->pad, r->clip, n) ? "STRETCH APPLIED" : "STRETCH FAILED");
        else if (use_take(g_app.part, r->clip, n)) {
            ui_key_struck(0, PLAY_NOTE);
            notice("RADIO SAMPLE READY");
        } else notice("SAMPLE LOAD FAILED");
    }
    if (r->pad == LIVE_RADIO) {
        __atomic_store_n(&r->generation, -1, __ATOMIC_RELEASE);
#ifdef __3DS__
        threadJoin(r->thread, U64_MAX);
        threadFree(r->thread);
        socExit();
        free(r->pool);
#else
        return;
#endif
    }
    free(r);
}

#ifdef __3DS__
bool radio_run(C3D_RenderTarget *top, C3D_RenderTarget *right, C3D_RenderTarget *bottom, int pad) {
    Radio *r = begin_tool(pad);
    if (!r) return true;
    int n = pad == LIVE_RADIO ? listen_ui(r, top, right, bottom) : fit_ui(r, top, right, bottom);
    finish_tool(r, n);
    return n >= 0;
}
#else
#define FILE_ID 25
void radio_open(int pad) { begin_tool(pad); }
bool radio_active(void) { return active != NULL; }
void radio_cancel(void) { if (active) finish_tool(active, 0); }

void radio_phone(R area) {
    Radio *r = active;
    const Theme *t = ui_theme();
    float cx = area.x + area.w / 2;
    if (area.w > 610) area.x = cx - 305, area.w = 610;
    if (area.h > 480) area.y += (area.h - 480) / 2, area.h = 480;
    card(area, t->card, false);
    area = inset(area, 12);
    u32 ink = opaque(ink_on(t, t->card));
    R head = row(area, 7, 0, 6), title = row(area, 7, 1, 6);
    R dial = row(area, 7, 2, 6), status = row(area, 7, 3, 6);
    R choices = row(area, 7, 4, 6), extra = row(area, 7, 5, 6), actions = row(area, 7, 6, 6);
    if (r->pad != LIVE_RADIO) {
        textf(cx, head.y + head.h/2, 17, ink, CENTER, area.w, "TIME STRETCH   /   %d BPM", r->bpm);
        textf(cx, title.y + title.h/2, 25, ink, CENTER, area.w, "%.2f s  >  %.2f s",
              (float)r->source_frames / SAMPLER_RATE, (float)target_frames(r, r->beats) / SAMPLER_RATE);
        for (int i = 0; i < 5; i++) {
            int beats = 1 << i;
            bool ok = target_frames(r, beats) <= SAMPLER_MAX_FRAMES;
            if (button(ID(i), col(dial, 5, i, 5), hue(2), beats == r->beats ? ON : OFF, ok ? lengths[i] : "-") && ok)
                fit_select(r, beats);
        }
        text(cx, status.y + status.h/2, 15, ink, CENTER, area.w, "Pitch preserved   /   8 s maximum");
        text(cx, extra.y + extra.h/2, 14, ink, CENTER, area.w,
             r->pad < 0 ? "Apply replaces the take and resets trim" : "Apply replaces the pad and resets trim and tune");
        if (button(ID(0), choices, hue(3), ACT, "PREVIEW")) fit_render(r, true);
        if (button(ID(0), col(actions, 2, 0, 6), hue(1), ACT, "CANCEL")) radio_cancel();
        else if (button(ID(0), col(actions, 2, 1, 6), hue(0), ACT, "APPLY")) finish_tool(r, fit_render(r, false));
        return;
    }
    Station *s = &r->stations[selected];
    Display d = snapshot(r);
    if (d.heard >= SAMPLER_RATE / 10 && r->hint && !strcmp(r->hint, "Too quiet or short")) r->hint = NULL;
    textf(cx, head.y + head.h/2, 16, ink, CENTER, area.w, "RADIO   %02d / %02d     %s", selected + 1, r->count, s->genre);
    text(cx, title.y + title.h/2, 26, ink, CENTER, area.w - 106, s->name);
    if (button(ID(0), cut_left(&title, 45, 3), hue(3), ACT, "<")) tune(r, selected-1);
    if (button(ID(0), cut_right(&title, 45, 3), hue(3), ACT, ">")) tune(r, selected+1);
    for (int i = 0; i < 96; i++) {
        float h = 1 + r->peaks[i] * (dial.h - 1);
        sh_rect(dial.x + i*dial.w/96, dial.y + (dial.h-h)/2, dial.w/96*.7f, h,
                i >= 96 - seconds*12 ? opaque(hue(0)) : ink);
    }
    char line[64];
    snprintf(line, sizeof(line), "ON AIR    %.1f s", d.heard / (float)SAMPLER_RATE);
    text(cx, status.y + status.h/2, 16, ink, CENTER, area.w, r->hint ? r->hint : d.playing ? line :
         d.error ? d.error : d.buffered ? "Buffering..." : "Connecting...");
    for (int i = 0; i < 4; i++) {
        snprintf(line, sizeof(line), "%d SEC", 1 << i);
        if (button(ID(i), col(choices, 4, i, 6), hue(2), seconds == (1 << i) ? ON : OFF, line)) seconds = 1 << i;
    }
    if (button(ID(0), col(extra, 4, 0, 6), hue(4), ACT, "RANDOM"))
        tune(r, selected + 1 + (int)(svcGetSystemTick() % (r->count > 1 ? r->count-1 : 1)));
    if (button(ID(0), col(extra, 4, 1, 6), hue(1), s->fav ? ON : OFF, "FAV")) {
        s->fav = !s->fav;
        favourites(r, true);
        r->hint = NULL;
    }
    if (button(ID(0), col(extra, 4, 2, 6), hue(1), ACT, "NEXT FAV")) {
        int i = 1;
        while (i <= r->count && !r->stations[(selected+i) % r->count].fav) i++;
        if (i <= r->count) tune(r, selected+i);
        else r->hint = "Tap FAV to save a station";
    }
    if (button(ID(0), col(extra, 4, 3, 6), hue(3), ACT, "RETRY")) tune(r, selected);
    if (button(ID(0), col(actions, 2, 0, 6), hue(1), ACT, "EXIT")) radio_cancel();
    else if (button(ID(0), col(actions, 2, 1, 6), hue(0), d.heard ? ACT : OFF, "GRAB") && d.heard) {
        int n = grab(r);
        if (n) finish_tool(r, n);
    }
}
#endif
#endif
