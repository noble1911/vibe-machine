// core.c -- see core.h.

#include "core.h"

#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "click.h"
#include "controls.h"
#include "dice.h"
#include "grooves.h"
#include "engine.h"
#include "mic.h"
#include "music.h"
#include "presets.h"
#include "sampler.h"
#include "samples.h"
#include "seq.h"
#include "songs.h"
#include "storage.h"
#include "tape.h"
#include "ui.h"
#include "wav.h"

#define FLASH_FRAMES 6  // keys light up when the sequencer hits them

// What each source (core.h) is holding.
typedef struct {
    int key;  // -1 when idle
    int synth;
    bool arp;  // feeding the arpeggiator rather than sounding itself
    int part;  // the part it was played on (for live recording)
    int count;
    int notes[MUSIC_MAX_NOTES];
} Held;

static Held s_held[NUM_SOURCES];
AppState g_app;
static int s_theme;
static SeqNote s_last_note = {0, 1, {MUSIC_ROOT}};  // painted into the synth row
static uint32_t s_seen_fired;
static int s_flash[MUSIC_KEYS];

static void options_changed(void);
void theme_step(int dir) {
    const int n = ui_theme_count();
    s_theme = (s_theme + dir + n) % n;
    ui_set_theme(s_theme);
    options_changed();
}
int theme_next(void) {
    theme_step(1);
    return s_theme;
}

// --------------------------------------------------------------- notes ----

// Scroll the piano roll (if needed) so `pitch` is on screen.
static void roll_show_pitch(int pitch) {
    int row = music_roll_row(pitch, g_app.roll_chromatic);
    if (row < g_app.roll_scroll) g_app.roll_scroll = row;
    if (row >= g_app.roll_scroll + g_app.roll_rows) g_app.roll_scroll = row - g_app.roll_rows + 1;
}

// The arpeggiator plays whatever is held for it, across every source.
static void arp_update(void) {
    int notes[NUM_SOURCES * MUSIC_MAX_NOTES], n = 0;
    for (int s = 0; s < NUM_SOURCES; s++)
        if (s_held[s].key >= 0 && s_held[s].arp)
            for (int i = 0; i < s_held[s].count; i++) notes[n++] = s_held[s].notes[i];
    seq_arp_hold(g_app.part, notes, n);
}

void source_release(int src) {
    Held *h = &s_held[src];
    if (h->key < 0) return;
    if (h->arp) {  // it was the arpeggiator's to play
        h->key = -1;
        h->count = 0;
        h->arp = false;
        arp_update();
        return;
    }
    engine_batch_begin();
    for (int i = 0; i < h->count; i++) engine_note_off(h->synth, h->notes[i]);
    engine_batch_end();
    if (h->synth != SYNTH_DRUMS) {  // a live-recorded note is as long as you held it
        SeqNote n = {(int8_t)h->key, (uint8_t)h->count, {0}};
        for (int i = 0; i < h->count && i < MUSIC_MAX_NOTES; i++) n.notes[i] = (uint8_t)h->notes[i];
        seq_record_release(h->part, &n);
    }
    h->key = -1;
    h->count = 0;
}

int source_key(int src) { return s_held[src].key; }

bool shots_on_keys(void) {
    if (g_app.mode != PLAY_NOTE) return false;
    if (g_app.page == PAGE_SYNTH) return g_app.shots_view;
    return g_app.page == PAGE_SEQ && g_app.lanes_view && !g_app.arr_view && !g_app.groove_view && !g_app.quant_view;
}

void source_press(int src, int key) {
    if (shots_on_keys()) {  // (it plays to its end: letting go does nothing)
        source_release(src);
        if (!g_app.mic_rec) g_app.shot_sel = key;
        shot_hear(key);
        return;
    }
    int notes[MUSIC_MAX_NOTES];
    const int n = music_key_notes(key, g_app.mode, g_app.octave, notes);
    source_play(src, key, g_app.mode, notes, n);
}

void source_play(int src, int key, PlayMode mode, const int *notes, int count) {
    source_release(src);
    Held *h = &s_held[src];
    h->key = key;
    h->synth = mode == PLAY_DRUM ? SYNTH_DRUMS : part_synth(g_app.part);
    h->part = g_app.part;
    h->count = count;
    for (int i = 0; i < count && i < MUSIC_MAX_NOTES; i++) h->notes[i] = notes[i];
    h->arp = g_app.arp.on && mode != PLAY_DRUM;
    if (h->arp) {  // the arpeggiator plays it (and records it, if recording)
        arp_update();
        if (g_app.roll_view && g_app.page == PAGE_SEQ && h->count > 0) roll_show_pitch(h->notes[0]);
        ui_key_struck(key, mode);
        SeqNote n = {(int8_t)key, (uint8_t)h->count, {0}};
        for (int i = 0; i < h->count; i++) n.notes[i] = (uint8_t)h->notes[i];
        s_last_note = n;
        return;
    }
    float velocity = mode == PLAY_DRUM ? 1.0f : 0.8f;
    engine_batch_begin();  // a chord's notes together
    for (int i = 0; i < h->count; i++) engine_note_on(h->synth, h->notes[i], velocity);
    engine_batch_end();
    if (h->synth == SYNTH_DRUMS && key >= 0 && key < DRUM_LANES) g_app.drum_flash[key] = 8;
    if (g_app.roll_view && g_app.page == PAGE_SEQ && h->synth != SYNTH_DRUMS && h->count > 0)
        roll_show_pitch(h->notes[0]);  // bring what you play into view
    ui_key_struck(key, mode);

    // Remember it for painting into the grid, and record it if armed.
    if (mode == PLAY_DRUM) {
        seq_record_drum(key);
    } else {
        SeqNote n = {(int8_t)key, (uint8_t)h->count, {0}};
        for (int i = 0; i < h->count; i++) n.notes[i] = (uint8_t)h->notes[i];
        s_last_note = n;
        seq_record_synth(g_app.part, &n);
    }
}

void release_all(void) {
    for (int s = 0; s < NUM_SOURCES; s++) source_release(s);
}

// Juno patches carry their own EQ/chorus settings, so after any sound or
// patch load the SOUND sliders are sent again to keep what's on screen true.
static void reapply_params(void) {
    for (int i = 0; i < PARAM_COUNT; i++) engine_set_param((EngineParam)i, g_app.params[i]);
}

void set_macro(int m, float v) {
    if (fabsf(v - g_app.macro[m]) < 0.01f) return;
    g_app.macro[m] = v;
    engine_set_macro(g_app.part, g_app.sound, m, v);
}

// The song's key, and the arpeggiator's settings.
static void set_key(int root, int scale) {
    release_all();  // held notes belong to the old key
    music_set_key(root, scale);
    g_app.key_root = music_root();
    g_app.key_scale = music_scale();
}

void set_arp(const SeqArp *a) {
    release_all();
    seq_arp_hold(g_app.part, NULL, 0);
    g_app.arp = *a;
    if (g_app.arp.mode >= ARP_MODES) g_app.arp.mode = ARP_UP;
    if (g_app.arp.rate >= ARP_RATES) g_app.arp.rate = ARP_16TH;
    if (g_app.arp.octaves < 1 || g_app.arp.octaves > 2) g_app.arp.octaves = 1;
    seq_set_arp(&g_app.arp);
}

static int move_slice_note(int pitch, void *from) {
    return sampler_slice_note_moved(pitch, ((const int *)from)[0], ((const int *)from)[1]);
}

// The KEY stickers. Notes already written stay where they are -- except a
// chopped SAMPLER part's: those name slices (by scale degree), so they move to
// the same degrees in the new key and a programmed break keeps playing the
// same slices (while the keys still walk through them in any key).
static void sync_part_out(void);
void change_key(int root, int scale) {
    int from[2] = {g_app.key_root, g_app.key_scale};
    set_key(root, scale);
    sync_part_out();
    uint8_t parts = 0;
    for (int k = 0; k < PARTS; k++)
        if (g_app.parts[k].sound == sound_sampler_index() && g_app.sample_edit[k].slices) parts |= (uint8_t)(1u << k);
    if (parts) seq_map_pitches(parts, move_slice_note, from);
}

void sound_row(int hit) {
    SeqArp a = g_app.arp;
    switch (hit) {
        case SND_HIT_ROOT_DOWN: change_key(g_app.key_root + 11, g_app.key_scale); break;
        case SND_HIT_ROOT_UP: change_key(g_app.key_root + 1, g_app.key_scale); break;
        case SND_HIT_SCALE_PREV: change_key(g_app.key_root, (g_app.key_scale + MUSIC_SCALES - 1) % MUSIC_SCALES); break;
        case SND_HIT_SCALE_NEXT: change_key(g_app.key_root, (g_app.key_scale + 1) % MUSIC_SCALES); break;
        case SND_HIT_ARP_ON: a.on = !a.on; set_arp(&a); break;
        case SND_HIT_ARP_MODE: a.mode = (uint8_t)((a.mode + 1) % ARP_MODES); set_arp(&a); break;
        case SND_HIT_ARP_RATE: a.rate = (uint8_t)((a.rate + 1) % ARP_RATES); set_arp(&a); break;
        case SND_HIT_ARP_OCT: a.octaves = a.octaves == 1 ? 2 : 1; set_arp(&a); break;
        case SND_HIT_OCT_UP: if (g_app.octave < MUSIC_OCTAVE_MAX) g_app.octave++; break;
        case SND_HIT_OCT_DOWN: if (g_app.octave > MUSIC_OCTAVE_MIN) g_app.octave--; break;
        default: break;
    }
}

// ----------------------------------------------------------------- EDIT ----

PartEdit *part_edit(void) { return &g_app.parts[g_app.part].pe; }
static uint32_t s_edit_key[PARTS];  // the structure each part's patch was loaded with

void upload_wave(int part) {
    static int16_t cycle[DRAW_CYCLE];
    DrawWave *w = &g_app.parts[part].wave;
    bool empty = true;
    for (int i = 0; i < DRAW_POINTS; i++) empty = empty && w->pt[i] == 0;
    if (empty) draw_preset(w, 1);  // a saw to start from
    draw_render(w, cycle);
    engine_load_wave(part, cycle, DRAW_CYCLE);
}

// Send the current part's sound again: patch, macros, then the EDIT layer
// on top (so the edit wins where both touch the same thing).
static void reload_sound(void) {
    const SynthEdit *e = &part_edit()->cur;
    const bool custom = g_app.sound == sound_crew_index();
    if (custom) {
        if (crew_empty(part_crew())) crew_stock(0, part_crew());
        // Allocation and wavetable generation must precede the batch lock.
        if (!engine_prepare_crew(g_app.part, part_crew())) notice("LOW MEMORY: CHECK SYNTH");
    }
    engine_batch_begin();
    engine_load_sound(g_app.part, g_app.sound, g_app.patch, e);
    if (custom) engine_load_crew(g_app.part, part_crew());
    s_edit_key[g_app.part] = sound_edit_key(g_app.sound, e);
    if (g_app.sound == sound_draw_index()) upload_wave(g_app.part);
    for (int m = 0; m < SOUND_MACROS; m++) engine_set_macro(g_app.part, g_app.sound, m, g_app.macro[m]);
    engine_apply_edit(g_app.part, e);
    reapply_params();
    engine_batch_end();
}

// The EDIT layer changed: live, unless MONO / UNISON / the LFO's extra
// oscillator changed the patch's shape (then it's reloaded, notes let go).
void apply_edit(void) {
    const SynthEdit *e = &part_edit()->cur;
    if (sound_edit_key(g_app.sound, e) != s_edit_key[g_app.part]) {
        release_all();
        reload_sound();
    } else {
        engine_apply_edit(g_app.part, e);
    }
}

static void edit_reset_sound(void) {
    float d[ED_PARAMS];
    sound_edit_defaults(g_app.sound, d);
    PartEdit *pe = part_edit();
    edit_reset(&pe->cur, d);
    pe->snap[0] = pe->snap[1] = pe->cur;
    pe->snaps = 0;
    pe->morph = 0.0f;
}

// What each part last had on each sound (patch, macros, EDIT), so stepping
// to another sound -- a stray SELECT, the circle pad -- and back finds it
// as you left it. For this session only: a song keeps each part's current
// sound, as before; loading one (or a new song) starts this afresh.
#define SOUND_MEMORY 24  // at least sound_count()
typedef struct {
    bool kept;
    int patch;
    float macro[SOUND_MACROS];
    PartEdit pe;
} SoundMemory;
static SoundMemory s_sound_mem[PARTS][SOUND_MEMORY];

static void forget_sounds(void) { memset(s_sound_mem, 0, sizeof(s_sound_mem)); }

void select_sound(int index) {
    int n = sound_count();
    index = ((index % n) + n) % n;
    const Sound *snd = sound_get(index);
    release_all();
    if (g_app.sound >= 0 && g_app.sound < SOUND_MEMORY) {  // the one it's leaving, as it is
        SoundMemory *m = &s_sound_mem[g_app.part][g_app.sound];
        m->kept = true;
        m->patch = g_app.patch;
        memcpy(m->macro, g_app.macro, sizeof(m->macro));
        m->pe = *part_edit();
    }
    g_app.sound = index;
    if (index == SOUND_CREW) g_app.edit_view = false;
    g_app.syn_page = index / SOUNDS_PER_PAGE;  // the tiles show the page it's on
    const SoundMemory *m = index < SOUND_MEMORY ? &s_sound_mem[g_app.part][index] : NULL;
    if (m && m->kept) {  // back to a sound this part has had: as it was left
        g_app.patch = m->patch;
        memcpy(g_app.macro, m->macro, sizeof(g_app.macro));
        *part_edit() = m->pe;
    } else {  // a sound it hasn't had starts as designed
        if (snd->kind == SOUND_BANK) g_app.patch = snd->bank_first;
        for (int k = 0; k < SOUND_MACROS; k++) g_app.macro[k] = snd->macro_default[k];
        edit_reset_sound();
    }
    reload_sound();
}

// Step through the current BANK sound's patches (wrapping inside the bank).
void change_patch(int patch) {
    const Sound *snd = sound_get(g_app.sound);
    if (snd->kind != SOUND_BANK) return;
    int first = snd->bank_first, n = snd->bank_count;
    patch = first + (((patch - first) % n) + n) % n;
    release_all();
    g_app.patch = patch;
    reload_sound();  // keeps the EDIT layer: try the same shaping on another patch
}

// ---------------------------------------------------------------- parts ----

// Part 1 JUNO, part 2 PLUCK, part 3 BELL: three different voices to start.
static const int kPartDefault[PARTS] = {0, 2, 4};

static void sync_part_out(void) {  // working copy -> the part's table
    PartState *ps = &g_app.parts[g_app.part];
    ps->sound = g_app.sound;
    ps->patch = g_app.patch;
    memcpy(ps->macro, g_app.macro, sizeof(ps->macro));
}

// Make `part` the one the keys, roll and SYNTH page work on. Each part's
// synth keeps its own sound, so nothing reloads.
void switch_part(int part) {
    if (part < 0 || part >= PARTS) return;
    sync_part_out();
    release_all();
    g_app.part = part;
    const PartState *ps = &g_app.parts[part];
    g_app.sound = ps->sound;
    if (ps->sound == SOUND_CREW) g_app.edit_view = false;
    g_app.syn_page = ps->sound / SOUNDS_PER_PAGE;
    g_app.patch = ps->patch;
    memcpy(g_app.macro, ps->macro, sizeof(g_app.macro));
}

// Load a sound (patch and macros optional) onto a part.
static void load_part(int part, int sound, int patch, const float *macro, const PartEdit *pe, const DrawWave *wave) {
    switch_part(part);
    select_sound(sound);
    const Sound *snd = sound_get(g_app.sound);
    bool again = false;
    if (snd->kind == SOUND_BANK && patch >= snd->bank_first && patch < snd->bank_first + snd->bank_count) {
        g_app.patch = patch;
        again = true;
    }
    if (macro) {
        memcpy(g_app.macro, macro, sizeof(g_app.macro));
        again = true;
    }
    if (pe) {
        *part_edit() = *pe;
        edit_clamp(&part_edit()->cur);
        edit_clamp(&part_edit()->snap[0]);
        edit_clamp(&part_edit()->snap[1]);
        again = true;
    }
    if (wave) {
        g_app.parts[part].wave = *wave;
        again = true;
    }
    if (again) reload_sound();
    sync_part_out();
}

// --------------------------------------------------------- MY SYNTHS ----

void crew_apply(void) {
    crew_clamp(part_crew());
    if (g_app.sound == sound_crew_index()) {
        if (!engine_prepare_crew(g_app.part, part_crew())) notice("LOW MEMORY: CHECK SYNTH");
        engine_load_crew(g_app.part, part_crew());
    }
}

// Undo: the crew as it was, a few steps back (of the part they were on).
#define CREW_UNDO 24
static Crew s_cundo[CREW_UNDO], s_credo[CREW_UNDO];
static int s_cundo_n, s_credo_n, s_cundo_part;

static void crew_undo_forget(void) { s_cundo_n = s_credo_n = 0; }
static void crew_push(Crew *list, int *n, const Crew *c) {
    if (*n == CREW_UNDO) memmove(list, list + 1, sizeof(Crew) * (size_t)--*n);
    list[(*n)++] = *c;
}
void crew_before_edit(void) {
    if (s_cundo_part != g_app.part) crew_undo_forget();
    s_cundo_part = g_app.part;
    crew_push(s_cundo, &s_cundo_n, part_crew());
    s_credo_n = 0;
}
void crew_edit_end(void) {
    if (s_cundo_n && s_cundo_part == g_app.part && memcmp(&s_cundo[s_cundo_n - 1], part_crew(), sizeof(Crew)) == 0) s_cundo_n--;
}
bool crew_undo_any(bool redo) { return s_cundo_part == g_app.part && (redo ? s_credo_n : s_cundo_n) > 0; }
void crew_undo_step(bool redo) {
    if (!crew_undo_any(redo)) return;
    const Crew now = *part_crew();
    *part_crew() = redo ? s_credo[--s_credo_n] : s_cundo[--s_cundo_n];
    redo ? crew_push(s_cundo, &s_cundo_n, &now) : crew_push(s_credo, &s_credo_n, &now);
    crew_apply();
}

static void crew_put(const Crew *c) {
    crew_before_edit();
    *part_crew() = *c;
    crew_edit_end();
    crew_apply();
}
void crew_new(void) {
    Crew c;
    crew_blank(&c);
    crew_put(&c);
}
void crew_roll(void) {
    Crew c;
    memset(&c, 0, sizeof(c));
    const uint32_t seed = (uint32_t)svcGetSystemTick() * 2654435761u + g_app.frame;
    char name[SONG_NAME_MAX + 1];
    song_random_name(seed, name);
    snprintf(c.name, CREW_NAME + 1, "%s", name);
    crew_surprise(&c, seed);
    crew_put(&c);
}

#define SYNTHS_ROOT STORAGE_DIR "/synths"
#define SYNTH_EXT ".vsy"
static Crew s_synths[SYNTHS_MAX + 16];
static char s_synth_file[SYNTHS_MAX][64];  // (what each of yours is in: a name may have been cut short)

static void synth_path(const char *name, char *path, size_t len) {
    char file[64];
    sample_file_for_ext(name, SYNTH_EXT, file, sizeof(file));
    sample_path(SYNTHS_ROOT, file, path, len);
}

void synths_open(void) {
    static SampleFile files[SYNTHS_MAX];
    const int n = sample_list_ext(SYNTHS_ROOT, SYNTH_EXT, files, SYNTHS_MAX);
    g_app.synths = s_synths;
    g_app.synth_count = 0;
    for (int i = 0; i < n; i++) {
        char path[160];
        sample_path(SYNTHS_ROOT, files[i].file, path, sizeof(path));
        Crew *c = &s_synths[g_app.synth_count];
        if (!crew_load_file(path, c)) continue;
        memset(c->name, 0, sizeof(c->name));  // (it's called what its file is)
        snprintf(c->name, CREW_NAME + 1, "%s", files[i].name);
        memcpy(s_synth_file[g_app.synth_count], files[i].file, sizeof(files[i].file));
        g_app.synth_count++;
    }
    g_app.synth_yours = g_app.synth_count;
    for (int i = 0; i < crew_stock_count() && i < 16; i++) crew_stock(i, &s_synths[g_app.synth_count++]);
}

void synth_use(int i) {
    if (i >= 0 && i < g_app.synth_count) crew_put(&g_app.synths[i]);
}

static int synth_find(const char *name) {
    for (int i = 0; i < g_app.synth_yours; i++)
        if (strcmp(g_app.synths[i].name, name) == 0) return i;
    return -1;
}
bool synth_named(const char *name) { return synth_find(name) >= 0; }
bool synth_kept(void) {
    for (int i = 0; i < g_app.synth_count; i++)
        if (memcmp(&g_app.synths[i], part_crew(), sizeof(Crew)) == 0) return true;
    return false;
}

static bool synth_write(const Crew *c) {
    char path[160];
    mkdir(SYNTHS_ROOT, 0777);
    synth_path(c->name, path, sizeof(path));
    if (synth_find(c->name) < 0 && g_app.synth_yours >= SYNTHS_MAX) {
        notice("THE LIST IS FULL");
        return false;
    }
    if (!crew_save(path, c)) {
        notice("SAVE FAILED");
        return false;
    }
    synths_open();
    return true;
}
static void synth_call(Crew *c, const char *name) {
    memset(c->name, 0, sizeof(c->name));
    snprintf(c->name, CREW_NAME + 1, "%s", name);
    for (size_t n = strlen(c->name); n && c->name[n - 1] == ' '; n--) c->name[n - 1] = '\0';  // (cut at a space)
}

