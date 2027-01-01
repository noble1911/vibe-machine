// storage.c -- see storage.h.
//
// Format: "VIBE", u16 version, u16 payload length, then fields written one
// by one (little-endian, as the 3DS and every build machine are), then a
// simple checksum. Writing field by field keeps struct padding out of it.

#include "storage.h"

#include <stdio.h>
#include <string.h>

#define VERSION 18 // 2: slots, accents, song, swing; 3: name; 4: unsaved; 5: changed audio; 6: roll; 7: parts; 8: mixer;
                   // 9: tape sources; 10: sample edit; 11: arrangement, tape mutes;
                   // 12: FX automation; 13: patterns of 1-4 bars, 128 notes; 14: key, arp;
                   // 15: mixer ECHO / VERB sends; 16: note flags (slide), synth EDIT, DRAW waves;
                   // 17: CHOP cut points; 18: PUNCH-ins per step
#define MAX_PAYLOAD 28672  // (builds before the SHOTS read 20480 at most: far more than most songs take)
#define OLD_STRIPS (PARTS + 1)  // the strips there were before the SHOTS: theirs is at the end

typedef struct {
    uint8_t buf[MAX_PAYLOAD];
    size_t n;
    bool ok;
} Writer;

static void put(Writer *w, const void *p, size_t len) {
    if (w->n + len > MAX_PAYLOAD) {
        w->ok = false;
        return;
    }
    memcpy(w->buf + w->n, p, len);
    w->n += len;
}

typedef struct {
    const uint8_t *buf;
    size_t n, pos;
    bool ok;
} Reader;

static void get(Reader *r, void *p, size_t len) {
    if (r->pos + len > r->n) {
        r->ok = false;
        memset(p, 0, len);
        return;
    }
    memcpy(p, r->buf + r->pos, len);
    r->pos += len;
}

