// Exclusive 3DS radio. All socket calls and MP3 work stay on a worker.
// The audio thread consumes PCM only. Retuning invalidates the old producer.
#if defined(__3DS__) && !defined(VM_PERF)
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
    if (on) radio_render(&active->audio, dst, frames);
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

static void tune(Radio *r, int index) {
    selected = (index + r->count) % r->count;
    LightLock_Lock(&lock);
    r->selected = selected;
    r->error = NULL;
    // Discard both queues logically. No old station samples survive GRAB.
    r->audio.read = r->audio.write = r->audio.buffered = r->audio.heard = 0;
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

static void label(int x, int y, float scale, uint32_t color, const char *text) {
    ui_text(x, y, scale, rgba(color, 255), C2D_AlignCenter, "%s", text);
}

static void button(int x, int y, int w, int h, uint32_t color, const char *text) {
    const Theme *t = ui_theme();
    sh_card(x, y, w, h, rgba(color, 255), rgba(t->ink, 255), 3);
    label(x + w / 2, y + h / 2 - 10, 0.46f, ink_on(t, color), text);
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
    else if (d.error) snprintf(line, sizeof(line), "%s  /  Y retry", d.error);
    else if (d.buffered) snprintf(line, sizeof(line), "Buffering   %d%%", d.buffered * 100 / (SAMPLER_RATE / 2));
    else snprintf(line, sizeof(line), "Connecting...");
    label(160, 80, 0.44f, t->on_bg, hint ? hint : line);
    for (int i = 0; i < 4; ++i) {
        snprintf(line, sizeof(line), "%d SEC", 1 << i);
        button(10 + i * 76, 109, 69, 32, seconds == (1 << i) ? t->pal[2] : t->card, line);
    }
    button(10, 155, 95, 46, t->card, "B  EXIT");
    button(111, 155, 196, 46, d.heard ? t->pal[0] : t->card, "A   GRAB");
    label(160, 213, 0.36f, t->on_bg, "X  Next favourite       Y  Reconnect");
}

static int listen_ui(Radio *r, C3D_RenderTarget *top, C3D_RenderTarget *right, C3D_RenderTarget *bottom) {
    const char *hint = NULL;
    int hint_frames = 0;
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown();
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
            LightLock_Lock(&lock);
            int n = radio_copy(&r->audio, r->clip, seconds * SAMPLER_RATE);
            LightLock_Unlock(&lock);
            int peak = 0;
            for (int i = 0; i < n; ++i) if (abs(r->clip[i]) > peak) peak = abs(r->clip[i]);
            if (n >= SAMPLER_RATE / 10 && peak >= 300) {
                sampler_normalise(r->clip, n);
                return n;
            }
            hint = n ? "Too quiet or short" : "Wait for audio";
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

bool radio_run(C3D_RenderTarget *top, C3D_RenderTarget *right, C3D_RenderTarget *bottom) {
    if (!g_app.audio_ok || engine_sample_rate() != SAMPLER_RATE * 2) {
        notice("CHECK AUDIO OUTPUT");
        return true;
    }
    if (g_app.mic_rec || g_app.mixdown || g_app.tape.recording || g_app.tape_armed ||
        bounce_state(NULL) != BOUNCE_OFF || g_app.busy || (g_app.seq.playing && g_app.seq.recording)) {
        notice("FINISH RECORDING FIRST");
        return true;
    }
    Radio *r = calloc(1, sizeof(*r));
    void *pool = memalign(4096, SOC_SIZE);
    if (!r || !pool || R_FAILED(socInit(pool, SOC_SIZE))) {
        free(pool);
        free(r);
        notice("RADIO: CHECK WIFI AND MEMORY");
        return true;
    }
    stations(r, RADIO_FILE);
    if (!r->count) stations(r, "romfs:/radio.txt");
    favourites(r, false);
    static bool initialized;
    if (!initialized) {
        LightLock_Init(&lock);
        initialized = true;
    }
    int n = 0;
    Thread thread = NULL;
    if (r->count) {
        tune(r, selected);
        s32 priority = 0x30;
        svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
        thread = threadCreate(worker, r, 96 * 1024, priority, -2, false);
    }
    if (thread) {
        release_all();
        shots_hush();
        if (seq_status().playing) seq_toggle_play();
        tape_play(false);
        LightLock_Lock(&lock);
        active = r;
        __atomic_store_n(&enabled, true, __ATOMIC_RELEASE);
        LightLock_Unlock(&lock);
        n = listen_ui(r, top, right, bottom);
        __atomic_store_n(&r->generation, -1, __ATOMIC_RELEASE);
        LightLock_Lock(&lock);
        __atomic_store_n(&enabled, false, __ATOMIC_RELEASE);
        active = NULL;
        LightLock_Unlock(&lock);
        threadJoin(thread, U64_MAX);
        threadFree(thread);
    } else {
        notice(r->count ? "RADIO WORKER FAILED" : "NO RADIO STATIONS");
    }
    socExit();
    free(pool);
    if (thread && n == 0) notice("RADIO CLOSED");
    if (n > 0) {
        if (use_take(g_app.part, r->clip, n)) {
            ui_key_struck(0, PLAY_NOTE);
            notice("RADIO SAMPLE READY");
        } else notice("SAMPLE LOAD FAILED");
    }
    free(r);
    return n >= 0;
}
#endif