void synth_keep(const char *name) {
    if (!name[0]) return;
    Crew c = *part_crew();
    synth_call(&c, name);
    if (!synth_write(&c)) return;
    *part_crew() = c;
    notice("SYNTH SAVED");
}
bool synth_rename(int i, const char *name) {
    if (i < 0 || i >= g_app.synth_yours || !name[0]) return false;
    Crew c = g_app.synths[i];
    char was[160];
    sample_path(SYNTHS_ROOT, s_synth_file[i], was, sizeof(was));
    const bool here = memcmp(&c, part_crew(), sizeof(Crew)) == 0;
    const char *old = g_app.synths[i].name;
    synth_call(&c, name);
    if (strcmp(old, c.name) == 0) return true;
    if (synth_named(c.name)) {
        notice("THERE'S ONE CALLED THAT");
        return false;
    }
    if (!synth_write(&c)) return false;
    storage_remove(was);
    synths_open();
    if (here) *part_crew() = c;
    return true;
}
bool synth_copy(int i) {
    if (i < 0 || i >= g_app.synth_count) return false;
    Crew c = g_app.synths[i];
    char base[CREW_NAME + 1];
    snprintf(base, sizeof(base), "%.*s", CREW_NAME - 3, c.name);
    for (int n = 2; n < 100; n++) {
        char name[CREW_NAME + 8];
        snprintf(name, sizeof(name), "%s %d", base, n);
        synth_call(&c, name);
        if (!synth_named(c.name)) return synth_write(&c);
    }
    return false;
}
void synth_delete(int i) {
    if (i < 0 || i >= g_app.synth_yours) return;
    char path[160];
    sample_path(SYNTHS_ROOT, s_synth_file[i], path, sizeof(path));
    storage_remove(path);
    synths_open();
}

static void default_parts(void) {
    memset(g_app.crew, 0, sizeof(g_app.crew));
    crew_undo_forget();
    for (int k = PARTS - 1; k >= 0; k--) {
        load_part(k, kPartDefault[k], -1, NULL, NULL, NULL);
        upload_wave(k);
        seq_set_part_mute(k, false);
    }
    forget_sounds();  // a new song: nothing from the last one comes back
}

// ---------------------------------------------------------------- MIX ----
// Mutes live in the sequencer (so a muted part's notes aren't even sent);
// solos and the strips' settings live here. Both reach the engine through
// mix_apply().

#define ALL_STRIPS ((1u << MIX_STRIPS) - 1)
static int bounce_solo(void);  // the parts it is, as bits, or 0
static SeqTaped taped_now(void);
static void push_taped(void);
static uint8_t s_mix_audible = 0xFF;  // what the engine was last told

bool mix_audible(int k) {
    if (bounce_solo()) return (bounce_solo() >> k) & 1;
    if ((seq_status().muted >> k) & 1u) return false;
    return g_app.mix_solo == 0 || ((g_app.mix_solo >> k) & 1u);
}

void mix_apply(int k) { engine_set_strip(k, &g_app.mix[k], mix_audible(k)); }

static void mix_apply_all(void) {
    s_mix_audible = 0;
    for (int k = 0; k < MIX_STRIPS; k++) {
        mix_apply(k);
        if (mix_audible(k)) s_mix_audible |= (uint8_t)(1u << k);
    }
}

// A new song's strip: as mixer_strip_default(), except that the drums stay
// out of the echo and get just a little reverb.
static void strip_default(int k, MixStrip *s) {
    mixer_strip_default(s);
    if (k == MIX_SHOTS) mixer_shots_default(s);
    if (k == MIX_DRUMS) {
        s->knob[MIX_ECHO] = 0.0f;
        s->knob[MIX_VERB] = 0.3f;
    }
}

static void mix_default(void) {
    for (int k = 0; k < MIX_STRIPS; k++) strip_default(k, &g_app.mix[k]);
    g_app.mix_solo = 0;
    seq_set_part_mute(MIX_DRUMS, false);
    seq_set_part_mute(MIX_SHOTS, false);
    mix_apply_all();
}

// Once a frame: mutes change from several places (here, the SYNTH page's
// part stickers, loading a song), so notice and pass them on; and run the
// meters.
static void mix_update(void) {
    uint8_t mask = 0;
    for (int k = 0; k < MIX_STRIPS; k++)
        if (mix_audible(k)) mask |= (uint8_t)(1u << k);
    if (mask != s_mix_audible) mix_apply_all();
    for (int k = 0; k < MIX_STRIPS; k++) {
        float m = sqrtf(mixer_peak(k) / 10.0f);  // ~10 is full scale at the default volume
        if (m > 1.0f) m = 1.0f;
        float fall = g_app.mix_meter[k] * 0.88f;
        g_app.mix_meter[k] = m > fall ? m : fall;
    }
}

void mix_mute(int k) {
    const SeqStatus st = seq_status();
    const uint8_t bit = (uint8_t)(1u << k);
    if (!((st.muted_by_hand | st.taped) & bit)) {
        seq_set_part_mute(k, true);
        return;
    }
    seq_set_part_mute(k, false);
    if (!(st.taped & bit)) return;
    // The tape plays it: the live one as well, from now on.
    for (int t = 0; t < TAPE_TRACKS; t++)
        if (g_app.tape_on[t].parts & bit) g_app.tape_on[t].live |= bit;
    push_taped();
}
void mix_solo(int k) { g_app.mix_solo ^= (uint8_t)(1u << k); }

float mix_default_value(int k, int grab) {
    MixStrip d;
    strip_default(k, &d);
    return grab == MIX_GRAB_FADER ? d.level : d.knob[grab - MIX_GRAB_KNOB];
}

float *mix_value(int k, int grab) {
    return grab == MIX_GRAB_FADER ? &g_app.mix[k].level : &g_app.mix[k].knob[grab - MIX_GRAB_KNOB];
}

// --------------------------------------------------------------- TAPE ----

static float s_tape_speed = 1.0f;

static struct {  // the bounce under way
    bool on, merge, running;
    bool all;  // everything, not just some parts
    int track, slot, bars, frames;
    uint8_t parts;   // what plays in it
    uint8_t tapes;   // ...and the tape tracks
    bool was_muted;  // the track it goes to
} s_bnc;

static void restart_sequencer(void) {
    if (g_app.seq.playing) seq_toggle_play();
    seq_toggle_play();  // starts again from step 1
}

// START. With SEQ LINK on, the tape rolls with the beat (from the top, as
// the sequencer does), so taped layers play along.
void start_pressed(void) {
    if (s_bnc.on) {
        bounce_cancel();
        return;
    }
    const bool play = !seq_status().playing;
    seq_toggle_play();
    if (!g_app.tape_link) return;
    if (play) {
        tape_rewind();
        tape_play(true);
    } else {
        tape_play(false);
    }
}

void tape_speed(float speed) {
    s_tape_speed = speed;
    tape_set_speed(speed);
}
float tape_speed_now(void) { return s_tape_speed; }

void tape_button(int hit) {
    if (s_bnc.on) {  // any of them ends a bounce
        bounce_cancel();
        return;
    }
    switch (hit) {
        case TAPE_HIT_REW:
            tape_rewind();
            if (g_app.tape_link && g_app.seq.playing) restart_sequencer();
            break;
        case TAPE_HIT_PLAY: {
            bool play = !g_app.tape.playing;
            tape_play(play);
            // Linked, the tape and the sequencer start together on the same
            // audio block, so recordings land on the beat.
            if (g_app.tape_link) {
                if (play) restart_sequencer();
                else if (g_app.seq.playing) seq_toggle_play();
            }
            break;
        }
        case TAPE_HIT_REC:
            g_app.tape_armed = !g_app.tape_armed;
            tape_record(g_app.tape_armed);
            break;
        case TAPE_HIT_LINK:
            g_app.tape_link = !g_app.tape_link;
            break;
        default: break;
    }
}

void tape_where(int *bar, int *beat) {
    const TapeStatus *tp = &g_app.tape;
    const float beats = tp->bar > 0.0f ? tp->seconds / tp->bar * 4.0f : 0.0f;
    *bar = (int)beats / 4 + 1;
    *beat = (int)beats % 4 + 1;
}

void tape_loop_next(int track) {
    const TapeStatus tp = tape_status();
    if (tp.recording || tp.bounce) {
        notice("STOP RECORDING FIRST");
        return;
    }
    const int pat = seq_bars(&g_app.pattern), now = tp.loop[track];
    int next = now == 0 ? pat : now * 2 > TAPE_LOOP_MAX || now * 2 * tp.bar > TAPE_SECONDS ? 1 : now * 2;
    if (now && next == pat) next = 0;  // been through them all
    tape_set_loop(track, next);
    char msg[sizeof(g_app.notice)];
    if (next > 1) snprintf(msg, sizeof(msg), "TAPE %c LOOPS ITS FIRST %d BARS", '1' + track, next & 31);
    else snprintf(msg, sizeof(msg), next ? "TAPE %c LOOPS ITS FIRST BAR" : "TAPE %c PLAYS THE WHOLE TAPE", '1' + track);
    notice(msg);
}

// Tape tracks are WAV files next to the state file. They are written when
// the tape stops (and on quit), never mid-performance.
static void tape_path(char *out, size_t len, int track) { snprintf(out, len, STORAGE_DIR "/tape%d.wav", track + 1); }

// Every changed track to its file (on any thread). Each is marked saved at
// the version read, so one recorded on meanwhile stays changed.
static void write_tape(void) {
    for (int t = 0; t < TAPE_TRACKS; t++) {
        if (!tape_dirty(t)) continue;
        const uint32_t gen = tape_track_generation(t);
        char path[64];
        tape_path(path, sizeof(path), t);
        int frames = 0;
        const int16_t *data = tape_track_data(t, &frames);
        bool ok = frames > 0 ? wav_write(path, data, frames, TAPE_RATE) : (remove(path), true);
        if (ok) tape_mark_saved_at(t, gen);
    }
}

// When the tape stops, its tracks (up to 2.6 MB each: a second or more of
// SD card) are written by a thread of their own, below the UI's priority,
// so the screen and the keys carry on meanwhile. Everything else that
// writes or replaces the tracks waits for it first.
static Thread s_tape_writer;
static volatile bool s_tape_writing;
static bool s_tape_pending;

static void tape_writer(void *arg) {
    (void)arg;
    write_tape();
    s_tape_writing = false;
}

static void save_tape_wait(void) {
    if (!s_tape_writer) return;
    threadJoin(s_tape_writer, U64_MAX);
    threadFree(s_tape_writer);
    s_tape_writer = NULL;
}

// Right now, on this thread (songs, quitting).
static void save_tape(void) {
    save_tape_wait();
    write_tape();
}

// Soon, in the background (once a frame: starts a writer when one is asked
// for and the last has finished; what it misses stays changed, for the next).
static void save_tape_soon(void) { s_tape_pending = true; }

static void tape_writer_tick(void) {
    if (!s_tape_pending || s_tape_writing) return;
    s_tape_pending = false;
    save_tape_wait();
    bool any = false;
    for (int t = 0; t < TAPE_TRACKS; t++) any |= tape_dirty(t);
    if (!any) return;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    s_tape_writing = true;
    s_tape_writer = threadCreate(tape_writer, NULL, 32 * 1024, prio < 0x3F ? prio + 1 : 0x3F, -2, false);
    if (!s_tape_writer) {  // no thread to be had: here, then
        s_tape_writing = false;
        write_tape();
    }
}

static void load_tape(void) {
    int16_t *buf = malloc(TAPE_FRAMES * sizeof(int16_t));
    if (!buf) return;
    for (int t = 0; t < TAPE_TRACKS; t++) {
        char path[64];
        tape_path(path, sizeof(path), t);
        int rate = 0, frames = wav_read(path, buf, TAPE_FRAMES, &rate);
        if (frames > 0 && rate == TAPE_RATE) tape_load_track(t, buf, frames);
    }
    free(buf);
}

// ------------------------------------------------------------ SAMPLER ----

// Each part's take, so a song can save it; s_take_user is false while it's
// still the built-in boing.
static int16_t s_take_buf[PARTS][SAMPLER_MAX_FRAMES];
static int s_take_frames[PARTS];
static bool s_take_user[PARTS];
static uint32_t s_mic_gen;  // bumps with every new take (for "unsaved")
static int s_mic_part;      // the part being recorded for

// ----------------------------------------------------------- drum kit ----

// Each lane's own sample (a lane set to DRUM_USER_PRESET + lane): kept here
// so it can be saved with the song, and in AMY to play.
#define DRUM_OWN_MAX (SAMPLER_RATE * 2)
static int16_t s_lane_buf[DRUM_LANES][DRUM_OWN_MAX];
static int s_lane_frames[DRUM_LANES];
static uint32_t s_kit_gen, s_song_kit_gen;  // bumps when a lane's own sample changes

static bool lane_own(int lane) { return g_app.kit.lane[lane].preset == DRUM_USER_PRESET + lane; }

void apply_kit(void) {
    drum_kit_clamp(&g_app.kit);
    engine_set_kit(&g_app.kit);
}

static bool save_lane(const char *dir, int lane);

// Put `frames` of sample on `lane` as its own sound (trimmed to 2 s).
static bool lane_take(int lane, const int16_t *data, int frames) {
    if (lane < 0 || lane >= DRUM_LANES || frames <= 0) return false;
    if (frames > DRUM_OWN_MAX) frames = DRUM_OWN_MAX;
    memmove(s_lane_buf[lane], data, (size_t)frames * sizeof(int16_t));
    s_lane_frames[lane] = frames;
    if (!engine_load_drum_sample(lane, s_lane_buf[lane], frames, SAMPLER_RATE)) return false;
    drum_lane_use_own(&g_app.kit, lane);
    apply_kit();
    s_kit_gen++;
#ifndef VM_DEMO
    save_lane(STORAGE_DIR, lane);  // the autosave keeps it too (just this lane: the others haven't changed)
#endif
    return true;
}

static bool lane_wav_path(char *out, size_t len, const char *dir, int lane) {
    return snprintf(out, len, "%.140s/drum%d.wav", dir, lane + 1) < (int)len;
}

// A lane's own sample to a folder (the song's, or the autosave's), or its
// file gone if it hasn't one.
static bool save_lane(const char *dir, int l) {
    char path[160];
    if (!lane_wav_path(path, sizeof(path), dir, l)) return false;
    if (lane_own(l) && s_lane_frames[l] > 0) return wav_write(path, s_lane_buf[l], s_lane_frames[l], SAMPLER_RATE);
    remove(path);
    return true;
}

static bool save_lanes(const char *dir) {
    bool ok = true;
    for (int l = 0; l < DRUM_LANES; l++) ok &= save_lane(dir, l);
    return ok;
}

static void load_lanes(const char *dir) {
    for (int l = 0; l < DRUM_LANES; l++) {
        s_lane_frames[l] = 0;
        if (!lane_own(l)) continue;
        char path[160];
        int rate = 0, n = lane_wav_path(path, sizeof(path), dir, l) ? wav_read(path, s_lane_buf[l], DRUM_OWN_MAX, &rate) : 0;
        if (n > 0 && rate == SAMPLER_RATE && engine_load_drum_sample(l, s_lane_buf[l], n, SAMPLER_RATE))
            s_lane_frames[l] = n;
        else  // gone: back to the stock kit's sample
            g_app.kit.lane[l] = (DrumLane){0, 0, 100}, drum_kit_clamp(&g_app.kit);
    }
    apply_kit();
}

static bool file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static void show_take(int part, int frames, bool user) {
    s_take_frames[part] = frames;
    s_take_user[part] = user;
    sampler_overview(s_take_buf[part], frames, g_app.take_overview[part], SAMPLER_OVERVIEW);
    g_app.take_secs[part] = user ? (float)frames / SAMPLER_RATE : 0.0f;
}

// Until there's a take: the boing, so the SAMPLER always makes a sound.
static void load_boing(int part) {
    const int n = sampler_boing(s_take_buf[part], SAMPLER_RATE);
    engine_load_sample(part, s_take_buf[part], n, SAMPLER_RATE, &g_app.sample_edit[part]);
    show_take(part, n, false);
}

// A part's SAMPLER plays its take through its edit (START..END, CHOP).
void reload_take(void) {
    const int part = g_app.part;
    sampler_edit_clamp(&g_app.sample_edit[part]);
    engine_load_sample(part, s_take_buf[part], s_take_frames[part], SAMPLER_RATE, &g_app.sample_edit[part]);
}

static void take_path(char *out, size_t len, const char *dir, int part) { snprintf(out, len, "%.140s/part%d.wav", dir, part + 1); }

// The parts' takes to a folder (the song's, or the autosave's). A file where
// there's no take goes, unless `keep`: it's this song's, and wouldn't load.
static bool save_takes(const char *dir, bool keep) {
    bool ok = true;
    for (int k = 0; k < PARTS; k++) {
        char path[160];
        take_path(path, sizeof(path), dir, k);
        if (s_take_user[k])
            ok &= wav_write(path, s_take_buf[k], s_take_frames[k], SAMPLER_RATE);
        else if (!keep)
            remove(path);
    }
    return ok;
}

// The autosaved takes should always be the current song's.
static void sync_scratch_takes(void) {
#ifndef VM_DEMO
    save_takes(STORAGE_DIR, false);
#endif
}

// ...and back, for the state just restored (NULL: none). False if there's one
// that wouldn't load.
//
// Older songs had one take for every part on MIC (mic.wav), and one each for
// those on SAMPLE (part1..3.wav). MIC was also quieter than SAMPLE, which is
// how loud the SAMPLER is: a take from it is turned down to match, so the song
// sounds as it did.
static bool load_takes(const char *dir, const SaveState *st) {
    const bool shared = st && st->takes_shared;
    bool ok = true;
    for (int k = 0; k < PARTS; k++) {
        char path[160];
        take_path(path, sizeof(path), dir, k);
        bool own = !shared || ((st->takes_own >> k) & 1u);
        if (!own && st->parts[k].sound != sound_sampler_index() && file_exists(path)) {  // not playing either: its own, if it has one
            own = true;
            sampler_edit_default(&g_app.sample_edit[k]);
        }
        if (!own) snprintf(path, sizeof(path), "%.140s/mic.wav", dir);
        int rate = 0;
        const int n = wav_read(path, s_take_buf[k], SAMPLER_MAX_FRAMES, &rate);
        if (n > 0 && rate == SAMPLER_RATE) {
            for (int i = 0; !own && i < n; i++) s_take_buf[k][i] = (int16_t)(s_take_buf[k][i] * (2.0f / 2.7f));
            if (engine_load_sample(k, s_take_buf[k], n, SAMPLER_RATE, &g_app.sample_edit[k])) {
                show_take(k, n, true);
                continue;
            }
        }
        if (file_exists(path)) ok = false;
        load_boing(k);
    }
    s_mic_gen++;
    return ok;
}

// A new take for a part (recorded, or from the library or the tape). It plays
// whole; CHOP stays as it was, so a bar put into a chopped SAMPLER is ready to
// play as slices.
bool use_take(int part, const int16_t *data, int frames) {
    if (part < 0 || part >= PARTS || frames <= 0) return false;
    if (frames > SAMPLER_MAX_FRAMES) frames = SAMPLER_MAX_FRAMES;
    memmove(s_take_buf[part], data, (size_t)frames * sizeof(int16_t));
    SampleEdit *e = &g_app.sample_edit[part];
    e->start = 0.0f;
    e->end = 1.0f;
    if (e->slices) sampler_auto_chop(s_take_buf[part], frames, e);  // re-cut at its hits
    if (!engine_load_sample(part, s_take_buf[part], frames, SAMPLER_RATE, e)) return false;
    show_take(part, frames, true);
    s_mic_gen++;
#ifndef VM_DEMO
    char path[160];
    take_path(path, sizeof(path), STORAGE_DIR, part);
    wav_write(path, s_take_buf[part], frames, SAMPLER_RATE);
#endif
    return true;
}

// Another part's take, with its START, END and CHOP, onto this one.
static void copy_take(int from) {
    const int to = g_app.part;
    if (from < 0 || from >= PARTS || from == to || !s_take_user[from]) return;
    if (!use_take(to, s_take_buf[from], s_take_frames[from])) return;
    g_app.sample_edit[to] = g_app.sample_edit[from];
    reload_take();
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "PART %c'S SAMPLE, ON PART %c TOO", '1' + from, '1' + to);
    notice(msg);
}

// ------------------------------------------------------------ SHOTS ----
// A pad's sample is kept by the engine (shots.c), and read back from there:
// only this thread ever changes it.

static uint32_t s_shot_gen[SHOT_PADS], s_song_shot_gen[SHOT_PADS];  // bumps when a pad's sample changes

static void shot_path(char *out, size_t len, const char *dir, int pad) { snprintf(out, len, "%.140s/shot%d.wav", dir, (pad & 7) + 1); }

void shot_apply(int pad) {
    shot_pad_clamp(&g_app.shot[pad]);
    engine_set_shot(pad, &g_app.shot[pad]);
}

// A sample onto a pad, or (no frames) off it. Its settings are left alone.
static bool shot_load(int pad, const int16_t *data, int frames) {
    const bool ok = engine_load_shot(pad, data, frames);
    int n = 0;
    const int16_t *now = shots_data(pad, &n);
    g_app.shot_secs[pad] = (float)n / SAMPLER_RATE;
    if (now) sampler_overview(now, n, g_app.shot_wave[pad], SAMPLER_OVERVIEW);
    g_app.shot_now[pad] = -1.0f;
    engine_set_shot(pad, &g_app.shot[pad]);
    return ok;
}

static bool save_shot(const char *dir, int pad) {
    char path[160];
    shot_path(path, sizeof(path), dir, pad);
    int n = 0;
    const int16_t *data = shots_data(pad, &n);
    if (data) return wav_write(path, data, n, SAMPLER_RATE);
    remove(path);
    return true;
}

static void shot_changed(int pad) {
    s_shot_gen[pad]++;
    s_mic_gen++;
#ifndef VM_DEMO
    save_shot(STORAGE_DIR, pad);
#endif
}

// A new sample for a pad (recorded, from the library, or a piece of another):
// all of it, at its own pitch. LEVEL and whether it cuts the others stay.
static bool use_shot(int pad, const int16_t *data, int frames, const char *name) {
    if (pad < 0 || pad >= SHOT_PADS || frames <= 0) return false;
    ShotPad *p = &g_app.shot[pad];
    const ShotPad was = *p;
    p->start = 0.0f;
    p->end = 1.0f;
    p->tune = 0;
    memset(p->name, 0, sizeof(p->name));
    snprintf(p->name, sizeof(p->name), "%s", name);
    shot_pad_clamp(p);
    if (!shot_load(pad, data, frames)) {
        *p = was;
        notice("NOT ENOUGH MEMORY");
        return false;
    }
    shot_changed(pad);
    return true;
}