static uint32_t checksum(const uint8_t *p, size_t n) {
    uint32_t h = 2166136261u;  // FNV-1a
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

static void put_pattern(Writer *w, const SeqPattern *p) {
    const uint8_t len = (uint8_t)seq_len(p);
    put(w, &len, 1);
    put(w, p->drums, SEQ_STEPS_MAX);
    put(w, &p->accents, 8);
    put(w, &p->count, 1);
    for (int i = 0; i < p->count; i++) {
        const SeqRollNote *n = &p->notes[i];
        uint8_t b[6] = {n->step, n->pitch, n->len, n->vel, n->part, n->flags};
        put(w, b, 6);
    }
}

// version 13: length, 64 steps of drums, 64 accent bits, then the notes.
// versions 6-12: one bar: 16 steps of drums, 16 accent bits, the notes.
// versions 1-5: drums, one note-or-chord per step, then (2+) accents; each
// becomes one-step-long roll notes.
static void get_pattern(Reader *r, SeqPattern *p, int version) {
    memset(p, 0, sizeof(*p));
    p->len = SEQ_STEPS;
    if (version >= 13) {
        get(r, &p->len, 1);
        if (p->len != 16 && p->len != 32 && p->len != 64) r->ok = false;
        get(r, p->drums, SEQ_STEPS_MAX);
        get(r, &p->accents, 8);
    } else {
        get(r, p->drums, SEQ_STEPS);
    }
    if (version >= 6) {
        if (version < 13) {
            uint16_t acc;
            get(r, &acc, 2);
            p->accents = acc;
        }
        get(r, &p->count, 1);
        if (p->count > SEQ_NOTES || (version < 13 && p->count > 64)) {
            r->ok = false;
            return;
        }
        const int bytes = version >= 16 ? 6 : version >= 7 ? 5 : 4;  // 7 adds the part, 16 the flags
        const int len = seq_len(p);
        for (int i = 0; i < p->count; i++) {
            uint8_t b[6] = {0, 0, 0, 0, 0, 0};
            get(r, b, (size_t)bytes);
            p->notes[i] = (SeqRollNote){b[0], b[1], b[2], b[3], b[4], b[5]};
            if (b[0] >= len || b[2] < 1 || b[2] > SEQ_STEPS_MAX || b[1] > 127 || b[4] >= PARTS) r->ok = false;
        }
        return;
    }
    for (int s = 0; s < SEQ_STEPS; s++) {
        uint8_t key, count, notes[MUSIC_MAX_NOTES];
        get(r, &key, 1);
        get(r, &count, 1);
        get(r, notes, MUSIC_MAX_NOTES);
        if (count > MUSIC_MAX_NOTES) r->ok = false;
        for (int i = 0; i < count && i < MUSIC_MAX_NOTES && p->count < SEQ_NOTES; i++)
            p->notes[p->count++] = (SeqRollNote){(uint8_t)s, notes[i], 1, (uint8_t)(SEQ_VEL_SYNTH * 255), 0, 0};
    }
    if (version >= 2) {
        uint16_t acc;
        get(r, &acc, 2);
        p->accents = acc;
    }
}

// What's on a tape track, in the file: as it was before the SHOTS, which
// took the bit after the drums' (they're bit 6 there).
static uint8_t tape_bits_out(uint8_t m) {
    const int strips = m & ((1 << OLD_STRIPS) - 1);
    return (uint8_t)(strips | (m & TAPE_HAS_MIX ? 0x10 : 0) | (m & TAPE_HAS_TAKE ? 0x20 : 0) | ((m >> MIX_SHOTS) & 1) << 6);
}
static uint8_t tape_bits_in(uint8_t f) {
    const int strips = f & ((1 << OLD_STRIPS) - 1);
    return (uint8_t)(strips | (f & 0x10 ? TAPE_HAS_MIX : 0) | (f & 0x20 ? TAPE_HAS_TAKE : 0) | ((f >> 6) & 1) << MIX_SHOTS);
}

// A value for each step, mostly nothing: which steps have one, and those.
static void put_some(Writer *w, const uint32_t v[SEQ_STEPS_MAX]) {
    uint64_t some = 0;
    for (int s = 0; s < SEQ_STEPS_MAX; s++)
        if (v[s]) some |= 1ull << s;
    put(w, &some, 8);
    for (int s = 0; s < SEQ_STEPS_MAX; s++)
        if (v[s]) put(w, &v[s], 4);
}

static void put_edit(Writer *w, const SynthEdit *e) {
    put(w, e->p, sizeof(e->p));
    put(w, &e->set, sizeof(e->set));
    const uint8_t b[3] = {e->lfo_target, e->mono, e->unison};
    put(w, b, 3);
}

static void encode(Writer *w, const SaveState *st) {
    // Part 1 sits where older versions kept their single sound.
    int32_t ints[] = {st->theme, sound_to_file(st->parts[0].sound), st->parts[0].patch, st->octave, st->bpm};
    put(w, ints, sizeof(ints));
    put(w, st->parts[0].macro, sizeof(st->parts[0].macro));
    put(w, st->params, sizeof(st->params));
    put(w, st->fx_x, sizeof(st->fx_x));
    put(w, st->fx_y, sizeof(st->fx_y));
    int32_t slot = st->slot;
    uint8_t song = st->song;
    put(w, &slot, sizeof(slot));
    put(w, &song, 1);
    put(w, &st->swing, sizeof(st->swing));
    for (int i = 0; i < SEQ_SLOTS; i++) put_pattern(w, &st->slots[i]);
    put(w, st->name, sizeof(st->name));
    uint8_t unsaved = st->unsaved, mic = st->mic_changed;
    put(w, &unsaved, 1);
    put(w, &st->tape_changed, 1);
    put(w, &mic, 1);
    uint8_t part = (uint8_t)st->part;
    put(w, &part, 1);
    put(w, &st->muted, 1);
    for (int k = 1; k < PARTS; k++) {
        int32_t sp[2] = {sound_to_file(st->parts[k].sound), st->parts[k].patch};
        put(w, sp, sizeof(sp));
        put(w, st->parts[k].macro, sizeof(st->parts[k].macro));
    }
    for (int k = 0; k < OLD_STRIPS; k++) {  // version 8
        put(w, &st->mix[k].level, sizeof(float));
        put(w, st->mix[k].knob, sizeof(float) * MIX_KNOBS);
    }
    put(w, &st->solo, 1);
    put(w, st->tape_source, sizeof(st->tape_source));  // version 9
    const SampleEdit *take = &st->parts[0].take;  // version 10 (one for the song; every part's is at the end)
    put(w, &take->start, sizeof(float));
    put(w, &take->end, sizeof(float));
    put(w, &take->slices, 1);
    uint8_t loop = st->arr.loop;  // version 11
    put(w, &st->arr.count, 1);
    put(w, &loop, 1);
    for (int i = 0; i < SEQ_ARR_ROWS; i++) {
        const uint16_t m = st->arr.rows[i].mutes;  // (the strips there were, then the tape; the shots' are at the end)
        const uint8_t row[3] = {st->arr.rows[i].slot, st->arr.rows[i].reps, (uint8_t)((m & ((1 << OLD_STRIPS) - 1)) | (m >> SEQ_ARR_TAPE) << OLD_STRIPS)};
        put(w, row, 3);
    }
    put(w, &st->tape_muted, 1);
    for (int i = 0; i < SEQ_SLOTS; i++) {  // version 12 (13: all 64 steps)
        put(w, st->slots[i].fx, SEQ_STEPS_MAX);
        put(w, st->slots[i].fx_x, SEQ_STEPS_MAX);
        put(w, st->slots[i].fx_y, SEQ_STEPS_MAX);
    }
    const uint8_t extra[6] = {st->key_root, st->key_scale, st->arp.on, st->arp.mode, st->arp.rate, st->arp.octaves};
    put(w, extra, sizeof(extra));  // version 14
    for (int k = 0; k < PARTS; k++) {  // version 16
        const PartEdit *pe = &st->parts[k].pe;
        put_edit(w, &pe->cur);
        put_edit(w, &pe->snap[0]);
        put_edit(w, &pe->snap[1]);
        put(w, pe->snap_macro, sizeof(pe->snap_macro));
        put(w, &pe->snaps, 1);
        put(w, &pe->morph, sizeof(float));
        put(w, st->parts[k].wave.pt, DRAW_POINTS);
    }
    put(w, take->cut, sizeof(take->cut));  // version 17
    put(w, &st->kit.kit, 1);
    put(w, &st->kit.edited, 1);
    for (int k = 0; k < DRUM_LANES; k++) {
        const uint8_t b[4] = {(uint8_t)(st->kit.lane[k].preset & 0xFF), (uint8_t)(st->kit.lane[k].preset >> 8),
                              (uint8_t)st->kit.lane[k].tune, st->kit.lane[k].level};
        put(w, b, 4);
    }
    for (int i = 0; i < SEQ_SLOTS; i++)  // version 18
        for (int st_ = 0; st_ < SEQ_STEPS_MAX; st_++) {
            const uint16_t m = st->slots[i].punch[st_];
            const uint8_t b[2] = {(uint8_t)(m & 0xFF), (uint8_t)(m >> 8)};
            put(w, b, 2);
        }
    // Still version 18, so builds that stop reading here still open the song:
    // the tape's tempo and loops.
    const uint8_t tape[2] = {(uint8_t)(st->tape_bpm & 0xFF), (uint8_t)(st->tape_bpm >> 8)};
    put(w, tape, 2);
    put(w, st->tape_loop, TAPE_TRACKS);
    // QUANTIZE, and the drums that aren't quite on their step: for each slot
    // which steps have some, and those.
    const uint8_t q = (uint8_t)st->quantize;
    put(w, &q, 1);
    for (int i = 0; i < SEQ_SLOTS; i++) put_some(w, st->slots[i].late);
    for (int i = 0; i < SEQ_SLOTS; i++) put_some(w, st->slots[i].again);  // ...and a lane's second hit on a step
    put(w, st->tape_tail, TAPE_TRACKS);  // what's on the tape
    for (int t = 0; t < TAPE_TRACKS; t++) {
        const uint8_t on[3] = {tape_bits_out(st->tape_on[t].parts), st->tape_on[t].slot, tape_bits_out(st->tape_on[t].live)};
        put(w, on, 3);
    }
    for (int k = 0; k < PARTS; k++) {  // each part's take
        const SampleEdit *e = &st->parts[k].take;
        put(w, &e->start, sizeof(float));
        put(w, &e->end, sizeof(float));
        put(w, &e->slices, 1);
        put(w, e->cut, sizeof(e->cut));
    }
    // The SHOTS: their strip, the rows they're silent in, the pads, and where
    // each starts.
    put(w, &st->mix[MIX_SHOTS].level, sizeof(float));
    put(w, st->mix[MIX_SHOTS].knob, sizeof(float) * MIX_KNOBS);
    uint32_t silent = 0;
    _Static_assert(SEQ_ARR_ROWS <= 32, "a bit a row");
    for (int i = 0; i < SEQ_ARR_ROWS; i++) silent |= (uint32_t)((st->arr.rows[i].mutes >> MIX_SHOTS) & 1u) << i;
    put(w, &silent, 4);
    for (int k = 0; k < SHOT_PADS; k++) {
        const ShotPad *p = &st->shot[k];
        put(w, p->name, sizeof(p->name));
        put(w, &p->start, sizeof(float));
        put(w, &p->end, sizeof(float));
        put(w, &p->level, sizeof(float));
        put(w, &p->tune, 1);
        put(w, &p->over, 1);
    }
    for (int i = 0; i < SEQ_SLOTS; i++) {
        uint32_t on[SEQ_STEPS_MAX];
        for (int s = 0; s < SEQ_STEPS_MAX; s++) on[s] = st->slots[i].shots[s];
        put_some(w, on);
        put_some(w, st->slots[i].shot_late);
    }
    // MY SYNTHS: each part's own copy. (Nothing here if there are none.)
    // Optional v18 tail after the three synth records. Older readers
    // stop there. Don't grow songs that have no ghost strokes.
    bool ghosts = false;
    for (int i = 0; i < SEQ_SLOTS; i++)
        for (int s = 0; s < SEQ_STEPS_MAX; s++) ghosts |= st->slots[i].ghost[s] != 0;
    bool crews = ghosts;
    for (int k = 0; k < PARTS; k++) crews |= !crew_empty(&st->crew[k]);
    for (int k = 0; crews && k < PARTS; k++) {
        uint8_t b[CREW_PACK_MAX];
        const uint16_t n = crew_empty(&st->crew[k]) ? 0 : (uint16_t)crew_pack(&st->crew[k], b, sizeof(b));
        put(w, &n, 2);
        put(w, b, n);
    }
    if (ghosts)
        for (int i = 0; i < SEQ_SLOTS; i++) put(w, st->slots[i].ghost, SEQ_STEPS_MAX);
}

static void get_some(Reader *r, uint32_t v[SEQ_STEPS_MAX]) {
    uint64_t some = 0;
    get(r, &some, 8);
    for (int s = 0; s < SEQ_STEPS_MAX; s++)
        if ((some >> s) & 1ull) get(r, &v[s], 4);
}

static void get_edit(Reader *r, SynthEdit *e) {
    get(r, e->p, sizeof(e->p));
    get(r, &e->set, sizeof(e->set));
    uint8_t b[3];
    get(r, b, 3);
    e->lfo_target = b[0];
    e->mono = b[1];
    e->unison = b[2];
    edit_clamp(e);
}

// From before each part had a take of its own.
static void share_take(SaveState *st, const SampleEdit *e) {
    st->takes_shared = true;
    for (int k = 0; k < PARTS; k++) {
        st->parts[k].take = *e;
        if (st->parts[k].sound != SOUND_OLD_SAMPLE) continue;
        st->parts[k].sound = SOUND_SAMPLER;
        sampler_edit_default(&st->parts[k].take);  // SAMPLE played all of it
        st->takes_own |= (uint8_t)(1u << k);
    }
}

// version 1 files hold one pattern (no accents); it becomes slot A.
static void decode(Reader *r, SaveState *st, int version) {
    SampleEdit shared;
    memset(&shared, 0, sizeof(shared));  // (padding too: states are compared with memcmp)
    sampler_edit_default(&shared);
    int32_t ints[5];
    get(r, ints, sizeof(ints));
    st->theme = ints[0];
    st->parts[0].sound = ints[1];
    st->parts[0].patch = ints[2];
    st->octave = ints[3];
    st->bpm = ints[4];
    get(r, st->parts[0].macro, sizeof(st->parts[0].macro));
    for (int k = 1; k < PARTS; k++) st->parts[k].sound = -1;  // older files: defaults
    st->part = 0;
    st->muted = 0;
    for (int k = 0; k < OLD_STRIPS; k++) mixer_strip_default(&st->mix[k]);
    mixer_shots_default(&st->mix[MIX_SHOTS]);
    for (int k = 0; k < SHOT_PADS; k++) shot_pad_default(&st->shot[k]);
    st->solo = 0;
    for (int t = 0; t < TAPE_TRACKS; t++) st->tape_source[t] = TAPE_SRC_ALL, st->tape_on[t].slot = TAPE_ANY_SLOT;
    st->old_mic_macros = version < 10;
    get(r, st->params, sizeof(st->params));
    get(r, st->fx_x, sizeof(st->fx_x));
    get(r, st->fx_y, sizeof(st->fx_y));
    memset(st->slots, 0, sizeof(st->slots));
    st->slot = 0;
    st->song = false;
    st->swing = 0.0f;
    if (version == 1) {
        get_pattern(r, &st->slots[0], 1);
        share_take(st, &shared);
        return;
    }
    int32_t slot;
    uint8_t song;
    get(r, &slot, sizeof(slot));
    get(r, &song, 1);
    get(r, &st->swing, sizeof(st->swing));
    st->slot = slot >= 0 && slot < SEQ_SLOTS ? slot : 0;
    st->song = song != 0;
    for (int i = 0; i < SEQ_SLOTS; i++) get_pattern(r, &st->slots[i], version);
    if (version >= 3) {
        get(r, st->name, sizeof(st->name));
        st->name[sizeof(st->name) - 1] = '\0';
    }
    if (version >= 4) {
        uint8_t unsaved;
        get(r, &unsaved, 1);
        st->unsaved = unsaved != 0;
    }
    if (version >= 5) {
        uint8_t mic;
        get(r, &st->tape_changed, 1);
        get(r, &mic, 1);
        st->mic_changed = mic != 0;
    }
    if (version >= 7) {
        uint8_t part;
        get(r, &part, 1);
        get(r, &st->muted, 1);
        st->part = part < PARTS ? part : 0;
        for (int k = 1; k < PARTS; k++) {
            int32_t sp[2];
            get(r, sp, sizeof(sp));
            st->parts[k].sound = sp[0];
            st->parts[k].patch = sp[1];
            get(r, st->parts[k].macro, sizeof(st->parts[k].macro));
        }
    }
    if (version >= 8) {
        for (int k = 0; k < OLD_STRIPS; k++) {
            get(r, &st->mix[k].level, sizeof(float));
            // Version 15 added the ECHO / VERB sends (the last two knobs);
            // older songs keep the full sends they effectively had.
            const int knobs = version >= 15 ? MIX_KNOBS : MIX_ECHO;
            get(r, st->mix[k].knob, sizeof(float) * (size_t)knobs);
            if (!(st->mix[k].level >= 0.0f && st->mix[k].level <= 1.0f)) r->ok = false;  // NaN fails too
            for (int i = 0; i < MIX_KNOBS; i++)
                if (!(st->mix[k].knob[i] >= 0.0f && st->mix[k].knob[i] <= 1.0f)) r->ok = false;
        }
        get(r, &st->solo, 1);
        st->solo &= (uint8_t)((1u << MIX_STRIPS) - 1);
    }
    if (version >= 9) {
        get(r, st->tape_source, sizeof(st->tape_source));
        for (int t = 0; t < TAPE_TRACKS; t++)
            if (st->tape_source[t] < TAPE_SRC_ALL || st->tape_source[t] >= MIX_STRIPS) r->ok = false;
    }
    if (version >= 10) {
        get(r, &shared.start, sizeof(float));
        get(r, &shared.end, sizeof(float));
        get(r, &shared.slices, 1);
        SampleEdit e = shared;
        sampler_edit_clamp(&e);
        if (e.start != shared.start || e.end != shared.end || e.slices != shared.slices) r->ok = false;  // out of range: damaged
    }
    if (version >= 11) {
        uint8_t loop;
        get(r, &st->arr.count, 1);
        get(r, &loop, 1);
        st->arr.loop = loop != 0;
        if (st->arr.count > SEQ_ARR_ROWS) r->ok = false;
        for (int i = 0; i < SEQ_ARR_ROWS; i++) {
            uint8_t row[3];
            get(r, row, 3);
            st->arr.rows[i] = (SeqArrRow){row[0], row[1], (uint16_t)((row[2] & ((1 << OLD_STRIPS) - 1)) | (row[2] >> OLD_STRIPS) << SEQ_ARR_TAPE)};
            if (i < st->arr.count && (row[0] >= SEQ_SLOTS || row[1] < 1 || row[1] > SEQ_ARR_REPS_MAX)) r->ok = false;
        }
        get(r, &st->tape_muted, 1);
    }
    if (version >= 12) {
        const int n = version >= 13 ? SEQ_STEPS_MAX : SEQ_STEPS;
        for (int i = 0; i < SEQ_SLOTS; i++) {
            get(r, st->slots[i].fx, (size_t)n);
            get(r, st->slots[i].fx_x, (size_t)n);
            get(r, st->slots[i].fx_y, (size_t)n);
            for (int s = 0; s < n; s++)  // (FX kinds)
                if (st->slots[i].fx[s] > 4) r->ok = false;  // FX_COUNT kinds
        }
    }
    st->arp = (SeqArp){false, ARP_UP, ARP_16TH, 1};
    if (version >= 14) {
        uint8_t extra[6];
        get(r, extra, sizeof(extra));
        st->key_root = extra[0];
        st->key_scale = extra[1];
        st->arp = (SeqArp){extra[2] != 0, extra[3], extra[4], extra[5]};
        if (extra[0] > 11 || extra[1] >= MUSIC_SCALES || extra[3] >= ARP_MODES || extra[4] >= ARP_RATES || extra[5] < 1 ||
            extra[5] > 2)
            r->ok = false;
    }
    st->has_edit = version >= 16;
    if (version >= 16) {
        for (int k = 0; k < PARTS; k++) {
            PartEdit *pe = &st->parts[k].pe;
            get_edit(r, &pe->cur);
            get_edit(r, &pe->snap[0]);
            get_edit(r, &pe->snap[1]);
            get(r, pe->snap_macro, sizeof(pe->snap_macro));
            get(r, &pe->snaps, 1);
            get(r, &pe->morph, sizeof(float));
            get(r, st->parts[k].wave.pt, DRAW_POINTS);
            pe->snaps &= 3u;
            if (!(pe->morph >= 0.0f && pe->morph <= 1.0f)) pe->morph = 0.0f;
            for (int s = 0; s < 2; s++)
                for (int m = 0; m < 2; m++)
                    if (!(pe->snap_macro[s][m] >= 0.0f && pe->snap_macro[s][m] <= 1.0f)) pe->snap_macro[s][m] = 0.5f;
        }
    }
    // CHOP's cuts (17); older songs chopped into equal slices.
    drum_kit_stock(&st->kit, 0);
    if (version >= 17) {
        get(r, shared.cut, sizeof(shared.cut));
        get(r, &st->kit.kit, 1);
        get(r, &st->kit.edited, 1);
        for (int k = 0; k < DRUM_LANES; k++) {
            uint8_t b[4];
            get(r, b, 4);
            st->kit.lane[k] = (DrumLane){(uint16_t)(b[0] | b[1] << 8), (int8_t)b[2], b[3]};
        }
        drum_kit_clamp(&st->kit);
    } else {
        sampler_edit_even(&shared);
    }
    sampler_edit_clamp(&shared);
    share_take(st, &shared);
    if (version >= 18)  // PUNCH-ins (older songs have none: get_pattern cleared them)
        for (int i = 0; i < SEQ_SLOTS; i++)
            for (int s = 0; s < SEQ_STEPS_MAX; s++) {
                uint8_t b[2];
                get(r, b, 2);
                st->slots[i].punch[s] = (uint16_t)(b[0] | b[1] << 8);
            }
    if (version >= 18 && r->ok && r->pos < r->n) {  // the tape's tempo and loops (not in the first version-18 songs)
        uint8_t b[2];
        get(r, b, 2);
        get(r, st->tape_loop, TAPE_TRACKS);
        st->tape_bpm = b[0] | b[1] << 8;
        if (st->tape_bpm && (st->tape_bpm < SEQ_BPM_MIN || st->tape_bpm > SEQ_BPM_MAX)) st->tape_bpm = 0;
        for (int t = 0; t < TAPE_TRACKS; t++)
            if (st->tape_loop[t] > TAPE_LOOP_MAX) st->tape_loop[t] = 0;
    }
    st->quantize = SEQ_Q_16TH;
    if (version >= 18 && r->ok && r->pos < r->n) {
        uint8_t q;
        get(r, &q, 1);
        if (q < SEQ_Q_COUNT) st->quantize = q;
        for (int i = 0; i < SEQ_SLOTS; i++) get_some(r, st->slots[i].late);
        if (r->ok && r->pos < r->n)
            for (int i = 0; i < SEQ_SLOTS; i++) get_some(r, st->slots[i].again);
        if (r->ok && r->pos < r->n) {
            get(r, st->tape_tail, TAPE_TRACKS);
            for (int t = 0; t < TAPE_TRACKS; t++) {
                uint8_t on[3];
                get(r, on, 3);
                st->tape_on[t] = (TapeLabel){tape_bits_in(on[0]), on[1] < SEQ_SLOTS ? on[1] : TAPE_ANY_SLOT, tape_bits_in(on[2])};
                if (st->tape_tail[t] > TAPE_LOOP_MAX) st->tape_tail[t] = 0;
            }
        }
        if (r->ok && r->pos < r->n) {
            st->takes_shared = false;
            for (int k = 0; k < PARTS; k++) {
                SampleEdit *e = &st->parts[k].take;
                get(r, &e->start, sizeof(float));
                get(r, &e->end, sizeof(float));
                get(r, &e->slices, 1);
                get(r, e->cut, sizeof(e->cut));
                sampler_edit_clamp(e);
            }
        }
        if (r->ok && r->pos < r->n) {  // the SHOTS
            MixStrip *m = &st->mix[MIX_SHOTS];
            get(r, &m->level, sizeof(float));
            get(r, m->knob, sizeof(float) * MIX_KNOBS);
            if (!(m->level >= 0.0f && m->level <= 1.0f)) r->ok = false;
            for (int i = 0; i < MIX_KNOBS; i++)
                if (!(m->knob[i] >= 0.0f && m->knob[i] <= 1.0f)) r->ok = false;
            uint32_t silent;
            get(r, &silent, 4);
            for (int i = 0; i < SEQ_ARR_ROWS; i++) st->arr.rows[i].mutes |= (uint16_t)(((silent >> i) & 1u) << MIX_SHOTS);
            for (int k = 0; k < SHOT_PADS; k++) {
                ShotPad *p = &st->shot[k];
                get(r, p->name, sizeof(p->name));
                get(r, &p->start, sizeof(float));
                get(r, &p->end, sizeof(float));
                get(r, &p->level, sizeof(float));
                get(r, &p->tune, 1);
                get(r, &p->over, 1);
                shot_pad_clamp(p);
            }
            for (int i = 0; i < SEQ_SLOTS; i++) {
                uint32_t on[SEQ_STEPS_MAX] = {0};
                get_some(r, on);
                for (int s = 0; s < SEQ_STEPS_MAX; s++) st->slots[i].shots[s] = (uint8_t)on[s];
                get_some(r, st->slots[i].shot_late);
            }
        }
        if (r->ok && r->pos < r->n) {  // MY SYNTHS
            for (int k = 0; k < PARTS; k++) {
                uint16_t n;
                uint8_t b[CREW_PACK_MAX];
                get(r, &n, 2);
                if (n > sizeof(b)) r->ok = false;
                if (!r->ok || n == 0) continue;
                get(r, b, n);
                if (!r->ok || crew_unpack(&st->crew[k], b, n) != n) r->ok = false;
            }
        }
        if (r->ok && r->pos < r->n)
            for (int i = 0; i < SEQ_SLOTS; i++) get(r, st->slots[i].ghost, SEQ_STEPS_MAX);
    }
    for (int k = 0; k < PARTS; k++)  // (its old number, 20, is the SAMPLER by now)
        if (st->parts[k].sound == SOUND_CREW_FILE) st->parts[k].sound = SOUND_CREW;
}

// --- writing files safely -----------------------------------------------

static void sibling(char *out, size_t len, const char *path, const char *ext) { snprintf(out, len, "%s%s", path, ext); }

bool storage_write_file(const char *path, const void *data, size_t n) {
    char tmp[STORAGE_PATH_MAX], bak[STORAGE_PATH_MAX];
    sibling(tmp, sizeof(tmp), path, ".new");
    sibling(bak, sizeof(bak), path, ".bak");
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    const bool wrote = fwrite(data, 1, n, f) == n;
    if (fclose(f) != 0 || !wrote) {
        remove(tmp);
        return false;
    }
    // The SD card's rename won't replace a file: the old one steps aside.
    remove(bak);
    const bool had = rename(path, bak) == 0;  // (fails when there's no old one: fine)
    if (rename(tmp, path) != 0) {
        if (had) rename(bak, path);  // put the old one back; the new one stays in .new
        return false;
    }
    return true;
}

bool storage_exists(const char *path) {
    static const char *const ext[3] = {"", ".new", ".bak"};
    for (int i = 0; i < 3; i++) {
        char p[STORAGE_PATH_MAX];
        sibling(p, sizeof(p), path, ext[i]);
        FILE *f = fopen(p, "rb");
        if (f) {
            fclose(f);
            return true;
        }
    }
    return false;
}

void storage_remove(const char *path) {
    char p[STORAGE_PATH_MAX];
    remove(path);
    sibling(p, sizeof(p), path, ".new");
    remove(p);
    sibling(p, sizeof(p), path, ".bak");
    remove(p);
}

bool storage_read_newest(const char *path, bool (*load)(const char *path, void *out), void *out) {
    if (load(path, out)) return true;
    char p[STORAGE_PATH_MAX];
    sibling(p, sizeof(p), path, ".new");  // the save that was being put in place
    if (load(p, out)) return true;
    sibling(p, sizeof(p), path, ".bak");  // the one before it
    return load(p, out);
}

// -------------------------------------------------------------------------

static size_t serialize(const SaveState *st, unsigned char *file, Writer *w) {
    w->n = 0;
    w->ok = true;
    encode(w, st);
    if (!w->ok) return 0;
    const uint16_t head[2] = {VERSION, (uint16_t)w->n};
    const uint32_t sum = checksum(w->buf, w->n);
    memcpy(file, "VIBE", 4);
    memcpy(file + 4, head, sizeof(head));
    memcpy(file + 8, w->buf, w->n);
    memcpy(file + 8 + w->n, &sum, sizeof(sum));
    return 8 + w->n + sizeof(sum);
}

bool storage_save(const char *path, const SaveState *st) {
    static Writer w;
    static uint8_t file[4 + 4 + MAX_PAYLOAD + 4];
    size_t n = serialize(st, file, &w);
    return n && storage_write_file(path, file, n);
}

static bool normalized(float v) { return v >= 0 && v <= 1; }

static bool shared_valid(const SaveState *s, const Reader *r) {
    if (r->pos != r->n || s->bpm < SEQ_BPM_MIN || s->bpm > SEQ_BPM_MAX ||
        !(s->swing >= 0 && s->swing <= SEQ_SWING_MAX) ||
        s->octave < MUSIC_OCTAVE_MIN || s->octave > MUSIC_OCTAVE_MAX ||
        s->key_root >= 12 || s->key_scale >= MUSIC_SCALES) return false;
    for (int k = 0; k < PARTS; k++) {
        if (s->parts[k].sound < -1 || s->parts[k].sound > SOUND_CREW ||
            s->parts[k].patch < -1 || s->parts[k].patch > 65535) return false;
        for (int j = 0; j < SOUND_MACROS; j++)
            if (!normalized(s->parts[k].macro[j])) return false;
    }
    for (int k = 0; k < PARAM_COUNT; k++) if (!normalized(s->params[k])) return false;
    for (int k = 0; k < FX_COUNT; k++)
        if (!normalized(s->fx_x[k]) || !normalized(s->fx_y[k])) return false;
    // Reject data that the local recovery reader would repair or ignore.
    Writer w = {.ok = true};
    encode(&w, s);
    return w.ok && w.n == r->n && !memcmp(w.buf, r->buf, w.n);
}

static bool read_state(const char *path, SaveState *st, uint8_t *buf, bool shared) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char magic[4];
    uint16_t head[2];
    uint32_t sum = 0;
    bool ok = fread(magic, 1, 4, f) == 4 && memcmp(magic, "VIBE", 4) == 0 && fread(head, sizeof(head), 1, f) == 1 &&
              (head[0] >= 1 && head[0] <= VERSION) && head[1] <= MAX_PAYLOAD && fread(buf, 1, head[1], f) == head[1] &&
              fread(&sum, sizeof(sum), 1, f) == 1 && sum == checksum(buf, head[1]);
    if (shared && ok) ok = head[0] == VERSION && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok) return false;
    Reader r = {buf, head[1], 0, true};
    memset(st, 0, sizeof(*st));
    decode(&r, st, head[0]);
    return r.ok && (!shared || shared_valid(st, &r));
}

static bool load_one(const char *path, void *out) {
    static uint8_t buf[MAX_PAYLOAD];
    static SaveState tmp;
    if (!read_state(path, &tmp, buf, false)) return false;
    *(SaveState *)out = tmp;
    return true;
}

// The sharing worker can run concurrently with a local autosave or song list.
bool storage_load_shared(const char *path, SaveState *st) {
    uint8_t buf[MAX_PAYLOAD];
    return read_state(path, st, buf, true);
}

// Older saves can have uninitialised padding after the title's terminator.
// Re-encode before sending. Never publish the original padding or a backup.
bool storage_export_shared(const char *path, const char *name, unsigned char *data, size_t n) {
    if (n > MAX_PAYLOAD + 12) return false;
    SaveState s;
    Writer w;
    if (!read_state(path, &s, w.buf, false)) return false;
    // Use the exact folder name shown in the publishing confirmation, including
    // any suffix that was assigned on import. Leave the local file untouched.
    if (strlen(name) >= sizeof(s.name)) return false;
    memset(s.name, 0, sizeof(s.name));
    strcpy(s.name, name);
    return serialize(&s, data, &w) == n;
}

bool storage_load(const char *path, SaveState *st) { return storage_read_newest(path, load_one, st); }