// A negative pad selects the current sampler part.
const int16_t *stretch_source(int pad, int *frames) {
    int part = g_app.part, first, n = s_take_frames[part];
    SampleEdit e = g_app.sample_edit[part];
    const int16_t *src = s_take_buf[part];
    if (pad >= 0) {
        sampler_edit_default(&e);
        e.start = g_app.shot[pad].start;
        e.end = g_app.shot[pad].end;
        src = shots_data(pad, &n);
    }
    *frames = src && n ? sampler_region(&e, n, -1, &first) : 0;
    return *frames ? src + first : NULL;
}

bool stretch_apply(int pad, const int16_t *data, int frames) {
    if (pad < 0) return use_take(g_app.part, data, frames);
    const ShotPad was = g_app.shot[pad];
    return use_shot(pad, data, frames, was.name);
}

// All of them back, for the state just restored. False if there's one that
// wouldn't load (its file is left alone). A pad with no name has none.
static bool load_shots(const char *dir) {
    int16_t *buf = malloc(SHOT_MAX_FRAMES * sizeof(int16_t));
    bool ok = buf != NULL;
    for (int k = 0; k < SHOT_PADS; k++) {
        int n = 0, rate = 0;
        if (buf && g_app.shot[k].name[0]) {
            char path[160];
            shot_path(path, sizeof(path), dir, k);
            n = wav_read(path, buf, SHOT_MAX_FRAMES, &rate);
            if (rate != SAMPLER_RATE) n = 0;
            if (n <= 0 && file_exists(path)) ok = false;
        }
        ok &= shot_load(k, buf, n > 0 ? n : 0);
        s_shot_gen[k]++;
    }
    free(buf);
    return ok;
}

static void empty_shots(void) {
    for (int k = 0; k < SHOT_PADS; k++) {
        shot_pad_default(&g_app.shot[k]);
        shot_load(k, NULL, 0);
        s_shot_gen[k]++;
    }
    g_app.shot_sel = 0;
}

// The autosaved ones should always be the current song's.
static void sync_scratch_shots(void) {
#ifndef VM_DEMO
    for (int k = 0; k < SHOT_PADS; k++) save_shot(STORAGE_DIR, k);
#endif
}

void shot_hear(int pad) {
    if (pad < 0 || pad >= SHOT_PADS || !shot_full(pad)) return;
    engine_note_on(SYNTH_SHOTS, pad, 1.0f);
    ui_seq_struck(pad, true);
    seq_record_shot(pad);
}

void shots_hush(void) { engine_note_off(SYNTH_SHOTS, SHOTS_ALL); }

void shot_drag(int pad, int end, float v) {
    ShotPad *p = &g_app.shot[pad];
    if (end) p->end = v < p->start + SHOT_MIN_LEN ? p->start + SHOT_MIN_LEN : v;
    else p->start = v > p->end - SHOT_MIN_LEN ? p->end - SHOT_MIN_LEN : v;
    shot_apply(pad);
}

void shot_drop(int pad, int end) {
    ShotPad *p = &g_app.shot[pad];
    int n = 0;
    const int16_t *data = shots_data(pad, &n);
    if (!data) return;
    float *v = end ? &p->end : &p->start;
    *v = sampler_snap(data, n, *v);
    shot_apply(pad);
}

void shot_wipe(int pad) {
    if (!shot_full(pad)) return;
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "%s IS OFF PAD %c", g_app.shot[pad].name, '1' + pad);
    shot_pad_default(&g_app.shot[pad]);
    shot_load(pad, NULL, 0);
    shot_changed(pad);
    notice(msg);
}

void shot_rename(int pad, const char *name) {
    if (!shot_full(pad) || !name[0]) return;
    ShotPad *p = &g_app.shot[pad];
    memset(p->name, 0, sizeof(p->name));
    snprintf(p->name, sizeof(p->name), "%s", name);
    shot_apply(pad);
}

void shot_split(int pieces) {
    const int from = g_app.shot_sel;
    if (!shot_full(from)) return;
    int to[SHOT_PADS], n = 1;
    to[0] = from;
    for (int k = 1; k < SHOT_PADS && n < pieces; k++)
        if (!shot_full((from + k) % SHOT_PADS)) to[n++] = (from + k) % SHOT_PADS;
    char msg[sizeof(g_app.notice)];
    if (n < pieces) {
        snprintf(msg, sizeof(msg), "THAT NEEDS %d EMPTY PADS", pieces - 1);
        notice(msg);
        return;
    }
    int frames = 0;
    const int16_t *data = shots_data(from, &frames);
    const ShotPad whole = g_app.shot[from];
    int16_t *copy = malloc((size_t)frames * sizeof(int16_t));  // (the first piece replaces it)
    if (!copy) {
        notice("NOT ENOUGH MEMORY");
        return;
    }
    memcpy(copy, data, (size_t)frames * sizeof(int16_t));
    SampleEdit e;
    sampler_edit_default(&e);
    e.start = whole.start;
    e.end = whole.end;
    e.slices = (uint8_t)pieces;
    sampler_auto_chop(copy, frames, &e);  // (at the words, where it can tell)
    for (int k = 0; k < pieces; k++) {
        char name[SHOT_NAME_MAX + 1];
        snprintf(name, sizeof(name), "%.9s.%c", whole.name, '1' + k);
        int first;
        const int len = sampler_region(&e, frames, k, &first);
        g_app.shot[to[k]].level = whole.level;
        g_app.shot[to[k]].over = whole.over;
        if (!use_shot(to[k], copy + first, len, name)) break;
        g_app.shot[to[k]].tune = whole.tune;
        shot_apply(to[k]);
    }
    free(copy);
    snprintf(msg, sizeof(msg), "%s IN %d PIECES", whole.name, pieces);
    notice(msg);
}

// ...and where they start in the pattern.

float shot_length(int pad) {
    return shot_pad_secs(&g_app.shot[pad], (int)(g_app.shot_secs[pad] * SAMPLER_RATE + 0.5f)) * g_app.seq.bpm / 15.0f;
}

int shot_starts(int step, int pad) {
    if (step < 0 || step >= seq_len(&g_app.pattern) || !((g_app.pattern.shots[step] >> pad) & 1u)) return -1;
    return step * SEQ_SUB + (int)((g_app.pattern.shot_late[step] >> (4 * pad)) & 15u);
}

float shot_sounds(int pad, int at) {
    const float all = shot_length(pad);
    const bool cuts = !g_app.shot[pad].over;
    int end = at + (int)(all * SEQ_SUB + 0.5f);
    const int until = end;
    for (int step = at / SEQ_SUB; step < seq_len(&g_app.pattern) && step * SEQ_SUB < end; step++)
        for (int k = 0; k < SHOT_PADS; k++) {
            if (k != pad && (!cuts || g_app.shot[k].over || !shot_full(k))) continue;
            const int s = shot_starts(step, k);
            if ((s > at || (s == at && k > pad)) && s < end) end = s;
        }
    return end == until ? all : (float)(end - at) / SEQ_SUB;
}

int shot_find(int pad, int pos) {
    for (int step = pos / SEQ_SUB; step >= 0; step--) {
        const int s = shot_starts(step, pad);
        if (s < 0 || s > pos) continue;
        const float n = shot_sounds(pad, s);
        return pos < s + (n > 1.0f ? n : 1.0f) * SEQ_SUB ? s : -1;
    }
    return -1;
}

static void shots_refresh(void) { seq_snapshot(&g_app.pattern); }

void shot_put(int pad, int at) {
    if (at < 0 || at >= seq_len(&g_app.pattern) * SEQ_SUB) return;
    seq_put_shot(at, pad);
    shots_refresh();
    if (shot_length(pad) > seq_len(&g_app.pattern) + 0.5f) notice("LONGER THAN THE PATTERN: IT'S CUT OFF");
}

void shot_take(int pad, int at) {
    seq_take_shots(at, at + 1, pad);
    shots_refresh();
}

void shot_move(int pad, int from, int to) {
    if (from == to || to < 0 || to >= seq_len(&g_app.pattern) * SEQ_SUB) return;
    if (from / SEQ_SUB != to / SEQ_SUB && shot_starts(to / SEQ_SUB, pad) >= 0) return;  // (one starts there already)
    seq_take_shots(from, from + 1, pad);
    seq_put_shot(to, pad);
    shots_refresh();
}

static void finish_recording(void) {
    int frames = 0;
    int16_t *take = mic_stop(&frames);
    g_app.mic_rec = false;
    frames = sampler_tidy(take, frames);  // (silent or too short: keep the old take)
    if (g_app.mic_pad >= 0) {
        const int pad = g_app.mic_pad;
        g_app.mic_pad = -1;
        if (frames <= SAMPLER_RATE / 20) {
            notice("THAT WAS ALL SILENCE");
            return;
        }
        char name[SHOT_NAME_MAX + 1];
        for (int n = 1; n < 100; n++) {  // TAKE 1, TAKE 2...
            snprintf(name, sizeof(name), "TAKE %d", n);
            bool used = false;
            for (int k = 0; k < SHOT_PADS; k++) used |= k != pad && strcmp(g_app.shot[k].name, name) == 0;
            if (!used) break;
        }
        if (use_shot(pad, take, frames, name)) ui_seq_struck(pad, true);
        return;
    }
    if (frames > SAMPLER_RATE / 20 && use_take(s_mic_part, take, frames)) ui_key_struck(0, PLAY_NOTE);
}

// SYNTH dice: random macros for a custom sound, a random patch in a bank.
void roll_sound(void) {
    uint32_t r = (uint32_t)svcGetSystemTick() * 2654435761u + g_app.frame;
    const Sound *snd = sound_get(g_app.sound);
    if (g_app.sound == sound_crew_index()) {
        crew_roll();
    } else if (snd->kind == SOUND_BANK) {
        change_patch(snd->bank_first + (int)((r >> 8) % (uint32_t)snd->bank_count));
    } else {
        set_macro(0, ((r >> 8) & 0xFF) / 255.0f);
        set_macro(1, ((r >> 16) & 0xFF) / 255.0f);
    }
    ui_key_struck((int)((r >> 4) % MUSIC_KEYS), PLAY_NOTE);
}

// ------------------------------------------------------------ save file ----

// Per-track tape version (and the samples' version) when the current song was last
// loaded or saved. SAVE over that same song rewrites only what changed, so
// a file the load couldn't read is never replaced with nothing.
static uint32_t s_song_track_gen[TAPE_TRACKS];
static uint32_t s_song_mic_gen;

// The tape's tempo and loops: only with something on it (an empty tape has
// no tempo of its own).
static void capture_tape(SaveState *st) {
    const TapeStatus tp = tape_status();
    st->tape_bpm = tp.used[0] || tp.used[1] || tp.used[2] || tp.used[3] ? tp.bpm : 0;
    for (int t = 0; t < TAPE_TRACKS; t++) st->tape_loop[t] = (uint8_t)tp.loop[t], st->tape_tail[t] = (uint8_t)tp.tail[t];
}
// ...and back. After the tracks themselves: wiping one makes it run the
// whole tape, and an empty tape takes the sequencer's tempo.
static void restore_tape(const SaveState *st) {
    tape_set_bpm(st->tape_bpm ? st->tape_bpm : st->bpm);  // (an older song was taped at the tempo it has)
    for (int t = 0; t < TAPE_TRACKS; t++) tape_set_loop(t, st->tape_loop[t]), tape_set_tail(t, st->tape_tail[t]);
    memcpy(g_app.tape_on, st->tape_on, sizeof(g_app.tape_on));
    push_taped();
}

static void capture(SaveState *st) {
    memset(st, 0, sizeof(*st));  // zero padding too, so states compare with memcmp
    const SeqStatus seq = seq_status();  // live, not last frame's copy
    memcpy(st->name, g_app.song_name, sizeof(st->name));
    st->theme = s_theme;
    sync_part_out();
    for (int k = 0; k < PARTS; k++) {
        st->parts[k].sound = g_app.parts[k].sound;
        st->parts[k].patch = g_app.parts[k].patch;
        memcpy(st->parts[k].macro, g_app.parts[k].macro, sizeof(st->parts[k].macro));
        st->parts[k].pe = g_app.parts[k].pe;
        st->parts[k].wave = g_app.parts[k].wave;
        st->parts[k].take = g_app.sample_edit[k];
    }
    st->has_edit = true;
    memcpy(st->shot, g_app.shot, sizeof(st->shot));
    memcpy(st->crew, g_app.crew, sizeof(st->crew));
    st->kit = g_app.kit;
    st->part = g_app.part;
    st->muted = seq.muted_by_hand;
    memcpy(st->mix, g_app.mix, sizeof(st->mix));
    st->solo = g_app.mix_solo;
    const TapeStatus tp = tape_status();
    memset(st->tape_source, TAPE_SRC_ALL, sizeof(st->tape_source));
    memcpy(st->tape_on, g_app.tape_on, sizeof(st->tape_on));
    st->key_root = (uint8_t)g_app.key_root;
    st->key_scale = (uint8_t)g_app.key_scale;
    st->arp = g_app.arp;
    seq_get_arrangement(&st->arr);
    capture_tape(st);
    for (int t = 0; t < TAPE_TRACKS; t++)
        if (s_bnc.on && t == s_bnc.track ? s_bnc.was_muted : tp.muted[t]) st->tape_muted |= (uint8_t)(1u << t);
    memcpy(st->params, g_app.params, sizeof(st->params));
    st->octave = g_app.octave;
    st->bpm = seq.bpm;
    for (int i = 0; i < SEQ_SLOTS; i++) seq_get_slot(i, &st->slots[i]);
    // The slot you're on, not the one SONG mode happens to be playing: a
    // song walking through its patterns isn't a change (it used to autosave
    // at every pattern change, stalling the sound on the SD card).
    static int home_slot;
    if (!(seq.song && seq.playing)) home_slot = seq.slot;
    st->slot = home_slot;
    st->song = seq.song;
    st->swing = seq.swing;
    st->quantize = seq_quantize();
    memcpy(st->fx_x, g_app.fx_x, sizeof(st->fx_x));
    memcpy(st->fx_y, g_app.fx_y, sizeof(st->fx_y));
    for (int t = 0; t < TAPE_TRACKS; t++)
        if (tape_track_generation(t) != s_song_track_gen[t]) st->tape_changed |= (uint8_t)(1u << t);
    st->mic_changed = s_mic_gen != s_song_mic_gen;
}

static void undo_forget(void);
static void restore(const SaveState *st) {
    undo_forget();  // another song's patterns
    g_app.kit = st->kit;
    apply_kit();
    for (int i = 0; i < PARAM_COUNT; i++) g_app.params[i] = st->params[i];
    for (int k = 0; k < PARTS; k++) g_app.sample_edit[k] = st->parts[k].take;
    memcpy(g_app.crew, st->crew, sizeof(g_app.crew));
    crew_undo_forget();
    memcpy(g_app.shot, st->shot, sizeof(g_app.shot));  // (load_shots() has their samples)
    set_key(st->key_root, st->key_scale);
    set_arp(&st->arp);
    for (int k = PARTS - 1; k >= 0; k--) {
        float macro[SOUND_MACROS];
        memcpy(macro, st->parts[k].macro, sizeof(macro));
        if (st->old_mic_macros && st->parts[k].sound == sound_sampler_index()) macro[0] = 1.0f;  // START became DECAY
        if (st->parts[k].sound >= 0)
            load_part(k, st->parts[k].sound, st->parts[k].patch, macro, st->has_edit ? &st->parts[k].pe : NULL,
                      st->has_edit ? &st->parts[k].wave : NULL);
        else  // an older song: this part gets its default sound
            load_part(k, kPartDefault[k], -1, NULL, NULL, NULL);
        upload_wave(k);
        seq_set_part_mute(k, (st->muted >> k) & 1u);
    }
    switch_part(st->part);
    forget_sounds();  // another song: nothing from the last one comes back
    seq_set_part_mute(MIX_DRUMS, (st->muted >> MIX_DRUMS) & 1u);
    seq_set_part_mute(MIX_SHOTS, (st->muted >> MIX_SHOTS) & 1u);
    memcpy(g_app.mix, st->mix, sizeof(g_app.mix));
    g_app.mix_solo = st->solo;
    mix_apply_all();
    for (int t = 0; t < TAPE_TRACKS; t++) tape_mute(t, (st->tape_muted >> t) & 1u);
    memcpy(g_app.tape_on, st->tape_on, sizeof(g_app.tape_on));
    push_taped();
    seq_set_arrangement(&st->arr);
    g_app.arr_sel = -1;
    g_app.octave = st->octave < MUSIC_OCTAVE_MIN || st->octave > MUSIC_OCTAVE_MAX ? 0 : st->octave;
    seq_set_bpm(st->bpm);
    for (int i = 0; i < SEQ_SLOTS; i++) seq_put_slot(i, &st->slots[i]);
    seq_select_slot(st->slot);
    seq_set_song(st->song);
    seq_set_swing(st->swing);
    seq_set_quantize(st->quantize);
    memcpy(g_app.fx_x, st->fx_x, sizeof(g_app.fx_x));
    memcpy(g_app.fx_y, st->fx_y, sizeof(g_app.fx_y));
    memcpy(g_app.song_name, st->name, sizeof(g_app.song_name));
    g_app.song_name[SONG_NAME_MAX] = '\0';
    if (g_app.song_name[0]) {  // older builds could store a trailing space
        char clean[SONG_NAME_MAX + 1];
        song_clean_name(g_app.song_name, clean);
        memcpy(g_app.song_name, clean, sizeof(clean));
    }
}

// Save a moment after things stop changing (and again on quit). The file
// is tiny, so this is cheap even on the 3DS's SD card.
#define SAVE_SETTLE_FRAMES 90
static SaveState s_saved, s_seen;
static unsigned s_changed_at;

static void autosave(bool force) {
    SaveState now;
    capture(&now);
    now.unsaved = g_app.song_dirty;  // so "unsaved" survives a restart
    if (memcmp(&now, &s_seen, sizeof(now)) != 0) {
        s_seen = now;
        s_changed_at = g_app.frame;
    }
    bool dirty = memcmp(&now, &s_saved, sizeof(now)) != 0;
    // Never while the music runs: an SD write holds up this thread and
    // core 1 (the system's file service lives there, and so does half the
    // synth), which is heard as gaps. Stopping writes it straight away.
    const bool running = !force && (g_app.seq.playing || g_app.tape.playing || g_app.tape.recording || g_app.mixdown);
    if (running) s_changed_at = g_app.frame - SAVE_SETTLE_FRAMES;  // (due the moment it stops)
    if (dirty && !running && (force || g_app.frame - s_changed_at >= SAVE_SETTLE_FRAMES)) {
        if (storage_save(STORAGE_PATH, &now)) s_saved = now;
    }
}

// --------------------------------------------------------------- songs ----

// What the current song looked like when it was last saved or loaded.
static SaveState s_song_base;
static uint32_t s_song_tape_gen;
// Set at startup when the autosave says the song had unsaved changes: they
// are in the autosave, not in the song's folder, so it stays "unsaved".
static bool s_force_dirty;

void notice(const char *msg) {
    snprintf(g_app.notice, sizeof(g_app.notice), "%s", msg);
    g_app.notice_frames = 150;
    g_app.notice_age = 0;
}

// --------------------------------------------------------- MIXDOWN ----
// The whole song, as it plays, into a stereo WAV: whatever you hear (live
// playing, tape, FX moves) goes in. It starts the song from the top and
// stops a few seconds after the sequencer does (a STOP arrangement ending,
// START, or tapping MIXDOWN), so echoes and reverb ring out.

#define MIXES_ROOT STORAGE_DIR "/mixes"
#define MIXDOWN_TAIL_FRAMES 180  // 3 s of tail
static WavStream s_mixdown;
static unsigned s_mixdown_tail_end;

#ifdef VM_RECORD
WavStream g_rec_audio;
bool g_rec_on;
#endif

// Everything the audio thread captured since last time: to the mixdown,
// and (recording the story) to its soundtrack.
void mixdown_drain(void) {
    static int16_t buf[4096 * 2];
    int n;
    while ((n = audio_out_capture_read(buf, 4096)) > 0) {
        if (g_app.mixdown) wav_stream_write(&s_mixdown, buf, n);
#ifdef VM_RECORD
        if (g_rec_on) wav_stream_write(&g_rec_audio, buf, n);
#endif
    }
    if (g_app.mixdown) g_app.mixdown_secs = s_mixdown.frames / (float)engine_sample_rate();
}

static void mixdown_finish(void) {
    mixdown_drain();
#ifdef VM_RECORD
    if (!g_rec_on)
#endif
        audio_out_capture(false);
    const uint32_t dropped = audio_out_capture_dropped();
    const bool ok = wav_stream_close(&s_mixdown);
    g_app.mixdown = 0;
    char msg[sizeof(g_app.notice)];
    const int s = (int)g_app.mixdown_secs;
    if (!ok)
        snprintf(msg, sizeof(msg), "MIXDOWN FAILED (SD CARD?)");
    else if (dropped)
        snprintf(msg, sizeof(msg), "MIX SAVED %d:%02d, WITH GAPS", s / 60, s % 60);
    else
        snprintf(msg, sizeof(msg), "MIX SAVED: %d:%02d IN MIXES", s / 60, s % 60);
    notice(msg);
#ifdef __ANDROID__
    if (ok) vm_android_share_mixes();  // to Music, where the phone can find it
#endif
}

static void stop_transports(void);

static void mixdown_start(void) {
    mixdown_drain();  // (recording the story: keep its soundtrack whole)
    char path[160];
    mkdir(MIXES_ROOT, 0777);
    snprintf(path, sizeof(path), "%s/%s.wav", MIXES_ROOT, g_app.song_name[0] ? g_app.song_name : "UNTITLED");
    stop_transports();
    if (!wav_stream_open(&s_mixdown, path, engine_sample_rate(), 2)) {
        notice("CAN'T WRITE THE MIX");
        return;
    }
    audio_out_capture(true);
    seq_set_count_in(false);
    start_pressed();  // the song from the top (and a linked tape with it)
    seq_set_count_in(g_app.opt.count_in);
    g_app.mixdown = 1;
    g_app.mixdown_secs = 0.0f;
}

void mixdown_button(void) {
    if (g_app.mixdown == 0)
        mixdown_start();
    else if (g_app.mixdown == 1)
        stop_transports();  // the tail follows
    else
        mixdown_finish();
}

// Once a frame.
static void mixdown_tick(void) {
#ifdef __ANDROID__
    char msg[sizeof(g_app.notice)];
    if (vm_android_mixes_message(msg, sizeof(msg))) notice(msg);
#endif
#ifdef VM_RECORD
    if (g_rec_on) mixdown_drain();
#endif
    if (!g_app.mixdown) return;
    mixdown_drain();
    if (g_app.mixdown == 1 && !seq_status().playing) {  // the song is over: let it ring out
        g_app.mixdown = 2;
        s_mixdown_tail_end = g_app.frame + MIXDOWN_TAIL_FRAMES;
    }
    if (g_app.mixdown == 2 && (int)(g_app.frame - s_mixdown_tail_end) >= 0) mixdown_finish();
}

// ------------------------------------------------------- SONG sheet ----

// Who sits out a new row playing `slot`: as the pattern plays on its own,
// the parts that are on the tape, and the tracks that go with other patterns.
static uint16_t usual_mutes(int slot) {
    const SeqTaped tp = taped_now();
    uint16_t m = (uint16_t)(tp.parts[slot] | tp.off[slot] << SEQ_ARR_TAPE);
    for (int t = 0; t < TAPE_TRACKS; t++)
        if (g_app.tape.used[t] && g_app.tape.muted[t]) m |= (uint16_t)(1u << (SEQ_ARR_TAPE + t));
    return m;
}

bool song_pos(SongPos *out) {
    const SeqArrangement *a = &g_app.arr;
    const SeqStatus *st = &g_app.seq;
    memset(out, 0, sizeof(*out));
    out->row = -1;
    out->next = -1;
    out->rows = a->count;
    for (int i = 0; i < a->count; i++) out->bars += a->rows[i].reps * st->slot_bars[a->rows[i].slot];
    const float bar = 240.0f / (st->bpm > 0 ? st->bpm : 120);
    out->total = out->bars * bar;
    const int row = st->arr_row;
    if (!st->song || !st->playing || row < 0 || row >= a->count) return false;
    const SeqArrRow *r = &a->rows[row];
    const int slot_bars = st->slot_bars[r->slot];
    int before = 0;
    for (int i = 0; i < row; i++) before += a->rows[i].reps * st->slot_bars[a->rows[i].slot];
    const float in = (st->step + 1) / (float)SEQ_STEPS, here = st->arr_rep * slot_bars + in;
    out->row = row;
    out->bar = before + (int)(here - 0.001f);
    out->secs = (before + here) * bar;
    out->at = out->bars ? (before + here) / out->bars : 0.0f;
    out->row_at = here / (r->reps * slot_bars);
    out->next = row + 1 < a->count ? row + 1 : a->loop ? 0 : -1;
    return true;
}

// A pattern tapped on the SONG sheet: the picked row plays it.
void arr_set_slot(int slot) {
    SeqArrangement a;
    seq_get_arrangement(&a);
    if (g_app.arr_sel < 0 || g_app.arr_sel >= a.count) return;
    SeqArrRow *r = &a.rows[g_app.arr_sel];
    const bool plain = r->mutes == usual_mutes(r->slot);  // (you haven't picked who plays)
    r->slot = (uint8_t)slot;
    if (plain) r->mutes = usual_mutes(slot);
    seq_set_arrangement(&a);
}

void arr_set_reps(int reps) {
    SeqArrangement a;
    seq_get_arrangement(&a);
    if (g_app.arr_sel < 0 || g_app.arr_sel >= a.count) return;
    a.rows[g_app.arr_sel].reps = (uint8_t)(reps < 1 ? 1 : reps > SEQ_ARR_REPS_MAX ? SEQ_ARR_REPS_MAX : reps);
    seq_set_arrangement(&a);
}

void arr_move(int dir) {
    SeqArrangement a;
    seq_get_arrangement(&a);
    const int from = g_app.arr_sel, to = from + dir;
    if (from < 0 || from >= a.count || to < 0 || to >= a.count) return;
    const SeqArrRow r = a.rows[from];
    a.rows[from] = a.rows[to];
    a.rows[to] = r;
    g_app.arr_sel = to;
    seq_set_arrangement(&a);
}

void arr_hit(int hit) {
    SeqArrangement a;
    seq_get_arrangement(&a);
    const int sel = g_app.arr_sel;
    const bool sel_ok = sel >= 0 && sel < a.count;
    if (hit == ARR_HIT_CLOSE) {
        g_app.arr_view = false;
        return;
    }
    if (hit == ARR_HIT_END) {
        a.loop = !a.loop;
    } else if (hit == ARR_HIT_DEL && sel_ok) {
        memmove(&a.rows[sel], &a.rows[sel + 1], sizeof(SeqArrRow) * (size_t)(a.count - sel - 1));
        a.count--;
        if (g_app.arr_sel >= a.count) g_app.arr_sel = a.count - 1;
    } else if (hit >= ARR_HIT_MUTE && hit < ARR_HIT_CELL && sel_ok) {
        a.rows[sel].mutes ^= (uint16_t)(1u << (hit - ARR_HIT_MUTE));
    } else if (hit >= ARR_HIT_CELL) {
        const int i = hit - ARR_HIT_CELL;
        if (i < a.count) {
            if (i == sel) {  // tap the picked row again: x1 -> x2 -> x4 -> x8
                uint8_t *r = &a.rows[i].reps;
                *r = *r >= SEQ_ARR_REPS_MAX ? 1 : *r > SEQ_ARR_REPS_MAX / 2 ? SEQ_ARR_REPS_MAX : *r * 2;
            } else {
                g_app.arr_sel = i;
                return;
            }
        } else if (i == a.count && a.count < SEQ_ARR_ROWS) {  // "+": a row of the current slot
            a.rows[a.count++] = (SeqArrRow){(uint8_t)g_app.seq.slot, 1, usual_mutes(g_app.seq.slot)};
            g_app.arr_sel = a.count - 1;
        } else {
            g_app.arr_sel = -1;
            return;
        }
    } else {
        return;
    }
    seq_set_arrangement(&a);
}

// --- what's on the tape, and what that means for the pattern

// Each pattern: the parts the tape plays in it, and the tracks that keep out
// of it because they belong to another.
static SeqTaped taped_now(void) {
    SeqTaped out;
    memset(&out, 0, sizeof(out));
    const TapeStatus tp = tape_status();
    for (int t = 0; t < TAPE_TRACKS; t++) {
        const TapeLabel *l = &g_app.tape_on[t];
        if (!tp.used[t]) continue;
        for (int s = 0; s < SEQ_SLOTS; s++) {
            if (l->slot != TAPE_ANY_SLOT && l->slot != s) out.off[s] |= (uint8_t)(1u << t);
            else if (!tp.muted[t]) out.parts[s] |= (uint8_t)(l->parts & ~l->live & ALL_STRIPS);
        }
    }
    return out;
}
static void push_taped(void) {
    const SeqTaped now = taped_now();
    seq_set_taped(&now);
}

int part_on_tape(int k) {
    const TapeStatus *tp = &g_app.tape;
    for (int t = 0; t < TAPE_TRACKS; t++) {
        const TapeLabel *l = &g_app.tape_on[t];
        if (tp->used[t] && !tp->muted[t] && (l->slot == TAPE_ANY_SLOT || l->slot == g_app.seq.slot) && ((l->parts & ~l->live) >> k) & 1u) return t;
    }
    return -1;
}

// The song's rows go with the pattern: those of this track's pattern have the
// track and not its parts; or (off) the parts play live again.
static void rows_follow(int track, bool on, uint8_t others_off) {
    const TapeLabel *l = &g_app.tape_on[track];
    SeqArrangement a;
    seq_get_arrangement(&a);
    if (!a.count || l->slot == TAPE_ANY_SLOT) return;
    const uint16_t tape = (uint16_t)(1u << (SEQ_ARR_TAPE + track)), parts = l->parts & ALL_STRIPS;
    for (int i = 0; i < a.count; i++) {
        uint16_t *m = &a.rows[i].mutes;
        if (a.rows[i].slot != l->slot) {
            if (on) *m |= tape;
        } else if (on) {
            *m = (uint16_t)((*m & ~tape) | parts | others_off << SEQ_ARR_TAPE);
        } else if (!(*m & tape)) {
            *m &= (uint16_t)~parts;
        }
    }
    seq_set_arrangement(&a);
}

// "DRUMS + PARTS 1+2", "EVERYTHING", "PART 3 + TAKE"...
static void parts_name(int parts, char *out, size_t len) {
    if (parts & TAPE_HAS_MIX) {
        snprintf(out, len, "EVERYTHING");
        return;
    }
    if ((parts & ALL_STRIPS) == ALL_STRIPS) {
        snprintf(out, len, parts & TAPE_HAS_TAKE ? "EVERY TRACK + TAKE" : "EVERY TRACK");
        return;
    }
    char nums[8] = "";
    int n = 0;
    for (int k = 0; k < PARTS; k++)
        if ((parts >> k) & 1) {
            if (n) nums[n++] = '+';
            nums[n++] = (char)('1' + k);
        }
    nums[n] = 0;
    const bool drums = (parts >> MIX_DRUMS) & 1, shots = (parts >> MIX_SHOTS) & 1, take = parts & TAPE_HAS_TAKE || !parts;
    snprintf(out, len, "%s%s%s%s%s%s", drums ? "DRUMS" : "", drums && n ? " + " : "", n ? n > 1 ? "PARTS " : "PART " : "", nums,
             shots ? drums || n ? " + SHOTS" : "SHOTS" : "", take ? drums || n || shots ? " + TAKE" : "A TAKE" : "");
}

void tape_label(int track, char *out, size_t len) {
    if (g_app.tape.used[track]) parts_name(g_app.tape_on[track].parts, out, len);
    else snprintf(out, len, "EMPTY");
}

void tape_wipe(int track) {
    if (s_bnc.on && s_bnc.track == track) bounce_cancel();
    if (!g_app.tape.muted[track]) rows_follow(track, false, 0);
    g_app.tape_on[track] = (TapeLabel){0, TAPE_ANY_SLOT, 0};
    tape_mute(track, false);  // (empty, and ready for the next thing)
    tape_clear(track);
    push_taped();
}

void tape_mute_toggle(int track) {
    if (s_bnc.on) return;
    tape_mute(track, !tape_status().muted[track]);
    g_app.tape_on[track].live = 0;
    push_taped();
}

void tape_slot_toggle(int track) {
    TapeLabel *l = &g_app.tape_on[track];
    char msg[sizeof(g_app.notice)];
    if (l->slot == TAPE_ANY_SLOT) {
        l->slot = (uint8_t)g_app.seq.slot;
        snprintf(msg, sizeof(msg), "TAPE %c PLAYS WITH PATTERN %c ONLY", '1' + track, 'A' + l->slot);
    } else {
        l->slot = TAPE_ANY_SLOT;
        snprintf(msg, sizeof(msg), "TAPE %c PLAYS WITH EVERY PATTERN", '1' + track);
    }
    notice(msg);
    push_taped();
}

// --- BOUNCE: parts become audio on the tape, and play from there.

const char *strip_name(int k) {
    static const char *const kName[MIX_STRIPS] = {"PART 1", "PART 2", "PART 3", "DRUMS", "SHOTS"};
    return kName[k >= 0 && k < MIX_STRIPS ? k : MIX_DRUMS];
}

void bounce_name(int src, char *out, size_t len) {
    if (src) parts_name(src, out, len);
    else snprintf(out, len, "NOTHING");
}

void bounce_pick(int k) {
    uint8_t *src = &g_app.bounce_src;
    if (k >= MIX_STRIPS) *src = TAPE_HAS_MIX;
    else *src = (uint8_t)((*src & ALL_STRIPS) ^ (1u << k));  // (from everything: just that one)
}

// While parts are bounced you hear only those.
static int bounce_solo(void) { return s_bnc.on && !s_bnc.all ? s_bnc.parts : 0; }

BounceState bounce_state(float *at) {
    const TapeStatus *tp = &g_app.tape;
    if (at) *at = s_bnc.on && s_bnc.running ? tp->bounce_at : 0.0f;
    if (!s_bnc.on) return BOUNCE_OFF;
    return !s_bnc.running || tp->bounce == TAPE_BOUNCE_WAIT ? BOUNCE_READY : tp->bounce >= TAPE_BOUNCE_TAIL || tp->bounce_at >= 1.0f ? BOUNCE_TAIL : BOUNCE_REC;
}

// The tape tracks you hear with this pattern.
static uint8_t tapes_heard(const TapeStatus *tp) {
    const SeqTaped tpd = taped_now();
    uint8_t m = 0;
    for (int t = 0; t < TAPE_TRACKS; t++)
        if (tp->used[t] && !tp->muted[t] && !((tpd.off[seq_status().slot] >> t) & 1u)) m |= (uint8_t)(1u << t);
    return m;
}

bool bounce_empty(int src) {
    const SeqPattern *p = &g_app.pattern;
    const bool all = src & TAPE_HAS_MIX;
    if (all && tapes_heard(&g_app.tape)) return false;
    if (all || (src >> MIX_DRUMS) & 1)
        for (int s = 0; s < seq_len(p); s++)
            if (p->drums[s]) return false;
    if (all || (src >> MIX_SHOTS) & 1)
        for (int s = 0; s < seq_len(p); s++)
            for (int k = 0; k < SHOT_PADS; k++)
                if (((p->shots[s] >> k) & 1u) && shot_full(k)) return false;
    for (int i = 0; i < p->count; i++)
        if (p->notes[i].step < seq_len(p) && (all || (src >> p->notes[i].part) & 1)) return false;
    return true;
}

void bounce_defaults(void) {
    const TapeStatus *tp = &g_app.tape;
    int src = g_app.mode == PLAY_DRUM ? MIX_DRUMS : g_app.part;
    for (int k = 0; k < MIX_STRIPS && (bounce_empty(1 << src) || part_on_tape(src) >= 0); k++) src = k;  // (one that's there, and live)
    g_app.bounce_src = (uint8_t)(1u << src);
    int t = part_on_tape(src);  // again: over the last one
    for (int k = 0; t < 0 && k < TAPE_TRACKS; k++)
        if (!tp->used[k]) t = k;
    g_app.bounce_track = t < 0 ? tp->track : t;
    g_app.bounce_merge = part_on_tape(src) < 0;
}

static void bounce_end(void) {
    tape_bounce_cancel();
    tape_mute(s_bnc.track, s_bnc.was_muted);
    s_bnc.on = false;
}

void bounce_cancel(void) {
    if (!s_bnc.on) return;
    bounce_end();
    if (s_bnc.running && seq_status().playing) seq_toggle_play();
    tape_play(false);
    notice("CANCELLED: THE TAPE IS AS IT WAS");
}

void bounce_start(void) {
    const bool all = g_app.bounce_src & TAPE_HAS_MIX;
    const int track = g_app.bounce_track < 0 || g_app.bounce_track >= TAPE_TRACKS ? 0 : g_app.bounce_track;
    if (s_bnc.on) {
        bounce_cancel();
        return;
    }
    if (g_app.mixdown) {
        notice("WAIT FOR THE MIXDOWN");
        return;
    }
    const TapeStatus tp = tape_status();
    if (!tp.ok) return;
    char msg[sizeof(g_app.notice)];
    if (!g_app.bounce_src) {
        notice("PICK WHAT TO BOUNCE");
        return;
    }
    if (bounce_empty(g_app.bounce_src)) {
        snprintf(msg, sizeof(msg), all ? "PATTERN %c IS EMPTY" : "PATTERN %c HAS NOTHING FOR THAT", 'A' + seq_status().slot);
        notice(msg);
        return;
    }
    if (!all)  // (one with nothing to play stays live, for when it has)
        for (int k = 0; k < MIX_STRIPS; k++)
            if (bounce_empty(1 << k)) g_app.bounce_src &= (uint8_t)~(1u << k);
    // From silence: so what it starts with is what it sounds like on its own.
    stop_transports();
    g_app.tape_armed = false;
    tape_record(false);
    tape_scrub(false, 0.0f);
    const SeqStatus seq = seq_status();
    s_bnc.all = all;
    s_bnc.track = track;
    s_bnc.merge = g_app.bounce_merge && tp.used[track];
    s_bnc.slot = seq.slot;
    s_bnc.frames = 0;
    s_bnc.running = false;
    s_bnc.was_muted = tp.muted[track];
    s_bnc.on = true;
    if (all && s_bnc.merge) tape_mute(track, true);  // (it would be in there twice)
    s_bnc.tapes = tapes_heard(&g_app.tape);
    if (all && s_bnc.merge) s_bnc.tapes &= (uint8_t)~(1u << track);
    s_bnc.parts = all ? (uint8_t)(~seq.muted & ALL_STRIPS) : g_app.bounce_src;
    if (all && g_app.mix_solo) s_bnc.parts &= g_app.mix_solo;
    s_bnc.bars = seq_bars(&g_app.pattern);
    if (all)  // long enough for every loop it hears
        for (int t = 0; t < TAPE_TRACKS; t++)
            if (((s_bnc.tapes >> t) & 1u) && tp.loop[t] > s_bnc.bars) s_bnc.bars = tp.loop[t];
}

static int bounce_bpm(const TapeStatus *tp) {  // the tape's, if anything else on it goes by that
    bool others = s_bnc.merge;
    for (int t = 0; t < TAPE_TRACKS; t++) others |= t != s_bnc.track && tp->used[t];
    return others ? tp->bpm : seq_status().bpm;
}

static void bounce_run(const TapeStatus *tp) {
    const int bpm = bounce_bpm(tp), pat = seq_bars(&g_app.pattern);
    while (s_bnc.bars > pat && s_bnc.bars * 240.0f / bpm > TAPE_BOUNCE_SECONDS - TAPE_TAIL_SECONDS) s_bnc.bars /= 2;
    tape_bounce(s_bnc.bars, s_bnc.all, bpm);
    if (s_bnc.all) {  // with the tape
        tape_speed(1.0f);
        g_app.tape_link = true;
        tape_follow(true);
        tape_rewind();
        tape_play(true);
    }
    seq_play_once(s_bnc.parts, s_bnc.bars / pat);
    s_bnc.running = true;
    s_bnc.frames = 0;
}

static void bounce_keep(void) {
    char msg[sizeof(g_app.notice)];
    const int t = s_bnc.track;
    TapeLabel *l = &g_app.tape_on[t];
    tape_play(false);
    const bool had = g_app.tape.used[t];
    if (!tape_bounce_keep(t, s_bnc.merge)) {
        bounce_end();
        notice("NOT ENOUGH MEMORY TO MERGE");
        return;
    }
    const bool any = s_bnc.merge && l->slot == TAPE_ANY_SLOT;  // (it plays with every pattern: it still does)
    if (had && !s_bnc.was_muted && (!s_bnc.merge || (!any && l->slot != s_bnc.slot))) rows_follow(t, false, 0);  // (what it played there)
    // (everything, onto a track that was in it: what that had still is)
    const uint8_t own = s_bnc.all && ((s_bnc.tapes >> t) & 1u) ? l->parts & (uint8_t)~l->live & ALL_STRIPS : 0;
    if (!s_bnc.merge) *l = (TapeLabel){own, 0, 0};
    const uint8_t parts = s_bnc.all ? (uint8_t)(s_bnc.parts | TAPE_HAS_MIX) : s_bnc.parts;
    uint8_t off = 0;
    if (s_bnc.all)  // the other tracks are in it now
        for (int o = 0; o < TAPE_TRACKS; o++)
            if (o != t && ((s_bnc.tapes >> o) & 1u)) {
                l->parts |= g_app.tape_on[o].parts & ALL_STRIPS & (uint8_t)~g_app.tape_on[o].live;
                off |= (uint8_t)(1u << o);
                tape_mute(o, true);
            }
    l->parts |= parts;
    l->live &= (uint8_t)~parts;
    if (!any) l->slot = (uint8_t)s_bnc.slot;
    tape_mute(t, false);
    tape_select(t);
    tape_rewind();
    rows_follow(t, true, off);
    push_taped();
    s_bnc.on = g_app.bounce_view = g_app.tape_tools = false;
    save_tape_soon();
    char what[32];
    bounce_name(s_bnc.all ? TAPE_HAS_MIX : s_bnc.parts, what, sizeof(what));
    snprintf(msg, sizeof(msg), s_bnc.merge ? "ADDED TO TAPE %c: %s" : "NOW ON TAPE %c: %s", '1' + t, what);
    notice(msg);
}

// Once a frame.
static void bounce_tick(void) {
    static uint32_t takes;
    const TapeStatus tp = tape_status();
    const bool done = tp.takes != takes;
    takes = tp.takes;
    if (done) {  // a take on a looping track has been round: it stopped recording
        char msg[sizeof(g_app.notice)];
        g_app.tape_armed = false;
        snprintf(msg, sizeof(msg), "TAKE DONE: TAPE %c LOOPS IT", '1' + tp.track);
        notice(msg);
    }
    if (!s_bnc.on) {
        if (tp.bounce) tape_bounce_cancel();
        return;
    }
    s_bnc.frames++;
    if (!s_bnc.running) {  // (a drone may never die away)
        if (s_bnc.frames > 6 && (tp.quiet || s_bnc.frames > 180)) bounce_run(&tp);
        return;
    }
    if (tp.bounce == TAPE_BOUNCE_DONE) bounce_keep();
    else if (!tp.bounce || g_app.mixdown || seq_status().slot != s_bnc.slot) bounce_cancel();
}

// Once a frame: a track you record on yourself says so.
static void watch_takes(void) {
    static bool was_recording;
    const bool rec = g_app.tape.recording;
    if (rec && !was_recording) {
        TapeLabel *l = &g_app.tape_on[g_app.tape.track];
        if (!g_app.tape.used[g_app.tape.track]) *l = (TapeLabel){0, TAPE_ANY_SLOT, 0};
        if (g_app.tape.loop[g_app.tape.track]) {  // (it goes right round: nothing else is left)
            rows_follow(g_app.tape.track, false, 0);
            l->parts = 0;
        }
        l->parts |= TAPE_HAS_TAKE;
        push_taped();
    }
    was_recording = rec;
}

static void song_mark_clean(void) {
    for (int t = 0; t < TAPE_TRACKS; t++) s_song_track_gen[t] = tape_track_generation(t);
    s_song_tape_gen = tape_generation();
    s_song_mic_gen = s_mic_gen;
    s_song_kit_gen = s_kit_gen;
    memcpy(s_song_shot_gen, s_shot_gen, sizeof(s_song_shot_gen));
    capture(&s_song_base);
    s_force_dirty = false;
    g_app.song_dirty = false;
}

void update_song_dirty(void) {
    SaveState now;
    capture(&now);
    now.theme = s_song_base.theme;  // (the app's business, not the song's)
    g_app.song_dirty = s_force_dirty || memcmp(&now, &s_song_base, sizeof(now)) != 0 ||
                       tape_generation() != s_song_tape_gen || s_mic_gen != s_song_mic_gen || s_kit_gen != s_song_kit_gen;
}

// The sample library (the SONGS page's other mode): the files behind the
// names in g_app.songs.
static SampleFile s_sample_files[SONGS_MAX];
static int s_lib_take[PARTS];  // whose takes the first g_app.lib_takes rows are (the samples')
static const char *lib_root(void) { return g_app.lib_presets ? PRESETS_ROOT : SAMPLES_ROOT; }

void refresh_songs(void) {
    if (g_app.lib_samples) {
        g_app.lib_takes = 0;
        for (int k = 0; k < PARTS && !g_app.lib_presets; k++) {
            if ((k == g_app.part && !g_app.lib_shot) || !s_take_user[k]) continue;
            snprintf(s_sample_files[g_app.lib_takes].name, sizeof(s_sample_files[0].name), "PART %d'S SAMPLE", k + 1);
            s_lib_take[g_app.lib_takes++] = k;
        }
        SampleFile *files = s_sample_files + g_app.lib_takes;
        const int max = SONGS_MAX - g_app.lib_takes;
        g_app.song_count = g_app.lib_takes + (g_app.lib_presets ? sample_list_ext(PRESETS_ROOT, PRESET_EXT, files, max)
                                                                : sample_list(SAMPLES_ROOT, files, max));
        for (int i = 0; i < g_app.song_count; i++) {
            memcpy(g_app.songs[i].name, s_sample_files[i].name, sizeof(g_app.songs[i].name));
            g_app.songs[i].bpm = 0;  // nothing more to read for a sample
            g_app.songs[i].patterns = 0;
        }
    } else {
        g_app.song_count = song_list(SONGS_ROOT, g_app.songs, SONGS_MAX, false);  // names only: fast
    }
    const int keep = g_app.song_sel;
    g_app.song_sel = -1;
    for (int i = 0; i < g_app.song_count && !g_app.lib_samples; i++)
        if (strcmp(g_app.songs[i].name, g_app.song_name) == 0) g_app.song_sel = i;
    if (g_app.lib_samples && keep >= 0 && keep < g_app.song_count) g_app.song_sel = keep;
    if (g_app.song_sel < 0 && g_app.song_count > 0) g_app.song_sel = 0;
    int max_scroll = g_app.song_count > g_app.song_rows ? g_app.song_count - g_app.song_rows : 0;
    if (g_app.song_sel >= 0 && g_app.song_sel < g_app.song_scroll) g_app.song_scroll = g_app.song_sel;
    if (g_app.song_sel >= g_app.song_scroll + g_app.song_rows) g_app.song_scroll = g_app.song_sel - g_app.song_rows + 1;
    if (g_app.song_scroll > max_scroll) g_app.song_scroll = max_scroll;
}

static void stop_transports(void) {
    if (s_bnc.on) bounce_cancel();
    if (seq_status().playing) seq_toggle_play();
    tape_play(false);
    release_all();
    shots_hush();
}

bool save_song(const char *name) {
    char clean[SONG_NAME_MAX + 1] = {0}, path[160];
    song_clean_name(name, clean);
    SaveState st;
    capture(&st);
    memcpy(st.name, clean, sizeof(st.name));  // the song takes this name only if the save works
    st.tape_changed = 0;
    st.mic_changed = false;
    // Saving over the song we loaded: its folder already holds every track
    // we haven't touched (including any the load couldn't read), so write
    // only what changed. Any other folder gets everything.
    const bool same = g_app.song_name[0] && strcmp(clean, g_app.song_name) == 0 && song_exists(SONGS_ROOT, clean);
    char dir[160];
    song_path(SONGS_ROOT, clean, NULL, dir, sizeof(dir));
    mkdir(SONGS_ROOT, 0777);
    mkdir(dir, 0777);
    bool ok = true;
    for (int t = 0; ok && t < TAPE_TRACKS; t++) {
        if (same && tape_track_generation(t) == s_song_track_gen[t]) continue;
        char file[16];
        snprintf(file, sizeof(file), "tape%d.wav", t + 1);
        song_path(SONGS_ROOT, clean, file, path, sizeof(path));
        int frames = 0;
        const int16_t *data = tape_track_data(t, &frames);
        if (data && frames > 0)
            ok &= wav_write(path, data, frames, TAPE_RATE);
        else
            remove(path);
    }
    if (ok) ok &= save_lanes(dir);  // the drum lanes' own samples
    if (ok) ok &= save_takes(dir, same);
    for (int k = 0; ok && k < SHOT_PADS; k++)
        if (!same || s_shot_gen[k] != s_song_shot_gen[k]) ok &= save_shot(dir, k);
    // song.vms goes last: if the audio failed, the old song.vms still
    // describes the old song.
    if (ok) ok = song_save_state(SONGS_ROOT, clean, &st);
    if (ok) {
        memcpy(g_app.song_name, clean, sizeof(clean));
        song_mark_clean();
    } else {
        notice("SAVE FAILED: SD CARD FULL?");
    }
    refresh_songs();
    return ok;
}

static bool load_song(const char *name) {
    SaveState st;
    if (!song_load_state(SONGS_ROOT, name, &st)) {
        notice("COULD NOT READ THAT SONG");
        return false;
    }
    int16_t *buf = malloc(TAPE_FRAMES * sizeof(int16_t));
    if (!buf) {  // nothing has changed yet: better to refuse than half-load
        notice("NOT ENOUGH MEMORY TO LOAD");
        return false;
    }
    stop_transports();
    restore(&st);
    memcpy(g_app.song_name, name, SONG_NAME_MAX + 1);
    char path[160];
    bool trouble = false;
    for (int t = 0; t < TAPE_TRACKS; t++) {
        char file[16];
        snprintf(file, sizeof(file), "tape%d.wav", t + 1);
        song_path(SONGS_ROOT, name, file, path, sizeof(path));
        int rate = 0, frames = wav_read(path, buf, TAPE_FRAMES, &rate);
        if (frames > 0 && rate == TAPE_RATE) {
            tape_load_track(t, buf, frames);
        } else {
            tape_clear(t);
            if (file_exists(path)) trouble = true;  // there but unreadable: SAVE won't touch it
        }
        tape_set_dirty(t);  // the autosaved copy should follow this song now
    }
    free(buf);
    restore_tape(&st);
    {   // the drum lanes' own samples (restore() set the kit)
        char dir[160];
        song_path(SONGS_ROOT, name, NULL, dir, sizeof(dir));
        load_lanes(dir);
        save_lanes(STORAGE_DIR);
        if (!load_takes(dir, &st)) trouble = true;
        if (!load_shots(dir)) trouble = true;
    }
    song_mark_clean();
    sync_scratch_takes();
    sync_scratch_shots();
    save_tape();  // the autosaved tapes follow the new song right away
    refresh_songs();
    if (trouble) notice("SOME FILES WOULDN'T LOAD");
    return true;
}

void new_song(void) {
    stop_transports();
    undo_forget();
    seq_reset();
    seq_set_bpm(112);
    seq_set_quantize(SEQ_Q_16TH);
    for (int t = 0; t < TAPE_TRACKS; t++) tape_clear(t);
    for (int k = 0; k < PARTS; k++) {
        sampler_edit_default(&g_app.sample_edit[k]);
        load_boing(k);
    }
    drum_kit_stock(&g_app.kit, 0);
    apply_kit();
    save_lanes(STORAGE_DIR);
    set_key(0, 0);
    set_arp(&(SeqArp){false, ARP_UP, ARP_16TH, 1});
    empty_shots();
    s_mic_gen++;
    sync_scratch_takes();
    sync_scratch_shots();
    save_tape();
    const float initial[PARAM_COUNT] = {0.5f, 0.15f, 0.25f, 0.4f};
    for (int i = 0; i < PARAM_COUNT; i++) g_app.params[i] = initial[i];
    default_parts();
    mix_default();
    for (int t = 0; t < TAPE_TRACKS; t++) {
        g_app.tape_on[t] = (TapeLabel){0, TAPE_ANY_SLOT, 0};
        tape_mute(t, false);
    }
    push_taped();
    g_app.arr_sel = -1;
    g_app.arr_view = g_app.groove_view = g_app.quant_view = g_app.tape_tools = g_app.bounce_view = false;
    g_app.octave = 0;
    for (int k = 0; k < FX_COUNT; k++) g_app.fx_x[k] = g_app.fx_y[k] = 0.5f;
    g_app.punch_latched = 0;
    g_app.song_name[0] = '\0';
    song_mark_clean();
    refresh_songs();
}

// Slow jobs (writing ~10 MB of tape) run a couple of frames after the
// "SAVING..." card has been drawn, so the screen says what is happening.
typedef enum { JOB_NONE, JOB_SAVE, JOB_LOAD, JOB_NEW } Job;
static Job s_job;
static char s_job_name[SONG_NAME_MAX + 1];
static int s_job_wait;

static void start_job(Job job, const char *name, const char *msg) {
    if (s_job != JOB_NONE) return;  // one at a time: never drop a pending save
    // Stop the tape now so it is still by the time the save reads it.
    if (job == JOB_SAVE) tape_play(false);
    s_job = job;
    snprintf(s_job_name, sizeof(s_job_name), "%s", name ? name : "");
    g_app.busy = msg;
    s_job_wait = 2;
}

static void run_job(void) {
    if (s_job == JOB_NONE || --s_job_wait > 0) return;
    save_tape_wait();  // a tape still being written finishes first
    switch (s_job) {
        case JOB_SAVE: save_song(s_job_name); break;
        case JOB_LOAD: load_song(s_job_name); break;
        case JOB_NEW: new_song(); break;
        default: break;
    }
    s_job = JOB_NONE;
    g_app.busy = NULL;
}

static SaveState s_restored_tape;  // (its tape fields; zero: nothing restored)
static bool s_restored_unsaved, s_restored_mic_changed;
static uint8_t s_restored_tape_changed;

// ------------------------------------------------------ sample library ----

void open_library(bool samples) {
    g_app.lib_samples = samples;
    g_app.lib_presets = g_app.lib_shot = false;
    g_app.page = PAGE_SONGS;
    g_app.confirm_name[0] = '\0';
    if (samples) {
        g_app.song_sel = -1;
        g_app.song_scroll = 0;
    }
    refresh_songs();
}

bool sample_named(const char *name) {
    for (int i = g_app.lib_takes; i < g_app.song_count; i++)
        if (strcmp(s_sample_files[i].name, name) == 0) return true;
    return false;
}

// The take's START..END region, as you hear it (CHOP is a way of playing
// it, not part of the file).
void save_sample(const char *name) {
    const int part = g_app.part, pad = g_app.shot_sel;
    const bool shot = g_app.lib_shot;
    if (shot ? !shot_full(pad) : !s_take_user[part]) {
        char msg[sizeof(g_app.notice)];
        snprintf(msg, sizeof(msg), "%s %c HAS NO SAMPLE: RECORD ONE", shot ? "PAD" : "PART", '1' + (shot ? pad : part));
        notice(msg);
        return;
    }
    mkdir(SAMPLES_ROOT, 0777);
    int first, n;
    const int16_t *data = s_take_buf[part];
    if (shot) {
        SampleEdit e;
        sampler_edit_default(&e);
        e.start = g_app.shot[pad].start;
        e.end = g_app.shot[pad].end;
        data = shots_data(pad, &n);
        n = sampler_region(&e, n, -1, &first);
    } else {
        n = sampler_region(&g_app.sample_edit[part], s_take_frames[part], -1, &first);
    }
    char file[64], path[160];
    sample_file_for(name, file, sizeof(file));
    sample_path(SAMPLES_ROOT, file, path, sizeof(path));
    if (!wav_write(path, data + first, n, SAMPLER_RATE)) {
        notice("SAVE FAILED");
        return;
    }
    refresh_songs();
    for (int i = 0; i < g_app.song_count; i++)
        if (strcmp(s_sample_files[i].name, name) == 0) g_app.song_sel = i;
    notice("SAMPLE SAVED");
}

// PRESETS: the part's sound as it is now (patch, macros, EDIT, DRAW wave).
void save_preset(const char *name) {
    mkdir(PRESETS_ROOT, 0777);
    Preset p;
    memset(&p, 0, sizeof(p));
    p.sound = g_app.sound;
    p.patch = g_app.patch;
    memcpy(p.macro, g_app.macro, sizeof(p.macro));
    p.edit = part_edit()->cur;
    p.wave = g_app.parts[g_app.part].wave;
    char file[64], path[160];
    sample_file_for_ext(name, PRESET_EXT, file, sizeof(file));
    sample_path(PRESETS_ROOT, file, path, sizeof(path));
    if (!preset_save(path, &p)) {
        notice("SAVE FAILED");
        return;
    }
    refresh_songs();
    for (int i = 0; i < g_app.song_count; i++)
        if (strcmp(s_sample_files[i].name, name) == 0) g_app.song_sel = i;
    notice("SOUND SAVED");
}

void load_preset_file(int i) {
    char path[160];
    sample_path(PRESETS_ROOT, s_sample_files[i].file, path, sizeof(path));
    Preset p;
    if (!preset_load(path, &p) || p.sound < 0 || p.sound >= sound_count()) {
        notice("CAN'T READ THAT PRESET");
        return;
    }
    PartEdit pe = *part_edit();
    pe.cur = p.edit;
    load_part(g_app.part, p.sound, p.patch, p.macro, &pe, &p.wave);
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "%s ON PART %d", s_sample_files[i].name, g_app.part + 1);
    notice(msg);
}

void open_presets(void) {
    open_library(true);
    g_app.lib_presets = true;
    refresh_songs();
}

// Onto this part's SAMPLER: another part's take, or any 16-bit WAV (resampled
// to the sampler's rate, the first few seconds).
static void load_shot_sample(int i) {
    const int pad = g_app.shot_sel;
    bool ok = false;
    if (i < g_app.lib_takes) {  // a part's take, START to END
        const int from = s_lib_take[i];
        char name[SHOT_NAME_MAX + 1];
        snprintf(name, sizeof(name), "PART %c", '1' + from);
        int first;
        const int n = sampler_region(&g_app.sample_edit[from], s_take_frames[from], -1, &first);
        ok = use_shot(pad, s_take_buf[from] + first, n, name);
    } else {
        const int max = SHOT_SECONDS * 48000;
        int16_t *raw = malloc((size_t)max * sizeof(int16_t)), *res = malloc(SHOT_MAX_FRAMES * sizeof(int16_t));
        char path[160];
        sample_path(SAMPLES_ROOT, s_sample_files[i].file, path, sizeof(path));
        int rate = 0;
        const int frames = raw && res ? wav_read(path, raw, max, &rate) : 0;
        const int n = frames > 0 ? sampler_resample(raw, frames, rate, res, SHOT_MAX_FRAMES, SAMPLER_RATE) : 0;
        if (n < SAMPLER_RATE / 50) notice(raw && res ? "CAN'T READ THAT WAV" : "NOT ENOUGH MEMORY");
        else ok = use_shot(pad, res, n, s_sample_files[i].name);
        free(raw);
        free(res);
    }
    if (!ok) return;
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "%s IS ON PAD %c", g_app.shot[pad].name, '1' + pad);
    notice(msg);
}

void shot_library(void) {
    open_library(true);
    g_app.lib_shot = true;
    refresh_songs();
}

void load_sample(int i) {
    if (g_app.lib_shot) {
        load_shot_sample(i);
        return;
    }
    if (i < g_app.lib_takes) {
        copy_take(s_lib_take[i]);
        return;
    }
    // Allocate the import workspace only while reading a WAV.
    const int max = SAMPLER_SECONDS * 48000;
    int16_t *raw = malloc(max * sizeof(*raw)), *res = malloc(SAMPLER_MAX_FRAMES * sizeof(*res));
    if (!raw || !res) {
        free(raw);
        free(res);
        notice("NOT ENOUGH MEMORY");
        return;
    }
    char path[160];
    sample_path(SAMPLES_ROOT, s_sample_files[i].file, path, sizeof(path));
    int rate = 0, frames = wav_read(path, raw, max, &rate);
    int n = frames > 0 ? sampler_resample(raw, frames, rate, res, SAMPLER_MAX_FRAMES, SAMPLER_RATE) : 0;
    free(raw);
    bool loaded = n >= SAMPLER_RATE / 50 && use_take(g_app.part, res, n);
    free(res);
    if (!loaded) {
        notice("CAN'T READ THAT WAV");
        return;
    }
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), g_app.sound == sound_sampler_index() ? "LOADED ON PART %d" : "ON PART %d: PICK SAMPLER TO PLAY IT", g_app.part + 1);
    notice(msg);
}

void song_save(void) { start_job(JOB_SAVE, g_app.song_name, "SAVING..."); }

bool song_load_selected(void) {
    if (g_app.song_sel < 0 || g_app.song_sel >= g_app.song_count) return false;
    start_job(JOB_LOAD, g_app.songs[g_app.song_sel].name, "LOADING...");
    return true;
}

void song_hold_done(int button) {
    if (g_app.lib_samples) {
        if (button == SONG_HIT_DELETE && g_app.song_sel >= g_app.lib_takes && g_app.song_sel < g_app.song_count) {
            char path[160];
            sample_path(lib_root(), s_sample_files[g_app.song_sel].file, path, sizeof(path));
            if (g_app.lib_presets)
                storage_remove(path);  // and the copies a safe save keeps
            else
                remove(path);
            refresh_songs();
        }
        if (button == SONG_HIT_CONFIRM) {
            g_app.lib_presets ? save_preset(g_app.confirm_name) : save_sample(g_app.confirm_name);
            g_app.confirm_name[0] = '\0';
        }
        return;
    }
    const bool has_sel = g_app.song_sel >= 0 && g_app.song_sel < g_app.song_count;
    if (button == SONG_HIT_LOAD) song_load_selected();
    if (button == SONG_HIT_DELETE && has_sel) {
        if (strcmp(g_app.songs[g_app.song_sel].name, g_app.song_name) == 0) g_app.song_name[0] = '\0';
        song_delete(SONGS_ROOT, g_app.songs[g_app.song_sel].name);
        refresh_songs();
    }
    if (button == SONG_HIT_NEW) start_job(JOB_NEW, NULL, "NEW SONG...");
    if (button == SONG_HIT_CONFIRM) {
        start_job(JOB_SAVE, g_app.confirm_name, "SAVING...");
        g_app.confirm_name[0] = '\0';
    }
}

// SAVE AS with a name: ask first if it would replace a different song.
void save_as(const char *name) {
    if (song_exists(SONGS_ROOT, name) && strcmp(name, g_app.song_name) != 0)
        snprintf(g_app.confirm_name, sizeof(g_app.confirm_name), "%s", name);
    else
        start_job(JOB_SAVE, name, "SAVING...");
}

static bool s_fx_held;  // a finger is on the FX pad

void fx_pad_move(float x, float y) {
    s_fx_held = true;
    int k = g_app.fx_sel;
    g_app.fx_x[k] = x;
    g_app.fx_y[k] = y;
    fx_set((FxKind)k, true, x, y);
}

void fx_pad_release(void) {
    s_fx_held = false;
    int k = g_app.fx_sel;
    if (g_app.fx_hold) {
        g_app.fx_latched[k] = true;  // HOLD keeps it running
    } else {
        fx_set((FxKind)k, false, g_app.fx_x[k], g_app.fx_y[k]);
    }
}

// FX automation. Recording (the sequencer's ● on, playing): wherever the pad
// is held, the effect and its position go into the steps passing by.
// Playing: each step's recorded move is applied, and the effect it turned
// on is let go at the next step without one. Your stylus always wins.
// FX automation: recording happens here (wherever the pad is held while the
// sequencer records, the effect and its position go into the steps passing
// by); playing it back happens on the audio thread, on the step, to the
// sample (fx_auto_step). This tells it which effects you're keeping on, so
// your stylus (and HOLD) always win.
static void fx_automation(void) {
    const SeqStatus *st = &g_app.seq;
    const bool held = s_fx_held;
    unsigned hand = 0;
    for (int k = 0; k < FX_COUNT; k++)
        if (g_app.fx_latched[k] || (held && g_app.fx_sel == k)) hand |= 1u << k;
    fx_hand(hand);
    const int k = g_app.fx_sel;
    if (st->playing && st->recording && held) seq_set_fx(st->step, k + 1, g_app.fx_x[k], g_app.fx_y[k]);
}

void fx_sticker(int hit) {
    if (hit == FX_HIT_HOLD) {
        g_app.fx_hold = !g_app.fx_hold;
        if (!g_app.fx_hold)  // releasing HOLD lets go of everything it held
            for (int k = 0; k < FX_COUNT; k++)
                if (g_app.fx_latched[k]) {
                    g_app.fx_latched[k] = false;
                    fx_set((FxKind)k, false, g_app.fx_x[k], g_app.fx_y[k]);
                }
        return;
    }
    if (hit == g_app.fx_sel && g_app.fx_latched[hit]) {  // tap a held effect again: off
        g_app.fx_latched[hit] = false;
        fx_set((FxKind)hit, false, g_app.fx_x[hit], g_app.fx_y[hit]);
    }
    g_app.fx_sel = hit;
}

// --------------------------------------------------------------- PUNCH ----
// Hold a pad: on (from the next 1/16); let go: off. Slide across the grid
// to go from one to the next. With HOLD on, a tap leaves a pad on (several
// can stack) and a second tap lets it go. The strip under the grid puts the
// last pad you touched on steps of the bar; recording, the pad you hold goes
// into the steps it plays on.
static bool s_punch_was_latched;
static uint16_t s_punch_fingers;  // pads held by punch_press()

static uint16_t punch_live(void) {
    uint16_t m = g_app.punch_latched | s_punch_fingers;
    if (g_app.punch_touch >= 0) m |= PUNCH_BIT(g_app.punch_touch);
    return m;
}

void punch_pad_down(int k) {
    g_app.punch_sel = k;
    g_app.punch_touch = k;
    s_punch_was_latched = (g_app.punch_latched & PUNCH_BIT(k)) != 0;
    punch_set_live(punch_live());
}

void punch_pad_move(int k) {
    if (k == g_app.punch_touch) return;
    g_app.punch_touch = k;  // (-1: slid off the grid)
    if (k >= 0) {
        g_app.punch_sel = k;
        s_punch_was_latched = (g_app.punch_latched & PUNCH_BIT(k)) != 0;
    }
    punch_set_live(punch_live());
}

void punch_pad_up(void) {
    const int k = g_app.punch_touch;
    if (k >= 0 && g_app.punch_hold) {
        if (s_punch_was_latched) g_app.punch_latched &= (uint16_t)~PUNCH_BIT(k);
        else g_app.punch_latched |= PUNCH_BIT(k);
    }
    g_app.punch_touch = -1;
    punch_set_live(punch_live());
}

// The same for fingers, which can hold several at once.
void punch_press(int k) {
    g_app.punch_sel = k;
    if (g_app.punch_hold) g_app.punch_latched ^= PUNCH_BIT(k);
    else s_punch_fingers |= PUNCH_BIT(k);
    punch_set_live(punch_live());
}
void punch_lift(uint16_t mask) {
    s_punch_fingers &= (uint16_t)~mask;
    punch_set_live(punch_live());
}

void punch_hold_toggle(void) {
    g_app.punch_hold = !g_app.punch_hold;
    if (!g_app.punch_hold) g_app.punch_latched = 0;  // HOLD off lets go of everything it held
    punch_set_live(punch_live());
}

// The strip: the selected pad on / off on that step of the bar on screen.
void punch_step_toggle(int cell) {
    const int step = g_app.bar_page * SEQ_STEPS + cell, k = g_app.punch_sel;
    if (step >= seq_len(&g_app.pattern)) return;
    const uint16_t m = g_app.pattern.punch[step] ^ PUNCH_BIT(k);
    seq_set_punch(step, m);
    g_app.pattern.punch[step] = m;
    char msg[40];
    snprintf(msg, sizeof(msg), "%s %s STEP %d", punch_name((PunchKind)k), (m & PUNCH_BIT(k)) ? "ON" : "OFF", step + 1);
    notice(msg);
}

void punch_mode(bool punch) {
    if (punch && !g_app.fx_punch) notice("PUNCH: HOLD A PAD. STRIP: ITS STEPS");
    g_app.fx_punch = punch;
}

// Each frame: tell the audio thread what's held; while recording, the pad
// under the stylus goes into the step it's playing on.
static void punch_update(void) {
    punch_set_live(punch_live());
    g_app.punch = punch_state();
    const SeqStatus *st = &g_app.seq;
    const uint16_t held = s_punch_fingers | (g_app.punch_touch >= 0 ? PUNCH_BIT(g_app.punch_touch) : 0);
    if (!st->playing || !st->recording || !held) return;
    const uint16_t rec = held & g_app.punch.active;
    const int step = g_app.punch.step;
    if (rec && step >= 0 && step < SEQ_STEPS_MAX && (g_app.pattern.punch[step] & rec) != rec) {
        seq_set_punch(step, g_app.pattern.punch[step] | rec);
        g_app.pattern.punch[step] |= rec;
    }
}

void set_param(int i, float v) {
    // Ignore sub-1% wobble from the resistive touchscreen.
    if (fabsf(v - g_app.params[i]) < 0.01f) return;
    g_app.params[i] = v;
    engine_set_param((EngineParam)i, v);
}

// ---------------------------------------------------------- sequencer ----

// The sequencer plays through the engine.
static void seq_out(int synth, int note, float velocity) {
    if (velocity > 0.0f)
        engine_note_on(synth, note, velocity);
    else
        engine_note_off(synth, note);
}

// --------------------------------------------------------------- roll ----

#define AUDITION_FRAMES 14
static int s_audition_pitch = -1, s_audition_frames, s_audition_synth = SYNTH_LEAD;

// Play a pitch briefly so you hear what you're placing.
void audition(int pitch) {
    if (s_audition_pitch >= 0) engine_note_off(s_audition_synth, s_audition_pitch);
    s_audition_synth = part_synth(g_app.part);
    engine_note_on(s_audition_synth, pitch, 0.7f);
    s_audition_pitch = pitch;
    s_audition_frames = AUDITION_FRAMES;
}

// The bar under the tape's playhead, on the picked track, as a file in the
// SAMPLES library, at the tempo it plays at now. Then onto a part if you like.
static int16_t s_bar_take[SAMPLER_MAX_FRAMES];
static int s_bar_frames;

bool tape_bar_to_sample(void) {
    const TapeStatus tp = tape_status();
    char msg[sizeof(g_app.notice)];
    if (tp.recording || tp.bounce) {
        notice("STOP RECORDING FIRST");
        return false;
    }
    int len = 0;
    const int16_t *data = tape_track_data(tp.track, &len);
    const float bar = tp.bar * TAPE_RATE;
    const int bar_no = (int)((float)tape_track_frame(tp.track, tp.seconds) / bar), a = (int)(bar_no * bar + 0.5f);
    int n = (int)(bar + 0.5f);
    if (!data || !tp.used[tp.track] || a >= len) {
        snprintf(msg, sizeof(msg), "NOTHING ON TAPE %c THERE", '1' + tp.track);
        notice(msg);
        return false;
    }
    if (a + n > len) n = len - a;
    const int rate = g_app.tape_link && tp.bpm > 0 ? TAPE_RATE * seq_status().bpm / tp.bpm : TAPE_RATE;
    int16_t *buf = malloc((size_t)n * sizeof(int16_t));
    if (!buf) {
        notice("NOT ENOUGH MEMORY");
        return false;
    }
    memcpy(buf, data + a, (size_t)n * sizeof(int16_t));
    sampler_normalise(buf, n);
    char name[SONG_NAME_MAX + 1], file[64], path[160];
    mkdir(SAMPLES_ROOT, 0777);
    for (int i = 1; i < 100; i++) {
        if (i == 1) snprintf(name, sizeof(name), "TAPE %c BAR %u", '1' + tp.track, (unsigned)(bar_no + 1) % 100);
        else snprintf(name, sizeof(name), "TAPE %c BAR %u-%d", '1' + tp.track, (unsigned)(bar_no + 1) % 100, i);
        sample_file_for(name, file, sizeof(file));
        sample_path(SAMPLES_ROOT, file, path, sizeof(path));
        if (!file_exists(path)) break;
    }
    const bool ok = wav_write(path, buf, n, rate);
    s_bar_frames = sampler_resample(buf, n, rate, s_bar_take, SAMPLER_MAX_FRAMES, SAMPLER_RATE);
    free(buf);
    if (!ok) {
        notice("SAVE FAILED");
        return false;
    }
    memcpy(g_app.tape_sample, name, sizeof(name));
    if (g_app.page == PAGE_SONGS && g_app.lib_samples) refresh_songs();
    snprintf(msg, sizeof(msg), "SAVED IN SAMPLES: %s", name);
    notice(msg);
    return true;
}

void tape_bar_use(int part) {
    if (!g_app.tape_sample[0] || !use_take(part, s_bar_take, s_bar_frames)) return;
    switch_part(part);
    select_sound(sound_sampler_index());
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "%s ON PART %d", g_app.tape_sample, part + 1);
    notice(msg);
}

static void audition_tick(void) {
    if (s_audition_pitch >= 0 && --s_audition_frames <= 0) {
        engine_note_off(s_audition_synth, s_audition_pitch);
        s_audition_pitch = -1;
    }
}

// ----------------------------------------------------------------- undo ----
// The last UNDO_LEVELS edits to the patterns, each kept as the slot it
// changed, as it was before. Every edit saves a level first: a stroke
// painted on the grid, a note added / moved / stretched / removed / made
// louder or a slide on the roll, a live take (a level per slot it records
// into), BAR, ✕, the dice, copying into a slot. A stroke or take that
// changed nothing gives its level back. Hold ✕ to undo, again and again;
// hold L too to redo.
#define UNDO_LEVELS 8
// Remember the source of a track only while its note or drum data matches.
// Undo and pattern copies carry these labels along with their notes.
typedef struct {
    int id;
    uint32_t sum;
} GrooveMark;
static GrooveMark s_groove[SEQ_SLOTS][PARTS + 1];
typedef struct {
    int slot;
    SeqPattern p;
    GrooveMark marks[PARTS + 1];
} UndoLevel;
static UndoLevel s_undo[UNDO_LEVELS], s_redo[UNDO_LEVELS];  // [n - 1] is the newest
static int s_undo_n, s_redo_n;
static int s_touch_level = -1;  // the level the touch in progress saved, or -1

static bool same_pattern(const SeqPattern *a, const SeqPattern *b) {
    if (seq_len(a) != seq_len(b) || a->count != b->count || a->accents != b->accents) return false;
    if (memcmp(a->drums, b->drums, sizeof(a->drums)) || memcmp(a->fx, b->fx, sizeof(a->fx)) ||
        memcmp(a->punch, b->punch, sizeof(a->punch)) || memcmp(a->late, b->late, sizeof(a->late)) || memcmp(a->again, b->again, sizeof(a->again)) ||
        memcmp(a->ghost, b->ghost, sizeof(a->ghost)) ||
        memcmp(a->shots, b->shots, sizeof(a->shots)) || memcmp(a->shot_late, b->shot_late, sizeof(a->shot_late)) ||
        memcmp(a->fx_x, b->fx_x, sizeof(a->fx_x)) || memcmp(a->fx_y, b->fx_y, sizeof(a->fx_y)))
        return false;
    for (int i = 0; i < a->count; i++) {
        const SeqRollNote *x = &a->notes[i], *y = &b->notes[i];
        if (x->step != y->step || x->pitch != y->pitch || x->len != y->len || x->vel != y->vel || x->part != y->part ||
            x->flags != y->flags)
            return false;
    }
    return true;
}

static void push_level(UndoLevel *stack, int *n, int slot) {
    if (*n == UNDO_LEVELS) {  // full: the oldest goes
        memmove(&stack[0], &stack[1], sizeof(UndoLevel) * (UNDO_LEVELS - 1));
        (*n)--;
    }
    stack[*n].slot = slot;
    seq_get_slot(slot, &stack[*n].p);
    memcpy(stack[*n].marks, s_groove[slot], sizeof(stack[*n].marks));
    (*n)++;
}

// Before an edit to `slot`: returns the level saved (for undo_settle).
static int undo_save(int slot) {
    push_level(s_undo, &s_undo_n, slot);
    return s_undo_n - 1;
}

static void undo_forget(void) {
    memset(s_groove, 0, sizeof(s_groove));
    s_undo_n = s_redo_n = 0;
    s_touch_level = -1;
}

// An edit made (rather than undone): what was undone can't be redone now.
static void undo_commit(void) { s_redo_n = 0; }

// Once a stroke or take is over: if it changed nothing, its level goes.
static void undo_settle(int level) {
    if (level < 0 || level != s_undo_n - 1) return;  // (gone, or not the newest any more)
    SeqPattern now;
    seq_get_slot(s_undo[level].slot, &now);
    if (same_pattern(&now, &s_undo[level].p))
        s_undo_n--;
    else
        undo_commit();
}

// A touch that's about to edit the current slot.
void undo_touch(void) {
    if (s_touch_level < 0) s_touch_level = undo_save(seq_status().slot);
}

void undo_touch_end(void) {
    undo_settle(s_touch_level);  // a stroke that changed nothing isn't an undo level
    s_touch_level = -1;
}

void undo_before_edit(void) {
    undo_save(seq_status().slot);
    undo_commit();
}

bool undo_any(bool redo) { return (redo ? s_redo_n : s_undo_n) > 0; }

void undo_step(bool redo) {
    UndoLevel *from = redo ? s_redo : s_undo, *to = redo ? s_undo : s_redo;
    int *nf = redo ? &s_redo_n : &s_undo_n, *nt = redo ? &s_undo_n : &s_redo_n;
    if (*nf == 0) {
        notice(redo ? "NOTHING TO REDO" : "NOTHING TO UNDO");
        return;
    }
    const UndoLevel *u = &from[--*nf];
    push_level(to, nt, u->slot);  // as it is now, to go back to
    seq_put_slot(u->slot, &u->p);
    memcpy(s_groove[u->slot], u->marks, sizeof(u->marks));
    char msg[sizeof(g_app.notice)];
    if (redo)
        snprintf(msg, sizeof(msg), "REDONE: PATTERN %c", 'A' + u->slot);
    else
        snprintf(msg, sizeof(msg), "UNDONE: PATTERN %c (L+HOLD: REDO)", 'A' + u->slot);
    notice(msg);
}

// Live takes: from when the sequencer is playing with ● on to when it
// stops, a level for each slot recorded into. (Once a frame, before input.)
static void undo_watch_take(void) {
    static bool was;
    static int slot = -1, level = -1;
    const bool rec = g_app.seq.playing && g_app.seq.recording;
    if (rec && (!was || g_app.seq.slot != slot)) {
        if (was) undo_settle(level);
        slot = g_app.seq.slot;
        level = undo_save(slot);
    } else if (!rec && was) {
        undo_settle(level);
        level = -1;
    }
    was = rec;
}

int roll_pitch(int row) { return music_roll_pitch(g_app.roll_scroll + row, g_app.roll_chromatic); }

void roll_scroll_by(int rows) {
    int max = music_roll_rows(g_app.roll_chromatic) - g_app.roll_rows;
    int v = g_app.roll_scroll + rows;
    g_app.roll_scroll = v < 0 ? 0 : v > max ? max : v;
}

typedef enum { ROLL_MOVE, ROLL_STRETCH } RollDrag;
static RollDrag s_roll_mode;
static SeqRollNote s_roll_orig;  // the note as it was when the drag began
static int s_roll_anchor_cell, s_roll_anchor_row, s_roll_last_cell, s_roll_last_row;
static bool s_roll_moved, s_roll_created;
static int s_roll_len = 1;  // length new notes get (the last one you set)

// Where a note ends, in SEQ_SUBs: its last step does; but a short one fills
// just its cell on a grid that isn't the steps.
static int note_pos(const SeqRollNote *n) { return n->step * SEQ_SUB + seq_note_late(n->flags); }
int roll_note_end(const SeqRollNote *n) {
    const int cells = grid_cells();
    if (n->len <= 1 && cells != SEQ_STEPS) return note_pos(n) + SEQ_STEPS * SEQ_SUB / cells;
    return (n->step + n->len) * SEQ_SUB;
}
static int cell_of(int pos) {
    const int cells = grid_cells(), c = pos * cells / (SEQ_STEPS * SEQ_SUB);
    return seq_cell_pos(c + 1, cells) <= pos ? c + 1 : c;
}

// This part's note in a cell: one that starts there, else one that sounds there.
static int note_in_cell(int cell, int pitch) {
    const int a = seq_cell_pos(cell, grid_cells()), b = seq_cell_pos(cell + 1, grid_cells());
    static SeqPattern p;
    seq_snapshot(&p);
    int found = -1;
    for (int i = 0; i < p.count; i++) {
        const SeqRollNote *n = &p.notes[i];
        if (n->part != g_app.part || n->pitch != pitch) continue;
        const int at = note_pos(n);
        if (at >= a && at < b) return i;
        if (at < a && roll_note_end(n) > a + 1) found = i;  // (+ 1: thirds of a beat don't divide evenly)
    }
    return found;
}

void roll_press(int cell, int row, bool right_half, RollTool tool) {
    const int pitch = roll_pitch(row), pos = seq_cell_pos(cell, grid_cells());
    g_app.roll_active = -1;
    if (pos >= seq_len(&g_app.pattern) * SEQ_SUB) return;
    undo_touch();  // whatever this touch does to the note, it can be undone
    int idx = note_in_cell(cell, pitch);
    if (idx >= 0 && tool == ROLL_TOOL_SLIDE) {
        SeqPattern pat;
        seq_snapshot(&pat);
        const int f = pat.notes[idx].flags;
        seq_roll_set_flags(idx, f ^ SEQ_NOTE_SLIDE);
        notice(f & SEQ_NOTE_SLIDE ? "SLIDE OFF" : "SLIDE: GLIDES ON (MONO + GLIDE)");
        return;
    }
    s_roll_moved = s_roll_created = false;
    if (idx < 0) {  // empty: a new note, which a drag to the right stretches
        const int len = grid_cells() > SEQ_STEPS ? 1 : s_roll_len;  // (on a fine grid: a short one)
        idx = seq_roll_add_at(g_app.part, pos, pitch, len, (int)(SEQ_VEL_SYNTH * 255));
        if (idx < 0) return;  // pattern full
        s_roll_created = true;
        s_roll_mode = ROLL_STRETCH;
        audition(pitch);
    }
    SeqPattern pat;
    seq_snapshot(&pat);
    s_roll_orig = pat.notes[idx];
    if (!s_roll_created) {
        // Grab the last cell of a note to stretch it, anywhere else to move it.
        const int first = cell_of(note_pos(&s_roll_orig)), last = cell_of(roll_note_end(&s_roll_orig) - 2);
        s_roll_mode = (cell >= last && (last > first || right_half)) ? ROLL_STRETCH : ROLL_MOVE;
    }
    g_app.roll_active = idx;
    s_roll_anchor_cell = s_roll_last_cell = cell;
    s_roll_anchor_row = s_roll_last_row = row;
}

void roll_move(int cell, int row) {
    const int idx = g_app.roll_active;
    if (idx < 0 || (cell == s_roll_last_cell && row == s_roll_last_row)) return;
    s_roll_last_cell = cell;
    s_roll_last_row = row;
    s_roll_moved = true;
    const int cells = grid_cells(), was = note_pos(&s_roll_orig), from = cell_of(was);
    if (s_roll_mode == ROLL_STRETCH) {
        // To the end of the cell: that many steps, or (within its own) the shortest.
        const int end = seq_cell_pos(cell + 1, cells);
        int len = (end - s_roll_orig.step * SEQ_SUB + SEQ_SUB / 2) / SEQ_SUB;
        if (len < 1 || cell <= from) len = 1;
        seq_roll_set_at(idx, was, s_roll_orig.pitch, len);
        s_roll_len = len;
        return;
    }
    // As many cells along as the finger; what it was off the grid by, it stays.
    const int count = seq_bars(&g_app.pattern) * cells;
    int to = from + cell - s_roll_anchor_cell;
    to = to < 0 ? 0 : to >= count ? count - 1 : to;
    const int pos = seq_cell_pos(to, cells) + was - seq_cell_pos(from, cells);
    int rows = music_roll_rows(g_app.roll_chromatic);
    int abs_row = music_roll_row(s_roll_orig.pitch, g_app.roll_chromatic) + (row - s_roll_anchor_row);
    abs_row = abs_row < 0 ? 0 : abs_row >= rows ? rows - 1 : abs_row;
    int pitch = row == s_roll_anchor_row ? s_roll_orig.pitch : music_roll_pitch(abs_row, g_app.roll_chromatic);
    SeqPattern pat;
    seq_snapshot(&pat);
    if (idx < pat.count && pat.notes[idx].pitch != pitch) audition(pitch);
    seq_roll_set_at(idx, pos, pitch, s_roll_orig.len);
}

void roll_lift(RollTool tool) {
    if (!s_roll_moved && !s_roll_created && g_app.roll_active >= 0) {
        if (tool == ROLL_TOOL_VEL) {  // normal -> loud -> soft -> normal
            const int v = g_app.pattern.notes[g_app.roll_active].vel;
            seq_roll_set_vel(g_app.roll_active, v > 200 ? 90 : v < 120 ? (int)(SEQ_VEL_SYNTH * 255) : 255);
        } else {
            seq_roll_remove(g_app.roll_active);
        }
    }
    g_app.roll_active = -1;
}

int grid_cells(void) { return seq_grid_cells(seq_quantize()); }
int row_cells(int row) { return row == 0 || row == SEQ_ROW_ACCENT ? SEQ_STEPS : grid_cells(); }

bool cell_on(int cell, int row) {
    int tmp[4];
    if (row == 0) return seq_notes_at(&g_app.pattern, g_app.part, cell, tmp, 4) > 0;
    if (row == SEQ_ROW_ACCENT) return (g_app.pattern.accents >> cell) & 1ull;
    const int from = seq_cell_pos(cell, grid_cells()), to = seq_cell_pos(cell + 1, grid_cells());
    for (int step = from / SEQ_SUB; step * SEQ_SUB < to && step < SEQ_STEPS_MAX; step++) {
        int at[2];
        const int count = seq_drum_hits(&g_app.pattern, step, row - 1, at);
        for (int k = 0; k < count; k++)
            if (step * SEQ_SUB + at[k] >= from && step * SEQ_SUB + at[k] < to) return true;
    }
    return false;
}

void paint_cell(int cell, int row, bool on) {
    const int from = seq_cell_pos(cell, grid_cells());
    if (row == 0)
        seq_set_synth(g_app.part, cell, on ? &s_last_note : NULL);
    else if (row == SEQ_ROW_ACCENT)
        seq_set_accent(cell, on);
    else if (!on)
        seq_take_drums(from, seq_cell_pos(cell + 1, grid_cells()), row - 1);
    else if (!cell_on(cell, row))
        seq_put_drum(from, row - 1);
}

int drum_marks(int step, int lane, int at[2], int width[2]) {
    const int count = seq_drum_hits(&g_app.pattern, step, lane, at), cells = grid_cells();
    for (int k = 0; k < count; k++) {
        width[k] = cells == SEQ_STEPS ? SEQ_SUB - at[k] : SEQ_STEPS * SEQ_SUB / cells;
        if (k + 1 < count && at[k] + width[k] > at[k + 1]) width[k] = at[k + 1] - at[k];
        if (width[k] < 4) width[k] = 4;
    }
    return count;
}

// ✕: in the piano roll, only the current part's notes; on the grid, the
// whole pattern.
void clear_pattern(void) {
    if (g_app.lanes_view) {
        clear_track(PARTS + 1);
        return;
    }
    undo_before_edit();
    if (g_app.roll_view) {
        SeqPattern p = g_app.pattern;
        p.count = 0;
        seq_set_part_pattern(g_app.part, &p);  // drums and accents stay as they are
    } else {
        seq_clear();
    }
}

// A one-bar pattern repeated out to `len` steps.
static void repeat_bar(SeqPattern *p, int len) {
    p->len = (uint8_t)len;
    const int n = p->count;
    for (int s = SEQ_STEPS; s < len; s++) {
        p->drums[s] = p->drums[s % SEQ_STEPS];
        p->late[s] = p->late[s % SEQ_STEPS];
        p->again[s] = p->again[s % SEQ_STEPS];
        p->ghost[s] = p->ghost[s % SEQ_STEPS];
        if ((p->accents >> (s % SEQ_STEPS)) & 1ull) p->accents |= 1ull << s;
    }
    for (int start = SEQ_STEPS; start < len; start += SEQ_STEPS)
        for (int i = 0; i < n && p->count < SEQ_NOTES; i++) {
            p->notes[p->count] = p->notes[i];
            p->notes[p->count++].step = (uint8_t)(p->notes[i].step + start);
        }
}

// A new groove: new drums, and new notes for this part only.
void dice_pattern(void) {
    undo_before_edit();
    SeqPattern p;
    dice_groove(&p, (uint32_t)svcGetSystemTick() ^ (g_app.frame * 2654435761u), g_app.octave);
    repeat_bar(&p, seq_len(&g_app.pattern));  // a longer pattern gets it in every bar
    seq_set_part_pattern(g_app.part, &p);
    for (int k = 0; k < MUSIC_KEYS; k += 2) ui_seq_struck(k, k & 2);  // celebrate the roll
}

// The same, for one track only: a part's notes, or (PARTS) the drums.
void clear_track(int track) {
    undo_before_edit();
    SeqPattern p = g_app.pattern;
    if (track < PARTS) {
        p.count = 0;
        seq_set_part_pattern(track, &p);
        return;
    }
    if (track > PARTS) {
        for (int k = 0; k < SHOT_PADS; k++) seq_take_shots(0, SEQ_STEPS_MAX * SEQ_SUB, k);
        return;
    }
    memset(p.drums, 0, sizeof(p.drums));
    memset(p.late, 0, sizeof(p.late));
    memset(p.again, 0, sizeof(p.again));
    memset(p.ghost, 0, sizeof(p.ghost));
    p.accents = 0;
    seq_set_pattern(&p);
}

void dice_track(int track) {
    undo_before_edit();
    SeqPattern p = g_app.pattern, d;
    dice_groove(&d, (uint32_t)svcGetSystemTick() ^ (g_app.frame * 2654435761u), g_app.octave);
    repeat_bar(&d, seq_len(&p));
    if (track < PARTS) {
        memcpy(d.drums, p.drums, sizeof(d.drums));
        memcpy(d.late, p.late, sizeof(d.late));
        memcpy(d.again, p.again, sizeof(d.again));
        memcpy(d.ghost, p.ghost, sizeof(d.ghost));
        d.accents = p.accents;
        seq_set_part_pattern(track, &d);
        return;
    }
    memcpy(p.drums, d.drums, sizeof(p.drums));
    memcpy(p.late, d.late, sizeof(p.late));
    memcpy(p.again, d.again, sizeof(p.again));
    memcpy(p.ghost, d.ghost, sizeof(p.ghost));
    p.accents = d.accents;
    seq_set_pattern(&p);
}

static uint32_t sum_add(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t part_sum(const SeqPattern *p, int target) {
    const int len = seq_len(p);
    uint32_t h = sum_add(2166136261u, (uint32_t)len);
    if (target == PARTS) {
        for (int s = 0; s < len; s++) h = sum_add(sum_add(sum_add(sum_add(h, p->ghost[s]), p->drums[s]), p->late[s]), p->again[s]);
        return sum_add(sum_add(h, (uint32_t)p->accents), (uint32_t)(p->accents >> 32));
    }
    uint32_t all = 0;  // (the notes' order may change)
    for (int i = 0; i < p->count; i++) {
        const SeqRollNote *n = &p->notes[i];
        if (n->part == target && n->step < len)
            all += sum_add(sum_add(sum_add(sum_add(sum_add(2166136261u, n->step), n->pitch), n->len), n->flags), n->vel);
    }
    return all ? sum_add(h, all) : 0;
}
int groove_at(int slot, const SeqPattern *p, int target) {
    if (target < 0 || target > PARTS || !s_groove[slot][target].sum) return -1;
    return part_sum(p, target) == s_groove[slot][target].sum ? s_groove[slot][target].id : -1;
}
int groove_here(int target) { return groove_at(g_app.seq.slot, &g_app.pattern, target); }

void groove_saved(int slot, const SeqPattern *snapshot, int track, int id) {
    SeqPattern current;
    seq_get_slot(slot, &current);
    const uint32_t sum = part_sum(snapshot, track);
    if (sum == part_sum(&current, track)) s_groove[slot][track] = (GrooveMark){id, sum};
}

// The pattern's length changes: what repeats into the new bars is still that one.
static void groove_set_bars(int bars) {
    int had[PARTS + 1];
    seq_snapshot(&g_app.pattern);
    g_app.seq = seq_status();
    for (int t = 0; t <= PARTS; t++) had[t] = groove_here(t);
    seq_set_bars(bars);
    seq_snapshot(&g_app.pattern);
    for (int t = 0; t <= PARTS; t++)
        if (had[t] >= 0) s_groove[g_app.seq.slot][t].sum = part_sum(&g_app.pattern, t);
}

// Prepare the entire change off the audio thread. A longer riff extends the
// other tracks, a shorter riff repeats. No partial load if it won't all fit.
bool place_riff(const SeqPattern *riff, int target, int id) {
    if (target < 0 || target > PARTS || (target == PARTS) != (riff->count == 0)) return false;
    if (riff->len != 16 && riff->len != 32 && riff->len != 64) return false;
    const int slot = seq_status().slot;
    SeqPattern p;
    seq_get_slot(slot, &p);
    const int old = seq_len(&p), span = seq_len(riff), len = old > span ? old : span;
    int had[PARTS + 1];
    for (int t = 0; t <= PARTS; t++)
        had[t] = s_groove[slot][t].sum && s_groove[slot][t].sum == part_sum(&p, t);

    int kept = 0;
    for (int k = 0; k < p.count; k++) {
        const SeqRollNote n = p.notes[k];
        if (n.part != target && (old == len || n.step < old)) p.notes[kept++] = n;
    }
    if (kept * (len / old) + riff->count * (len / span) > SEQ_NOTES) {
        notice("RIFF WON'T FIT. PATTERN UNCHANGED");
        return false;
    }
    p.count = (uint8_t)kept;
    if (old < len) seq_pattern_bars(&p, seq_bars(riff));
    if (target == PARTS) {
        p.accents = 0;
        for (int s = 0; s < len; s++) {
            const int k = s % span;
            p.drums[s] = riff->drums[k];
            p.late[s] = riff->late[k];
            p.again[s] = riff->again[k];
            p.ghost[s] = riff->ghost[k];
            if ((riff->accents >> k) & 1ull) p.accents |= 1ull << s;
        }
    } else {
        int lo = ROLL_HIGH, hi = ROLL_LOW;
        for (int start = 0; start < len; start += span)
            for (int k = 0; k < riff->count; k++) {
                SeqRollNote n = riff->notes[k];
                n.step += start;
                n.part = (uint8_t)target;
                p.notes[p.count++] = n;
                if (n.pitch < lo) lo = n.pitch;
                if (n.pitch > hi) hi = n.pitch;
            }
        roll_scroll_by(music_roll_row((lo + hi) / 2, g_app.roll_chromatic) - g_app.roll_rows / 2 - g_app.roll_scroll);
    }
    undo_save(slot);
    undo_commit();
    seq_put_slot(slot, &p);
    for (int t = 0; t <= PARTS; t++)
        if (t == target || had[t]) s_groove[slot][t].sum = part_sum(&p, t);
    s_groove[slot][target].id = id;
    for (int k = 0; k < MUSIC_KEYS; k += 2) ui_seq_struck(k, target == PARTS);
    return true;
}

bool groove_pick(int genre, int i) {
    SeqPattern g;
    const int kind = groove_kind(i);
    groove_make(genre, i, &g);
    if (!place_riff(&g, kind == GROOVE_DRUMS ? PARTS : g_app.part, genre * GROOVES + i)) return false;
    if (!g_app.groove_sounds) return true;
    if (kind == GROOVE_DRUMS) {
        if (!g_app.kit.edited && g_app.kit.kit != groove_kit(genre)) {
            drum_kit_stock(&g_app.kit, groove_kit(genre));
            apply_kit();
        }
    } else {
        for (int k = 0; k < sound_count(); k++)
            if (!strcmp(sound_get(k)->name, groove_sound(genre, i))) {
                const bool recalled = k < SOUND_MEMORY && s_sound_mem[g_app.part][k].kept;
                if (k != g_app.sound) select_sound(k);
                // Only supply articulation on a pristine factory sound.
                PartEdit *pe = part_edit();
                if (!recalled && !pe->snaps && !pe->cur.set && !pe->cur.mono && pe->cur.unison == 1)
                    for (int j = 0; j < g.count; j++)
                        if (g.notes[j].flags & SEQ_NOTE_SLIDE) {
                            pe->cur.mono = 1;
                            edit_set(&pe->cur, ED_GLIDE, edit_norm(ED_GLIDE, kind == GROOVE_BASS ? 55 : 32));
                            apply_edit();
                            break;
                        }
                break;
            }
    }
    return true;
}

// A genre's usual tempo and swing.
void groove_tempo(int genre) {
    seq_set_bpm(groove_bpm(genre));
    seq_set_swing(groove_swing(genre));
    char msg[sizeof(g_app.notice)];
    const int pct = (int)(groove_swing(genre) / SEQ_SWING_MAX * 100 + 0.5f);
    if (pct) snprintf(msg, sizeof(msg), "%d BPM, SWING %d%%", groove_bpm(genre), pct);
    else snprintf(msg, sizeof(msg), "%d BPM, NO SWING", groove_bpm(genre));
    notice(msg);
}

const char *quantize_name(int q) {
    static const char *const kName[SEQ_Q_COUNT] = {"OFF", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4"};
    return q >= 0 && q < SEQ_Q_COUNT ? kName[q] : "?";
}
void quantize_track(int track) {
    const int q = seq_quantize();
    if (q == SEQ_Q_OFF) {
        notice("QUANTIZE IS OFF: PICK A GRID");
        return;
    }
    undo_before_edit();
    seq_quantize_part(track, q);
    char msg[sizeof(g_app.notice)];
    if (track < PARTS) snprintf(msg, sizeof(msg), "PART %c MOVED TO THE %s GRID", '1' + track, quantize_name(q));
    else snprintf(msg, sizeof(msg), "%s MOVED TO THE %s GRID", track > PARTS ? "SHOTS" : "DRUMS", quantize_name(q));
    notice(msg);
}

void record_toggle(void) { seq_set_recording(!g_app.seq.recording); }

void pattern_length_next(void) {
    const int bars = seq_bars(&g_app.pattern), next = bars == 1 ? 2 : bars == 2 ? 4 : 1;
    undo_before_edit();
    groove_set_bars(next);
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "PATTERN %c: %d BAR%s", 'A' + g_app.seq.slot, next, next > 1 ? "S" : "");
    notice(msg);
}

void pattern_copy_to(int slot) {
    const int from = seq_status().slot;
    undo_save(slot);
    undo_commit();
    seq_copy_to_slot(slot);  // a variation, ready to edit
    if (from != slot) memcpy(s_groove[slot], s_groove[from], sizeof(s_groove[slot]));
    ui_key_struck(slot, PLAY_CHORD);
}

void pattern_slot(int slot) {
    if (g_app.arr_view && g_app.arr_sel >= 0) {  // SONG sheet: the picked row plays this slot
        arr_set_slot(slot);
        if (!g_app.seq.playing) seq_select_slot(slot);
        return;
    }
    g_app.arr_view = false;
    if (g_app.seq.song) {  // (the song would only move on from it)
        char msg[sizeof(g_app.notice)];
        seq_set_song(false);
        snprintf(msg, sizeof(msg), "BACK TO PATTERN %c", 'A' + slot);
        notice(msg);
    }
    seq_select_slot(slot);
}

// PLAY plays the song, or just the pattern you're on.
void song_mode(bool on) {
    if (!on) g_app.arr_view = false;
    if (on == seq_status().song) return;
    seq_set_song(on);
    char msg[sizeof(g_app.notice)];
    if (on) snprintf(msg, sizeof(msg), g_app.arr.count ? "PLAY PLAYS THE SONG" : "PLAY GOES THROUGH YOUR PATTERNS");
    else snprintf(msg, sizeof(msg), "BACK TO PATTERN %c", 'A' + g_app.seq.slot);
    notice(msg);
    g_app.seq = seq_status();
}
void song_toggle(void) { song_mode(!seq_status().song); }

// The song from its first row, or stop.
void song_play(void) {
    if (s_bnc.on) {
        bounce_cancel();
        return;
    }
    const SeqStatus st = seq_status();
    if (st.playing && st.song) {
        start_pressed();
        return;
    }
    if (st.playing) start_pressed();
    seq_set_song(true);
    start_pressed();
}

// Visual echo of the sequencer: bursts and key flashes for each step fired.
static void follow_sequencer(void) {
    if (g_app.seq.fired == s_seen_fired) return;
    s_seen_fired = g_app.seq.fired;
    if (!g_app.seq.playing) return;
    const int step = g_app.seq.step;
    // The keys light up for what they would play: the drums only on the
    // grid (whose drum lanes are the keys) or while R makes them drums;
    // elsewhere -- the piano roll, SYNTH... -- just the current part's notes.
    const bool keys_are_drums = g_app.mode == PLAY_DRUM || (g_app.page == PAGE_SEQ && !g_app.roll_view && !g_app.lanes_view && !g_app.arr_view && !g_app.groove_view && !g_app.quant_view);
    const bool drums_muted = (g_app.seq.muted >> PARTS) & 1u;
    for (int lane = 0; lane < SEQ_LANES && !drums_muted; lane++)
        if ((g_app.pattern.drums[step] >> lane) & 1u) {
            ui_seq_struck(lane, true);
            if (keys_are_drums) s_flash[lane] = FLASH_FRAMES;
        }
    if (!((g_app.seq.muted >> MIX_SHOTS) & 1u))
        for (int k = 0; k < SHOT_PADS; k++)
            if (((g_app.pattern.shots[step] >> k) & 1u) && shot_full(k)) ui_seq_struck(k, true);
    int pitches[8];
    // Every part's notes fire bursts; only the current part lights the keys.
    for (int part = 0; part < PARTS; part++) {
        if ((g_app.seq.muted >> part) & 1u) continue;
        int n = seq_notes_at(&g_app.pattern, part, step, pitches, 8);
        for (int i = 0; i < n && i < 8; i++) {
            int key = music_key_of_pitch(pitches[i]);
            if (key < 0) continue;
            ui_seq_struck(key, false);
            if (part == g_app.part && g_app.mode != PLAY_DRUM && !shots_on_keys()) s_flash[key] = FLASH_FRAMES;
        }
    }
}

void edit_env_from(const float *p) {
    SynthEdit *e = &part_edit()->cur;
    static const EditParam env[4] = {ED_ATTACK, ED_DECAY, ED_SUSTAIN, ED_RELEASE};
    for (int i = 0; i < 4; i++)
        if (fabsf(p[env[i]] - e->p[env[i]]) > 0.001f) edit_set(e, env[i], p[env[i]]);
    apply_edit();
}

// MORPH: the edit (and the two macros) t of the way from A to B.
void edit_morph_to(float t) {
    PartEdit *pe = part_edit();
    pe->morph = t;
    if (pe->snaps != 3) return;
    edit_morph(&pe->snap[0], &pe->snap[1], t, &pe->cur);
    for (int m = 0; m < SOUND_MACROS; m++)
        g_app.macro[m] = pe->snap_macro[0][m] + (pe->snap_macro[1][m] - pe->snap_macro[0][m]) * t;
    if (sound_edit_key(g_app.sound, &pe->cur) != s_edit_key[g_app.part]) {
        apply_edit();  // reloads, macros included
    } else {
        for (int m = 0; m < SOUND_MACROS; m++) engine_set_macro(g_app.part, g_app.sound, m, g_app.macro[m]);
        engine_apply_edit(g_app.part, &pe->cur);
    }
}

void kit_hear(int lane) {
    int n[MUSIC_MAX_NOTES];
    music_key_notes(lane, PLAY_DRUM, 0, n);
    engine_note_on(SYNTH_DRUMS, n[0], 0.85f);
    if (lane >= 0 && lane < DRUM_LANES) g_app.drum_flash[lane] = 8;
}

void kit_step(int dir) {
    drum_lane_step(&g_app.kit, g_app.kit_lane, dir);
    apply_kit();
    kit_hear(g_app.kit_lane);
}

// SAMPLER, chopped: the slices onto the drum lanes, one each (KICK gets
// slice 1...), and the KIT opens to show them.
void slices_to_kit(void) {
    const int part = g_app.part;
    const SampleEdit *e = &g_app.sample_edit[part];
    const int n = e->slices < DRUM_LANES ? e->slices : DRUM_LANES;
    int done = 0;
    for (int k = 0; k < n; k++) {
        int first, len = sampler_region(e, s_take_frames[part], k, &first);
        done += lane_take(k, s_take_buf[part] + first, len);
    }
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "%d SLICES ON THE DRUM LANES", done);
    notice(msg);
    g_app.kit_view = true;
    g_app.edit_view = g_app.shots_view = false;
}

static void update_lit_keys(void) {
    memset(g_app.key_lit, 0, sizeof(g_app.key_lit));
    memset(g_app.live_pitch, 0, sizeof(g_app.live_pitch));
    for (int s = 0; s < NUM_SOURCES; s++) {
        const Held *h = &s_held[s];
        if (h->key < 0) continue;
        g_app.key_lit[h->key] = true;
        if (h->synth == SYNTH_DRUMS) continue;
        for (int i = 0; i < h->count; i++)  // what's sounding live, for the roll
            if (h->notes[i] >= 0 && h->notes[i] < 128) g_app.live_pitch[h->notes[i] >> 3] |= (uint8_t)(1u << (h->notes[i] & 7));
    }
    if (s_audition_pitch >= 0 && s_audition_pitch < 128)
        g_app.live_pitch[s_audition_pitch >> 3] |= (uint8_t)(1u << (s_audition_pitch & 7));
    for (int k = 0; k < MUSIC_KEYS; k++)
        if (s_flash[k] > 0) {
            g_app.key_lit[k] = true;
            s_flash[k]--;
        }
    for (int k = 0; k < SHOT_PADS && shots_on_keys(); k++) g_app.key_lit[k] |= g_app.shot_now[k] >= 0.0f;
}

// ------------------------------------------------------ the EDIT layer ----

void edit_reset_now(void) {
    release_all();
    edit_reset_sound();
    reload_sound();
    notice("EDIT RESET: THE SOUND AS DESIGNED");
}

void edit_mono_toggle(void) {
    SynthEdit *e = &part_edit()->cur;
    e->mono = !e->mono;
    apply_edit();
    notice(e->mono ? "MONO: ONE NOTE AT A TIME, GLIDES" : "POLY: CHORDS AGAIN");
}

void edit_unison(int u) {
    if (sound_unison_kind(g_app.sound) != 1) {
        notice(sound_unison_kind(g_app.sound) ? "BUILT IN: DETUNE SPREADS IT" : "NO UNISON ON THIS SOUND");
        return;
    }
    SynthEdit *e = &part_edit()->cur;
    e->unison = (uint8_t)(u < 1 ? 1 : u > UNISON_MAX ? UNISON_MAX : u);
    apply_edit();
    char msg[sizeof(g_app.notice)];
    const int v = sound_edit_voices(g_app.sound, e);
    snprintf(msg, sizeof(msg), "UNISON x%d: %d VOICE%s LEFT", e->unison, v, v == 1 ? "" : "S");
    notice(msg);
}

void edit_lfo_target(int t) {
    SynthEdit *e = &part_edit()->cur;
    e->lfo_target = (uint8_t)(t < 0 ? 0 : t >= LFO_TARGETS ? LFO_TARGETS - 1 : t);
    if (!((e->set >> ED_LFO_DEPTH) & 1u)) edit_set(e, ED_LFO_DEPTH, 0.4f);  // so you hear it
    apply_edit();
}

void edit_mutate_now(void) {
    edit_mutate(&part_edit()->cur, 0.12f, (uint32_t)svcGetSystemTick() ^ (g_app.frame * 2654435761u));
    apply_edit();
    ui_key_struck((int)(g_app.frame % MUSIC_KEYS), PLAY_NOTE);
}

void edit_store(int sn) {  // the sound as it is now
    PartEdit *pe = part_edit();
    pe->snap[sn] = pe->cur;
    memcpy(pe->snap_macro[sn], g_app.macro, sizeof(pe->snap_macro[sn]));
    pe->snaps |= (uint8_t)(1u << sn);
    pe->morph = (float)sn;
    notice(pe->snaps == 3 ? "A AND B STORED: SLIDE MORPH" : sn ? "B STORED" : "A STORED");
}

void kit_change(int dir) {
    const int n = drum_kit_count(), k = (g_app.kit.kit + (dir > 0 ? 1 : n - 1)) % n;
    drum_kit_stock(&g_app.kit, k);
    apply_kit();
    kit_hear(0);
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "KIT %d/%d: %s", k + 1, n, drum_kit_name(k));
    notice(msg);
}

// ------------------------------------------------------ the SAMPLER ----

static void mic_listen(int pad, int max_frames) {
    if (!g_app.mic_ok || g_app.mic_rec) return;
    release_all();
    shots_hush();  // (it would hear them)
    mic_start(max_frames);
    s_mic_part = g_app.part;
    g_app.mic_rec = mic_recording();
    g_app.mic_pad = g_app.mic_rec ? pad : -1;
    g_app.mic_secs = 0.0f;
}
void mic_begin(void) { mic_listen(-1, SAMPLER_MAX_FRAMES); }
void shot_mic_begin(void) { mic_listen(g_app.shot_sel, SHOT_MAX_FRAMES); }

void mic_end(void) {
    if (g_app.mic_rec) finish_recording();
}

void chop_cycle(void) {
    SampleEdit *e = &g_app.sample_edit[g_app.part];
    e->slices = e->slices == 0 ? 4 : e->slices == 4 ? 8 : 0;
    if (e->slices) {
        const int hits = sampler_auto_chop(s_take_buf[g_app.part], s_take_frames[g_app.part], e);
        char msg[sizeof(g_app.notice)];
        if (hits == e->slices - 1)
            snprintf(msg, sizeof(msg), "CHOP %d: CUT AT THE HITS", e->slices);
        else if (hits > 0)
            snprintf(msg, sizeof(msg), "CHOP %d: %d CUTS ON HITS", e->slices, hits);
        else
            snprintf(msg, sizeof(msg), "CHOP %d: EVEN SLICES", e->slices);
        notice(msg);
    }
    reload_take();
}

void take_hear(float pos) {
    const SampleEdit *e = &g_app.sample_edit[g_app.part];
    int k = -1;
    for (int b = 0; e->slices && b < e->slices; b++)
        if (pos >= sampler_bound(e, b) && pos < sampler_bound(e, b + 1)) k = b;
    int pitch[MUSIC_MAX_NOTES];
    music_key_notes(k >= 0 ? k : 0, PLAY_NOTE, 0, pitch);  // the key that plays slice k
    audition(pitch[0]);
    g_app.smp_flash = k;
    g_app.smp_flash_frames = 12;
}

void take_drag(int grab, float v) {
    SampleEdit *e = &g_app.sample_edit[g_app.part];
    const float min_len = 0.02f;
    if (grab >= SMP_GRAB_CUT) {  // a cut moves between its neighbours
        const int k = grab - SMP_GRAB_CUT;
        const float room = 0.006f, lo = sampler_bound(e, k) + room, hi = sampler_bound(e, k + 2) - room;
        if (lo < hi) e->cut[k] = v < lo ? lo : v > hi ? hi : v;
    } else if (grab == 1) {
        e->start = v > e->end - min_len ? e->end - min_len : v;
        sampler_edit_clamp(e);  // pushes cuts along
    } else if (grab == 2) {
        e->end = v < e->start + min_len ? e->start + min_len : v;
        sampler_edit_clamp(e);
    }
}

void take_drop(int grab) {
    if (grab < 1 || (grab > 2 && grab < SMP_GRAB_CUT)) return;
    SampleEdit *e = &g_app.sample_edit[g_app.part];
    const int16_t *take = s_take_buf[g_app.part];  // snapped, so the slice doesn't click
    const int frames = s_take_frames[g_app.part];
    if (grab == 1) e->start = sampler_snap(take, frames, e->start);
    if (grab == 2) e->end = sampler_snap(take, frames, e->end);
    if (grab >= SMP_GRAB_CUT) {
        const int k = grab - SMP_GRAB_CUT;
        e->cut[k] = sampler_snap(take, frames, e->cut[k]);
    }
    reload_take();
}

// What to put on a drum lane: the take of the part you were on or, if it has
// none, the first that does. START..END of it.
void kit_lane_from_sampler(void) {
    int part = g_app.part, first;
    for (int k = 0; k < PARTS && !s_take_user[part]; k++) part = k;
    if (!s_take_user[part]) {
        notice("RECORD OR LOAD A SAMPLE FIRST");
        return;
    }
    const int n = sampler_region(&g_app.sample_edit[part], s_take_frames[part], -1, &first);
    if (!lane_take(g_app.kit_lane, s_take_buf[part] + first, n)) return;
    kit_hear(g_app.kit_lane);
    char msg[sizeof(g_app.notice)];
    snprintf(msg, sizeof(msg), "PART %d'S SAMPLE ON %s", part + 1, drum_lane_name(g_app.kit_lane));
    notice(msg);
}

// ----------------------------------------------------------- options ----

#define OPTIONS_PATH STORAGE_DIR "/options.cfg"
static bool s_options_changed;
static char s_seen_version[40];
#ifdef __3DS__
void controls_changed(void) { s_options_changed = true; }
#endif

static void options_apply(void) {
    click_set(g_app.opt.click);
    seq_set_count_in(g_app.opt.count_in);
}
static void options_changed(void) {
    s_options_changed = true;
    options_apply();
}
static void options_save(void) {
    s_options_changed = false;
#if !defined(VM_DEMO) && !defined(VM_STORY)
    FILE *f = fopen(OPTIONS_PATH, "w");
    if (!f) return;
    fprintf(f, "theme=%d\nclick=%d\ncount=%d\ncalm=%d\nskip_home=%d\n", s_theme, g_app.opt.click, g_app.opt.count_in, g_app.opt.calm,
            g_app.opt.skip_home);
    if (s_seen_version[0]) fprintf(f, "seen_version=%s\n", s_seen_version);
#ifdef __3DS__
    char buttons[CTL_COUNT + 1];
    controls_encode(buttons);
    fprintf(f, "buttons=%s\n", buttons);
#endif
    fclose(f);
#endif
}
// False: there's no theme in it (then it's the one the last build kept with the song).
static bool options_load(void) {
    bool theme = false;
    s_seen_version[0] = 0;
#if !defined(VM_DEMO) && !defined(VM_STORY)
    FILE *f = fopen(OPTIONS_PATH, "r");
    char line[64], name[32];
    int v;
    while (f && fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "seen_version=", 13)) {
            line[strcspn(line, "\r\n")] = 0;
            snprintf(s_seen_version, sizeof(s_seen_version), "%.39s", line + 13);
            continue;
        }
#ifdef __3DS__
        if (!strncmp(line, "buttons=", 8)) {
            line[strcspn(line, "\r\n")] = 0;
            controls_decode(line + 8);
            continue;
        }
#endif
        if (sscanf(line, "%31[a-z_]=%d", name, &v) != 2) continue;
        if (!strcmp(name, "theme") && v >= 0 && v < ui_theme_count()) s_theme = v, theme = true;
        if (!strcmp(name, "click") && v >= 0 && v < CLICK_MODES) g_app.opt.click = v;
        if (!strcmp(name, "count")) g_app.opt.count_in = v != 0;
        if (!strcmp(name, "calm")) g_app.opt.calm = v != 0;
        if (!strcmp(name, "skip_home")) g_app.opt.skip_home = v != 0;
    }
    if (f) fclose(f);
#endif
    options_apply();
    return theme;
}

const char *option_name(int o) {
    static const char *const kName[OPTION_COUNT] = {"THEME", "METRONOME", "COUNT-IN", "MOTION", "OPEN ON"};
    return kName[o];
}
const char *option_value(int o) {
    static const char *const kClick[CLICK_MODES] = {"OFF", "WHEN RECORDING", "ALWAYS"};
    switch (o) {
        case OPT_THEME: return ui_theme_name(s_theme);
        case OPT_CLICK: return kClick[g_app.opt.click];
        case OPT_COUNT_IN: return g_app.opt.count_in ? "1 BAR" : "OFF";
        case OPT_MOTION: return g_app.opt.calm ? "CALM" : "FULL";
        default: return g_app.opt.skip_home ? "MY SONG" : "THIS MENU";
    }
}
const char *option_about(int o) {
    switch (o) {
        case OPT_THEME: return "THE COLOURS AND SHAPES OF EVERYTHING";
        case OPT_CLICK: return "ONLY YOU HEAR IT: IT'S NEVER RECORDED";
        case OPT_COUNT_IN: return "FOUR BEATS BEFORE A RECORDING STARTS";
        case OPT_MOTION: return g_app.opt.calm ? "THE BACKGROUNDS KEEP STILL" : "THE BACKGROUNDS DRIFT";
        default: return "WHERE THE APP STARTS";
    }
}
void option_step(int o, int dir) {
    switch (o) {
        case OPT_THEME: theme_step(dir); return;
        case OPT_CLICK: g_app.opt.click = (g_app.opt.click + dir + CLICK_MODES) % CLICK_MODES; break;
        case OPT_COUNT_IN: g_app.opt.count_in = !g_app.opt.count_in; break;
        case OPT_MOTION: g_app.opt.calm = !g_app.opt.calm; break;
        default: g_app.opt.skip_home = !g_app.opt.skip_home; break;
    }
    options_changed();
}

// --------------------------------------------------------------- HOME ----

#ifndef VM_VERSION
#define VM_VERSION ""
#endif
static const char *version_id(void) {
    const char *from = VM_VERSION;
    if (*from == 'v') from++;
    return *from >= '0' && *from <= '9' && strncmp(from, "0.0.0", 5) ? from : "";
}

const char *app_version(void) {
    static char v[40];
    const char *from = version_id();
    if (!*from) return "DEV BUILD";
    snprintf(v, sizeof(v), "VERSION %.30s", from);
    for (char *c = v; *c; c++)
        if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
    return v;
}

static const Release releases[] = {
#include "vm_releases.inc"
};

// Match previews and betas to their base version, but keep the full build
// string in options so the stable release gets its own unread badge.
static int release_start(void) {
    const char *id = version_id();
    size_t n = strcspn(id, "-+");
    for (size_t i = 0; i < sizeof(releases) / sizeof(*releases); i++)
        if (strlen(releases[i].version) == n && !strncmp(id, releases[i].version, n)) return (int)i;
    return 0;
}

bool release_unread(void) { return *version_id() && strcmp(s_seen_version, version_id()); }
int release_count(void) { return (int)(sizeof(releases) / sizeof(*releases)) - release_start(); }
const Release *release_current(void) { return &releases[release_start() + g_app.release_page]; }
const char *release_label(void) {
    if (!g_app.release_page && *version_id()) return app_version() + sizeof("VERSION ") - 1;
    return release_current()->version;
}
void release_step(int delta) {
    int next = g_app.release_page + delta;
    if (next >= 0 && next < release_count()) g_app.release_page = next;
}

void home_open(HomeView view) {
    if (g_app.page != PAGE_HOME) release_all();
    if (g_app.lib_samples) open_library(false);  // (the library borrows the songs' list)
    g_app.page = PAGE_HOME;
    g_app.home = view;
    if (view == HOME_RELEASES) {
        g_app.release_page = 0;
        if (release_unread()) {
            snprintf(s_seen_version, sizeof(s_seen_version), "%s", version_id());
            s_options_changed = true;
        }
    }
    g_app.confirm_name[0] = '\0';
    if (view == HOME_MIXES) {
        g_app.mix_count = mixes_list(MIXES_ROOT, g_app.mixes, MIXES_MAX);
        g_app.mix_sel = -1;
        g_app.mix_scroll = 0;
    }
}

void home_new_song(void) {
    start_job(JOB_NEW, NULL, "NEW SONG...");
    g_app.page = PAGE_SOUND;
}

static void mix_path(int i, char *out, size_t len) { snprintf(out, len, "%s/%s.wav", MIXES_ROOT, g_app.mixes[i].name); }

void mix_toggle(int i) {
    if (i < 0 || i >= g_app.mix_count) return;
    const bool stop = i == g_app.mix_sel && mix_status().playing;
    g_app.mix_sel = i;
    if (stop) {
        mix_stop();
        return;
    }
    if (g_app.mixdown) {
        notice("WAIT FOR THE MIXDOWN");
        return;
    }
    stop_transports();
    char path[200];
    mix_path(i, path, sizeof(path));
    if (!mix_play(path)) notice("CAN'T PLAY THAT ONE");
}

void mix_remove(int i) {
    if (i < 0 || i >= g_app.mix_count) return;
    if (i == g_app.mix_sel) mix_stop();
    char path[200];
    mix_path(i, path, sizeof(path));
    remove(path);
    const int scroll = g_app.mix_scroll;
    home_open(HOME_MIXES);
    g_app.mix_scroll = scroll < g_app.mix_count ? scroll : 0;
}

// Once a frame. A mix plays while its list is up, and nothing else does.
static void mix_player_tick(void) {
    if (mix_status().playing && (g_app.page != PAGE_HOME || g_app.home != HOME_MIXES || seq_status().playing || g_app.mixdown)) mix_stop();
    mix_fill();
    g_app.mix_now = mix_status();
}

// ------------------------------------------------------------ the app ----

void core_init(void) {
#ifdef __3DS__
    controls_reset();
#endif
    for (int s = 0; s < NUM_SOURCES; s++) s_held[s].key = -1;
    g_app.patch = 0;
    g_app.active_slider = -1;
    g_app.page = PAGE_SOUND;
    for (int k = 0; k < FX_COUNT; k++) g_app.fx_x[k] = g_app.fx_y[k] = 0.5f;
    g_app.punch_touch = g_app.mic_pad = -1;

    romfsInit();  // the drum kits' samples live in the app's romfs
    engine_init();
    drum_kit_stock(&g_app.kit, 0);
    g_app.kit_lane = 0;
    seq_init(seq_out);
    // Buttons and the touchscreen are read once a frame: on average a press
    // happened half a frame before we see it. Live recording allows for it.
    seq_set_input_delay(engine_sample_rate() / 120);
    g_app.slot_hold = -1;
    g_app.part_hold = -1;
    g_app.roll_active = -1;
    g_app.roll_rows = ROLL_ROWS;
    g_app.song_rows = SONG_ROWS;
    g_app.roll_scroll = music_roll_row(57, false);  // A3 at the bottom: middle C sits low on the roll
    const float initial[PARAM_COUNT] = {0.5f, 0.15f, 0.25f, 0.4f};
    for (int i = 0; i < PARAM_COUNT; i++) g_app.params[i] = initial[i];
    default_parts();
    g_app.mix_strip = -1;
    g_app.mix_grab = MIX_GRAB_NONE;
    mix_default();
    g_app.arr_sel = -1;
    g_app.song_btn_hold = -1;
    g_app.dice_hold = g_app.rec_hold = -1;
    for (int t = 0; t < TAPE_TRACKS; t++) g_app.tape_on[t].slot = TAPE_ANY_SLOT;
    g_app.bounce_merge = true;
    g_app.bar_hold = -1;
    set_key(0, 0);
    set_arp(&(SeqArp){false, ARP_UP, ARP_16TH, 1});
    for (int k = 0; k < PARTS; k++) sampler_edit_default(&g_app.sample_edit[k]);
    empty_shots();
#ifndef __ANDROID__
    mkdir("sdmc:/3ds", 0777);
#endif
    mkdir(STORAGE_DIR, 0777);
    {
        SaveState st;
        bool old_takes = false;
        const bool themed = options_load();
        if (storage_load(STORAGE_PATH, &st)) {
            if (!themed) s_theme = ((st.theme % ui_theme_count()) + ui_theme_count()) % ui_theme_count();
            restore(&st);
#ifndef VM_DEMO
            load_lanes(STORAGE_DIR);  // the drum lanes' own samples
#endif
            s_restored_tape = st;
            s_restored_unsaved = st.unsaved;
            s_restored_tape_changed = st.tape_changed;
            s_restored_mic_changed = st.mic_changed;
            old_takes = st.takes_shared;
        }
        ui_set_theme(s_theme);
#ifndef VM_DEMO
        load_takes(STORAGE_DIR, old_takes ? &st : NULL);
        load_shots(STORAGE_DIR);
        if (old_takes) sync_scratch_takes();  // each part's from here on
#else
        for (int k = 0; k < PARTS; k++) load_boing(k);
#endif
        g_app.seq = seq_status();
        seq_snapshot(&g_app.pattern);
        capture(&s_saved);  // what is on disk now
        s_seen = s_saved;
        if (old_takes) s_saved.bpm = 0;  // (saved again soon: the file should say so too)
    }
    g_app.tape_link = true;
    g_app.tape_hold_track = -1;
    tape_init();  // before the audio thread starts using it
#ifndef VM_DEMO
    load_tape();  // needs the tape memory from tape_init
#endif
    restore_tape(&s_restored_tape);
    capture_tape(&s_saved);
    capture_tape(&s_seen);
    g_app.audio_ok = audio_out_init();
    g_app.mic_ok = mic_init();
    mkdir(SONGS_ROOT, 0777);
    g_app.song_hold = -1;
    song_mark_clean();  // what was restored matches the song's folder...
    s_force_dirty = s_restored_unsaved;  // ...unless the autosave says it didn't
    for (int t = 0; t < TAPE_TRACKS; t++)  // tracks changed before the restart stay "changed"
        if ((s_restored_tape_changed >> t) & 1u) s_song_track_gen[t] = ~tape_track_generation(t);
    if (s_restored_mic_changed) {
        s_song_mic_gen = ~s_mic_gen;
        for (int k = 0; k < SHOT_PADS; k++) s_song_shot_gen[k] = ~s_shot_gen[k];
    }
    g_app.song_dirty = s_force_dirty;
    refresh_songs();
    g_app.mix_sel = g_app.home_hold = -1;
#if !defined(VM_DEMO) && !defined(VM_STORY)
    if (!g_app.opt.skip_home) home_open(HOME_MENU);
#endif
}

void core_frame_begin(void) {
    g_app.seq = seq_status();
    undo_watch_take();  // (before this frame's playing can record anything)
    seq_snapshot(&g_app.pattern);
    seq_get_arrangement(&g_app.arr);
    {   // the bar on screen: within the pattern; following the playhead while recording live
        const int bars = seq_bars(&g_app.pattern);
        if (g_app.seq.playing && g_app.seq.recording) {
            g_app.bar_page = g_app.seq.step / SEQ_STEPS;
            if (g_app.seq_zoom) g_app.seq_second = g_app.seq.step % SEQ_STEPS >= SEQ_STEPS / 2;
        }
        if (g_app.bar_page >= bars) g_app.bar_page = bars - 1;
        if (g_app.bar_page < 0) g_app.bar_page = 0;
    }
    fx_set_tempo((float)g_app.seq.bpm);
    g_app.fx = fx_state();
    g_app.tape = tape_status();
    {   // a take ran to the end of the tape: it stopped there
        static uint32_t ends;
        if (g_app.tape.ends != ends) {
            if (ends != 0 || g_app.frame > 1) {
                g_app.tape_armed = false;
                tape_record(false);
                if (seq_status().playing && g_app.tape_link) seq_toggle_play();
                notice("END OF THE TAPE: TAKE STOPPED");
            }
            ends = g_app.tape.ends;
        }
    }
    {   // a take that was running when the song ended has had its tail
        static uint32_t overs;
        if (g_app.tape.overs != overs) {
            g_app.tape_armed = false;
            notice("THE SONG IS OVER: TAKE DONE");
        }
        overs = g_app.tape.overs;
    }
    {   // however the sequencer stopped, a tape linked to it doesn't run on
        static bool was_playing;
        if (was_playing && !g_app.seq.playing && g_app.tape_link && !g_app.tape.recording && g_app.tape.playing && !s_bnc.on) tape_play(false);
        was_playing = g_app.seq.playing;
    }
    tape_follow(g_app.tape_link);
    watch_takes();
    bounce_tick();
}

void core_frame_end(void) {
    if (g_app.notice_frames > 0) g_app.notice_frames--;
    g_app.notice_age++;
    {   // KIT: lanes light up as they're hit (by the pattern, or the keys)
        static uint32_t fired;
        if (g_app.seq.playing && g_app.seq.fired != fired) {
            fired = g_app.seq.fired;
            const int step = g_app.seq.step;
            const uint8_t hits = step >= 0 && step < SEQ_STEPS_MAX ? g_app.pattern.drums[step] : 0;
            for (int l = 0; l < DRUM_LANES; l++)
                if ((hits >> l) & 1u) g_app.drum_flash[l] = 6;
        }
        for (int l = 0; l < DRUM_LANES; l++)
            if (g_app.drum_flash[l] > 0) g_app.drum_flash[l]--;
    }
#ifndef VM_DEMO
    if (g_app.frame % 30 == 0) {
        update_song_dirty();  // first, so the autosave's "unsaved" is current
        autosave(false);
        if (s_options_changed && !seq_status().playing) options_save();
    }
#ifdef __ANDROID__
    if (vm_android_save_requested()) {  // going into the background, where Android may end the app unasked
        update_song_dirty();
        autosave(true);
        if (s_options_changed) options_save();
        save_tape();
    }
#endif
    if (g_app.page == PAGE_SONGS) {  // read tempo / patterns for visible rows, two a frame
        int filled = 0;
        for (int r = 0; r < g_app.song_rows && filled < 2; r++) {
            int i = g_app.song_scroll + r;
            if (i < g_app.song_count && g_app.songs[i].bpm < 0) {
                if (!song_info(SONGS_ROOT, &g_app.songs[i])) g_app.songs[i].bpm = 0;
                filled++;
            }
        }
    }
    {   // the tape just stopped: a good moment to write its tracks
        static bool was_playing;
        if (was_playing && !g_app.tape.playing) save_tape_soon();
        was_playing = g_app.tape.playing;
        tape_writer_tick();
    }
#endif
    follow_sequencer();
    audition_tick();
    if (g_app.mic_rec) {
        bool room = mic_poll();
        g_app.mic_level = mic_level();
        g_app.mic_secs = (float)mic_frames() / SAMPLER_RATE;
        if (!room) finish_recording();  // the take is full: stop by itself
    }
    update_lit_keys();
    mix_update();
    if (g_app.smp_flash_frames > 0) g_app.smp_flash_frames--;
    for (int k = 0; k < SHOT_PADS; k++) g_app.shot_now[k] = shots_at(k);
    fx_automation();
    punch_update();
    mixdown_tick();
    mix_player_tick();
}

void core_run_job(void) {
    run_job();
    g_app.frame++;
}

void core_exit(void) {
    if (g_app.mixdown) mixdown_finish();  // quitting mid-mixdown: keep what was recorded
    mix_stop();
    if (s_options_changed) options_save();
#ifndef VM_DEMO
    update_song_dirty();
    autosave(true);
    tape_play(false);
    save_tape();
#else
    (void)save_tape;
    (void)save_tape_soon;
    (void)tape_writer_tick;
    (void)load_tape;
    (void)autosave;  // the attract build never touches the SD card
#endif
    if (g_app.seq.playing) seq_toggle_play();
    release_all();
    mic_exit();
    audio_out_exit();
    tape_exit();
    engine_exit();
}
