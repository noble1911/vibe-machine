// logic_probe -- host checks for the pure-logic modules: save files and
// the dice groove generator.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <stdlib.h>

#include "dice.h"
#include "grooves.h"
#include "sampler.h"
#include "wav.h"
#include "drawwave.h"
#include "presets.h"
#include "drums.h"
#include "storage.h"
#include "synthedit.h"

static int fails;
static void check(int ok, const char *what) {
    printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    fails += !ok;
}

static void stretch_test(void) {
    static int16_t in[SAMPLER_MAX_FRAMES], out[SAMPLER_MAX_FRAMES];
    int hz = SAMPLER_RATE;
    for (int i = 0; i < hz; i++) in[i] = 14000 * sin(6.283185307 * 440 * i / hz);
    check(sampler_stretch(in, hz, out, hz) == hz && !memcmp(in, out, hz*2), "unity stretch is bit exact");
    for (int k = 1; k <= 16; k *= 2) {
        int n = k * hz / 2, cycles = 0;
        int made = sampler_stretch(in, hz, out, n);
        for (int i = 1; i < n; i++) cycles += out[i-1] < 0 && out[i] >= 0;
        check(made == n && abs(cycles - k * 220) <= 2, "stretch hits length and keeps 440 Hz pitch");
    }
    check(!sampler_stretch(in, hz, out, SAMPLER_MAX_FRAMES+1) &&
          !sampler_stretch(in, 1, out, hz), "stretch rejects overflow and tiny clips");
    memset(in, 0, sizeof(in));
    sampler_stretch(in, SAMPLER_MAX_FRAMES, out, 1277);
    check(!memcmp(in, out, 1277*2), "silent input stays silent at an odd length");
}

int main(void) {
    stretch_test();
    // --- storage round trip -------------------------------------------------
    SaveState a;
    memset(&a, 0, sizeof(a));
    a.theme = 6;
    for (int k = 0; k < PARTS; k++) {  // three parts, three sounds
        a.parts[k].sound = 2 + k;
        a.parts[k].patch = 70 + k;
        a.parts[k].macro[0] = 0.25f + 0.1f * k;
        a.parts[k].macro[1] = 0.75f - 0.1f * k;
        float d[ED_PARAMS];  // an EDIT layer, two snapshots part-way through a MORPH, a drawn wave
        for (int i = 0; i < ED_PARAMS; i++) d[i] = 0.05f * i + 0.1f * k;
        PartEdit *pe = &a.parts[k].pe;
        edit_reset(&pe->cur, d);
        edit_set(&pe->cur, ED_CUTOFF, 0.3f);
        pe->cur.mono = 1;
        pe->cur.unison = (uint8_t)(1 + k);
        pe->cur.lfo_target = LFO_PAN;
        pe->snap[0] = pe->snap[1] = pe->cur;
        edit_set(&pe->snap[1], ED_RESO, 0.9f);
        pe->snap_macro[1][0] = 0.6f;
        pe->snaps = 3;
        pe->morph = 0.4f;
        draw_preset(&a.parts[k].wave, k);
    }
    a.has_edit = true;
    drum_kit_stock(&a.kit, 2);         // a Linn 9000 kit...
    drum_lane_step(&a.kit, 1, 1);      // ...with another snare,
    drum_lane_set_tune(&a.kit, 2, -5);  // a lower hat,
    drum_lane_set_level(&a.kit, 6, 150);
    drum_lane_use_own(&a.kit, 4);       // and its own clap
    a.part = 2;
    a.muted = 0x2 | (1u << PARTS) | (1u << MIX_SHOTS);  // part 2, the drums and the shots
    for (int k = 0; k < MIX_STRIPS; k++) {  // a mixer with everything moved
        a.mix[k].level = 0.2f + 0.15f * k;
        for (int i = 0; i < MIX_KNOBS; i++) a.mix[k].knob[i] = 0.1f * (k + 1) + 0.05f * i;
    }
    a.solo = 0x4;
    const int8_t srcs[TAPE_TRACKS] = {-1, MIX_DRUMS, 0, 2};
    memcpy(a.tape_source, srcs, sizeof(srcs));
    for (int k = 0; k < PARTS; k++) {  // each part's take, trimmed and chopped its own way
        SampleEdit *e = &a.parts[k].take;
        e->start = 0.125f + 0.05f * k, e->end = 0.875f, e->slices = (uint8_t)(k == 1 ? 0 : 8 - 4 * (k == 2));
        sampler_edit_even(e);
    }
    a.parts[0].take.cut[2] = 0.33f;  // one cut moved by hand
    a.arr.count = 3;
    a.arr.loop = true;
    a.arr.rows[0] = (SeqArrRow){0, 4, 0};
    a.arr.rows[1] = (SeqArrRow){1, 2, 1u << PARTS};
    a.arr.rows[2] = (SeqArrRow){7, 8, 0x155};  // (tape tracks and the shots too)
    a.tape_muted = 0x9;
    a.tape_bpm = 133;  // taped slower than it plays now
    const uint8_t loops[TAPE_TRACKS] = {0, 4, 16, 1};
    memcpy(a.tape_loop, loops, sizeof(loops));
    for (int t = 0; t < TAPE_TRACKS; t++) a.tape_tail[t] = loops[t], a.tape_on[t] = (TapeLabel){(uint8_t)(1 + t + (t == 1 ? TAPE_HAS_MIX : t == 2 ? TAPE_HAS_TAKE : t == 3 ? 1 << MIX_SHOTS : 0)), t == 2 ? TAPE_ANY_SLOT : (uint8_t)t, (uint8_t)(t & 1)};
    a.quantize = SEQ_Q_8T;
    a.key_root = 9;   // A
    a.key_scale = 6;  // minor pentatonic
    a.arp = (SeqArp){true, ARP_UPDOWN, ARP_32ND, 2};
    a.slots[2].fx[5] = 3;  // a stutter on step 6 of slot C
    a.slots[2].fx_x[5] = 200;
    a.slots[2].fx_y[5] = 40;
    a.slots[2].punch[5] = 0x8001;  // and PUNCH-ins: LOOP 1/4 + DUB on that step,
    a.slots[6].punch[63] = 0x1040;  // REVERSE + GATE on slot G's very last step
    for (int i = 0; i < PARAM_COUNT; i++) a.params[i] = 0.1f * (i + 1);
    a.octave = -2;
    a.bpm = 137;
    for (int i = 0; i < SEQ_SLOTS; i++) dice_groove(&a.slots[i], 12345u + i, 0);
    int lates = 0;  // hits that aren't quite on their step
    for (int s = 0; s < SEQ_STEPS_MAX; s += 5, lates++) a.slots[s % SEQ_SLOTS].late[s] = a.slots[(s + 1) % SEQ_SLOTS].again[s] = 0x10203040u + (uint32_t)s;
    a.slots[3].len = 32;  // a two-bar pattern
    a.slots[3].drums[20] = 0x5;
    a.slots[3].accents |= 1ull << 40;
    for (int i = 0; i < a.slots[0].count; i++) a.slots[0].notes[i].part = (uint8_t)(i % PARTS);
    for (int k = 0; k < SHOT_PADS; k++) {  // a SHOTS pad each way
        shot_pad_default(&a.shot[k]);
        snprintf(a.shot[k].name, sizeof(a.shot[k].name), "VERSE %d", k);
        a.shot[k].start = 0.01f * k, a.shot[k].end = 1.0f - 0.02f * k, a.shot[k].level = 0.1f * k, a.shot[k].tune = (int8_t)(k - 4), a.shot[k].over = k & 1;
    }
    a.slots[1].shots[0] = 0x81, a.slots[1].shots[63] = 0xFF, a.slots[1].shot_late[63] = 0xFEDCBA98u;
    a.slot = 5;
    a.song = true;
    a.swing = 0.3f;
    strcpy(a.name, "NEON GECKO 7");
    a.unsaved = true;  // round-trips: unsaved edits survive a restart
    a.tape_changed = 0x5;  // tracks 1 and 3 changed since the song was loaded
    a.mic_changed = true;
    for (int k = 0; k < FX_COUNT; k++) a.fx_x[k] = a.fx_y[k] = 0.05f * k;

    const char *path = "build/state_test.vms";
    storage_remove(path);  // (and the copies an earlier run left)
    check(storage_save(path, &a), "save writes a file");
    SaveState b;
    memset(&b, 0, sizeof(b));
    check(storage_load(path, &b) && memcmp(&a, &b, sizeof(a)) == 0, "load restores every field exactly");

    const size_t shots_bytes = 4 * (1 + MIX_KNOBS) + 4 + SHOT_PADS * (SHOT_NAME_MAX + 1 + 14) + 2 * 8 * SEQ_SLOTS + 3 * 4;
    SaveState before = a;  // what one from before the SHOTS says
    mixer_shots_default(&before.mix[MIX_SHOTS]);
    for (int k = 0; k < SHOT_PADS; k++) shot_pad_default(&before.shot[k]);
    memset(before.slots[1].shots, 0, sizeof(before.slots[1].shots));
    memset(before.slots[1].shot_late, 0, sizeof(before.slots[1].shot_late));
    for (int i = 0; i < SEQ_ARR_ROWS; i++) before.arr.rows[i].mutes &= (uint16_t)~(1u << MIX_SHOTS);
    {   // A version-17 song (before PUNCH: no punch-ins at the end) still loads.
        FILE *v18 = fopen(path, "rb");
        static uint8_t file[24576];
        const size_t got = fread(file, 1, sizeof(file), v18);
        fclose(v18);
        uint16_t head[2];
        memcpy(head, file + 4, 4);
        const size_t tape_bytes = 2 + TAPE_TRACKS + 1 + 2 * (SEQ_SLOTS * 8 + (size_t)lates * 4) + TAPE_TRACKS * 4 + PARTS * (9 + 4 * (SAMPLER_MAX_SLICES - 1)) + shots_bytes, punch_bytes = SEQ_SLOTS * SEQ_STEPS_MAX * 2;
        {   // One from before the SHOTS.
            const size_t pay = head[1] - shots_bytes;
            uint16_t hd[2] = {18, (uint16_t)pay};
            uint32_t h = 2166136261u;
            for (size_t i = 0; i < pay; i++) h = (h ^ file[8 + i]) * 16777619u;
            FILE *o = fopen("build/v18b.vms", "wb");
            fwrite("VIBE", 1, 4, o);
            fwrite(hd, 2, 2, o);
            fwrite(file + 8, 1, pay, o);
            fwrite(&h, 4, 1, o);
            fclose(o);
            SaveState old;
            memset(&old, 0, sizeof(old));
            check(storage_load("build/v18b.vms", &old) && memcmp(&old, &before, sizeof(old)) == 0, "a song from before the SHOTS loads");
        }
        {   // A version-18 song from before the tape had a tempo: just shorter.
            const size_t pay18 = head[1] - tape_bytes;
            uint16_t h18[2] = {18, (uint16_t)pay18};
            uint32_t h = 2166136261u;
            for (size_t i = 0; i < pay18; i++) h = (h ^ file[8 + i]) * 16777619u;
            FILE *o = fopen("build/v18.vms", "wb");
            fwrite("VIBE", 1, 4, o);
            fwrite(h18, 2, 2, o);
            fwrite(file + 8, 1, pay18, o);
            fwrite(&h, 4, 1, o);
            fclose(o);
            SaveState old, want = before;
            for (int k = 1; k < PARTS; k++) want.parts[k].take = a.parts[0].take;  // (one for them all, then)
            want.takes_shared = true;
            want.tape_bpm = 0;
            want.quantize = SEQ_Q_16TH;
            for (int i = 0; i < SEQ_SLOTS; i++) memset(want.slots[i].late, 0, sizeof(want.slots[i].late)), memset(want.slots[i].again, 0, sizeof(want.slots[i].again));
            memset(want.tape_loop, 0, sizeof(want.tape_loop));
            memset(want.tape_tail, 0, sizeof(want.tape_tail));
            for (int t = 0; t < TAPE_TRACKS; t++) want.tape_on[t] = (TapeLabel){0, TAPE_ANY_SLOT, 0};
            memset(&old, 0, sizeof(old));
            check(storage_load("build/v18.vms", &old) && memcmp(&old, &want, sizeof(old)) == 0,
                  "a song from before the tape had a tempo loads");
        }
        const size_t pay = head[1] - punch_bytes - tape_bytes;
        head[0] = 17;
        head[1] = (uint16_t)pay;
        memcpy(file + 4, head, 4);
        uint32_t h = 2166136261u;
        for (size_t i = 0; i < pay; i++) h = (h ^ file[8 + i]) * 16777619u;
        memcpy(file + 8 + pay, &h, 4);
        FILE *v17 = fopen("build/v17.vms", "wb");
        fwrite(file, 1, 8 + pay + 4, v17);
        fclose(v17);
        SaveState old, want = before;
        for (int k = 1; k < PARTS; k++) want.parts[k].take = a.parts[0].take;  // (one for them all, then)
        want.takes_shared = true;
        want.tape_bpm = 0;
        want.quantize = SEQ_Q_16TH;
        for (int i = 0; i < SEQ_SLOTS; i++) memset(want.slots[i].late, 0, sizeof(want.slots[i].late)), memset(want.slots[i].again, 0, sizeof(want.slots[i].again));
        memset(want.tape_loop, 0, sizeof(want.tape_loop));
        memset(want.tape_tail, 0, sizeof(want.tape_tail));
        for (int t = 0; t < TAPE_TRACKS; t++) want.tape_on[t] = (TapeLabel){0, TAPE_ANY_SLOT, 0};
        for (int i = 0; i < SEQ_SLOTS; i++) memset(want.slots[i].punch, 0, sizeof(want.slots[i].punch));
        memset(&old, 0, sizeof(old));
        check(got == 8 + (size_t)head[1] + punch_bytes + tape_bytes + 4 && storage_load("build/v17.vms", &old) &&
                  memcmp(&old, &want, sizeof(old)) == 0,
              "a version-17 song loads, with no PUNCH-ins");
    }

    FILE *f = fopen(path, "r+b");
    fseek(f, 20, SEEK_SET);
    fputc(0x5A, f);
    fclose(f);
    SaveState c = b;
    check(!storage_load(path, &c) && memcmp(&c, &b, sizeof(b)) == 0, "a damaged file is rejected and changes nothing");
    check(!storage_load("build/does_not_exist.vms", &c), "a missing file is reported");

    {   // Saves are never half-written: the old file waits as .bak until the
        // new one is complete, and loading falls back to whatever is whole.
        const char *sp = "build/safe_test.vms";
        storage_remove(sp);
        SaveState one = a, two = a, got;
        one.bpm = 101;
        two.bpm = 202;
        bool ok = storage_save(sp, &one) && storage_save(sp, &two) && storage_load(sp, &got) && got.bpm == 202;
        check(ok && storage_load("build/safe_test.vms.bak", &got) && got.bpm == 101, "a save keeps the one before as .bak");
        // Power lost while the new file was being written: the old one loads.
        FILE *nf = fopen("build/safe_test.vms.new", "wb");
        fwrite("VIBE\x11\x00", 1, 6, nf);
        fclose(nf);
        check(storage_load(sp, &got) && got.bpm == 202, "a cut-off save leaves the last good one loading");
        // ...or just before it took the old one's place: the new one loads.
        storage_save(sp, &two);
        rename(sp, "build/safe_test.vms.new");
        check(storage_load(sp, &got) && got.bpm == 202 && storage_exists(sp), "a save cut off mid-swap still loads, newest first");
        // The file itself damaged: the one before it loads.
        storage_save(sp, &one);
        storage_save(sp, &two);
        FILE *df = fopen(sp, "r+b");
        fseek(df, 30, SEEK_SET);
        fputc(0xA5, df);
        fclose(df);
        check(storage_load(sp, &got) && got.bpm == 101, "a damaged save falls back to the one before");
        storage_remove(sp);
        check(!storage_exists(sp), "removing a save removes its copies too");
    }

    {   // The biggest song there can be still fits the file.
        SaveState big = a;
        for (int i = 0; i < SEQ_SLOTS; i++) {
            big.slots[i].len = SEQ_STEPS_MAX;
            big.slots[i].accents = ~0ull;
            big.slots[i].count = SEQ_NOTES;
            for (int n = 0; n < SEQ_NOTES; n++) big.slots[i].notes[n] = (SeqRollNote){(uint8_t)(n % 64), 60, 1, 200, 0, 0};
            for (int st = 0; st < SEQ_STEPS_MAX; st++) {
                big.slots[i].drums[st] = 0xFF;
                big.slots[i].ghost[st] = 0x55;
                big.slots[i].fx[st] = 1 + st % 4;
                big.slots[i].fx_x[st] = big.slots[i].fx_y[st] = (uint8_t)(st * 16);
                big.slots[i].punch[st] = 0xFFFF;
                big.slots[i].late[st] = 0x77777777u;
                big.slots[i].again[st] = 0xBBBBBBBBu;
                big.slots[i].shots[st] = 0xFF;
                big.slots[i].shot_late[st] = 0x99999999u;
            }
        }
        big.arr.count = SEQ_ARR_ROWS;
        for (int i = 0; i < SEQ_ARR_ROWS; i++) big.arr.rows[i] = (SeqArrRow){(uint8_t)(i % 8), 8, 0x1F};
        crew_surprise(&big.crew[0], 7);
        for (int k = 1; k < PARTS; k++) {  // as many creatures and wires as fit
            Crew *c = &big.crew[k];
            crew_blank(c);
            strcpy(c->name, "SIXTEEN LETTERS!");
            for (int i = 0; i < CREW_MAX; i++) crew_add(c, i % 2 ? CR_PUFF : CR_WOBBLE, 0.5f, 0.5f);
            for (int f = 1; f < CREW_MAX; f++)
                for (int t = 0; t < CREW_MAX; t++) crew_connect(c, f, 0, t, 0.3f);
            crew_clamp(c);
        }
        check(big.crew[1].wires == CREW_WIRES && crew_count(&big.crew[1]) == CREW_MAX, "(and as many creatures)");
        big.parts[2].sound = SOUND_CREW;
        SaveState back;
        check(storage_save("build/big.vms", &big) && storage_load("build/big.vms", &back) &&
                  memcmp(&big, &back, sizeof(big)) == 0,
              "the biggest possible song saves and loads (fits the file)");
    }

    // --- grooves: in key and playable in every key and scale -------------------
    {
        bool ok = true, home = true;
        for (int scale = 0; scale < MUSIC_SCALES; scale++)
            for (int root = 0; root < 12; root++) {
                music_set_key(root, scale);
                for (int genre = 0; genre < GROOVE_GENRES; genre++)
                    for (int i = 0; i < GROOVES; i++) {
                        SeqPattern p;
                        const int kind = groove_kind(i);
                        groove_make(genre, i, &p);
                        bool good = p.len == 16 || p.len == 32 || p.len == 64;
                        int hits = p.count;
                        for (int s = 0; s < SEQ_STEPS_MAX; s++) {
                            if (p.drums[s]) hits++;
                            if (p.drums[s] && s >= p.len) good = false;
                        }
                        good = good && hits >= 3 && p.count <= 64;
                        for (int n = 0; n < p.count; n++) {
                            const SeqRollNote *q = &p.notes[n];
                            good = good && music_in_scale(q->pitch) && q->pitch >= ROLL_LOW && q->pitch <= ROLL_HIGH + 4 && q->step + q->len <= p.len;
                        }
                        if (!good && ok) printf("bad groove: %s / %s (scale %d root %d, %d steps)\n", groove_genre_name(genre), groove_name(genre, i), scale, root, p.len);
                        ok = ok && good;
                        if (kind == GROOVE_DRUMS) continue;
                        int first = SEQ_STEPS_MAX;
                        for (int n = 0; n < p.count; n++)
                            if (p.notes[n].step < first) first = p.notes[n].step;
                        bool on_root = false;
                        for (int n = 0; n < p.count; n++) on_root = on_root || (p.notes[n].step == first && p.notes[n].pitch % 12 == root);
                        if (!on_root && home) printf("starts off the root: %s (scale %d root %d)\n", groove_name(genre, i), scale, root);
                        home = home && on_root;
                    }
            }
        music_set_key(0, 0);
        bool hats = true, connected = true;
        int slides = 0, rolls = 0, ghosts = 0;
        for (int g = 0; g < GROOVE_GENRES; g++)
            for (int i = 0; i < GROOVES; i++) {
                SeqPattern pat;
                groove_make(g, i, &pat);
                for (int s = 0; s < pat.len; s++) {
                    hats &= (pat.drums[s] & 12) != 12;
                    ghosts += pat.ghost[s] != 0;
                    if (s + 1 < pat.len && seq_drum_again(&pat, s, 2) == 11 &&
                        seq_drum_late(&pat, s + 1, 2) == 5) rolls++;
                }
                for (int j = 0; j < pat.count; j++) {
                    const SeqRollNote *n = &pat.notes[j];
                    if (!(n->flags & SEQ_NOTE_SLIDE)) continue;
                    const SeqRollNote *next = &pat.notes[(j + 1) % pat.count];
                    connected &= next->step == (n->step + n->len) % pat.len && next->pitch != n->pitch;
                    slides++;
                }
            }
// Test every in-genre stack, including mixed lengths. Calculate
        // costs after repetition, and verify drums and notes never cross.
        bool fits = true, isolated = true;
        int stacks = 0, peak = 0;
        for (int g = 0; g < GROOVE_GENRES; g++) {
            int steps[GROOVES], cost[GROOVES];
            for (int i = 0; i < GROOVES; i++) {
                SeqPattern p;
                groove_make(g, i, &p);
                steps[i] = seq_len(&p);
                cost[i] = p.count;
                const bool drums = groove_kind(i) == GROOVE_DRUMS;
                isolated &= drums == (p.count == 0) && drums == (groove_sound(g, i) == NULL);
                for (int k = 0; k < steps[i]; k++) isolated &= drums || !p.drums[k];
            }
            const int n = GROOVES_PER_KIND;
            for (int a = 0; a < n; a++)
                for (int b = n; b < 2*n; b++)
                    for (int c = 2*n; c < 3*n; c++)
                        for (int d = 3*n; d < 4*n; d++) {
                            int len = steps[a];
                            if (steps[b] > len) len = steps[b];
                            if (steps[c] > len) len = steps[c];
                            if (steps[d] > len) len = steps[d];
                            const int total = cost[b]*(len/steps[b]) + cost[c]*(len/steps[c]) + cost[d]*(len/steps[d]);
                            if (total > peak) peak = total;
                            fits &= total <= SEQ_NOTES;
                            stacks++;
                        }
        }
        printf("Riffs: %d stacks, peak %d notes\n", stacks, peak);
        check(isolated, "only drum presets contain hits and only part presets supply notes");
        check(fits, "every drum, bass, keys and synth combination fits in its genre");
        check(hats && rolls >= 3 && ghosts > 0, "exclusive hats, triplet rolls and ghost hits");
        check(connected && slides > 20, "slides connect to a different pitch without a rest");
        check(ok, "every groove in every key");
        check(home, "every groove starts on the key's root");
    }

    // --- dice -----------------------------------------------------------------
    int one = 1, backbeat = 0, in_key = 1, busy = 0;
    static const int major[12] = {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1};
    for (uint32_t seed = 1; seed <= 200; seed++) {
        SeqPattern p;
        dice_groove(&p, seed * 7919u, 0);
        one &= (p.drums[0] & 1) != 0;
        backbeat += ((p.drums[4] >> 1) & 1) + ((p.drums[12] >> 1) & 1);
        int hits = 0;
        for (int s = 0; s < SEQ_STEPS; s++) {
            for (int l = 0; l < SEQ_LANES; l++) hits += (p.drums[s] >> l) & 1;
            (void)s;
        }
        busy += hits >= 6 && hits <= 60;
        for (int i = 0; i < p.count; i++) in_key &= major[p.notes[i].pitch % 12];
    }
    check(one, "every groove lands the kick on the one");
    check(backbeat > 300, "snares sit on beats 2 and 4 most of the time");
    check(in_key, "every synth note is in C major");
    check(busy == 200, "grooves are neither empty nor wall-to-wall");

    // --- sampler ---------------------------------------------------------------
    static int16_t take[SAMPLER_MAX_FRAMES];
    memset(take, 0, sizeof(take));
    int lead = SAMPLER_RATE / 2;  // half a second of silence, then the boing at a low level
    int n = sampler_boing(take + lead, SAMPLER_MAX_FRAMES - lead);
    for (int i = lead; i < lead + n; i++) take[i] /= 8;
    int len = sampler_tidy(take, lead + n);
    int peak = 0, first = -1;
    for (int i = 0; i < len; i++) {
        peak = abs(take[i]) > peak ? abs(take[i]) : peak;
        if (first < 0 && abs(take[i]) > 2000) first = i;
    }
    printf("  tidy: %d -> %d frames, peak %d, first loud frame %d\n", lead + n, len, peak, first);
    check(len > 0 && len < lead + n, "a take loses its leading silence");
    check(peak > 28000 && peak < 30000, "a quiet take is normalised to ~0.9 of full scale");
    check(first >= 0 && first < SAMPLER_RATE / 50, "the sound starts within 20 ms of the key press");
    memset(take, 0, sizeof(take));
    check(sampler_tidy(take, SAMPLER_RATE) == 0, "a silent take is refused");

    // --- an older save (format 5, one note-or-chord per step) converts ---------
    {
        uint8_t pay[2048];
        size_t n = 0;
#define PUT(p, len) (memcpy(pay + n, (p), (len)), n += (len))
        int32_t ints[5] = {2, 3, 0, 1, 99};  // theme, sound, patch, octave, bpm
        float f8[2 + PARAM_COUNT + 2 * FX_COUNT] = {0};
        PUT(ints, sizeof(ints));
        PUT(f8, sizeof(f8));
        int32_t slot = 0;
        uint8_t song = 0;
        float swing = 0.25f;
        PUT(&slot, 4);
        PUT(&song, 1);
        PUT(&swing, 4);
        for (int sl = 0; sl < SEQ_SLOTS; sl++) {
            uint8_t drums[SEQ_STEPS] = {0};
            if (sl == 0) drums[0] = 1;
            PUT(drums, sizeof(drums));
            for (int st = 0; st < SEQ_STEPS; st++) {
                uint8_t cell[5] = {0, 0, 0, 0, 0};  // key, count, notes[3]
                if (sl == 0 && st == 4) cell[1] = 3, cell[2] = 60, cell[3] = 64, cell[4] = 67;  // a chord
                if (sl == 0 && st == 9) cell[1] = 1, cell[2] = 62;
                PUT(cell, 5);
            }
            uint16_t acc = sl == 0 ? 0x0101 : 0;
            PUT(&acc, 2);
        }
        char name[17] = "OLD SONG";
        PUT(name, 17);
        uint8_t tail[3] = {0, 0, 0};  // unsaved, tape_changed, mic_changed
        PUT(tail, 3);
#undef PUT
        uint32_t h = 2166136261u;
        for (size_t i = 0; i < n; i++) h = (h ^ pay[i]) * 16777619u;
        FILE *f = fopen("build/v5.vms", "wb");
        uint16_t head[2] = {5, (uint16_t)n};
        fwrite("VIBE", 1, 4, f);
        fwrite(head, sizeof(head), 1, f);
        fwrite(pay, 1, n, f);
        fwrite(&h, 4, 1, f);
        fclose(f);
        SaveState old;
        bool loaded = storage_load("build/v5.vms", &old);
        const SeqPattern *p = &old.slots[0];
        int chord_at_4 = 0, d_at_9 = 0;
        for (int i = 0; i < p->count; i++) {
            if (p->notes[i].step == 4 && p->notes[i].len == 1) chord_at_4++;
            if (p->notes[i].step == 9 && p->notes[i].pitch == 62) d_at_9++;
        }
        check(loaded && old.parts[0].sound == 3 && old.parts[1].sound == -1 && old.part == 0,
              "an older song keeps its sound on part 1; the other parts get defaults");
        check(loaded && old.mix[MIX_DRUMS].level == MIX_LEVEL_UNITY && old.mix[0].knob[MIX_PAN] == 0.5f && old.solo == 0 &&
                  old.tape_source[0] == TAPE_SRC_ALL && old.tape_source[3] == TAPE_SRC_ALL,
              "an older song gets a flat mixer and tapes that record everything");
        check(loaded && old.bpm == 99 && strcmp(old.name, "OLD SONG") == 0 && p->count == 4 && chord_at_4 == 3 &&
                  d_at_9 == 1 && p->accents == 0x0101 && p->drums[0] == 1,
              "a song saved before the piano roll loads with its notes");
    }

    // --- EDIT, DRAW, presets ---------------------------------------------------
    {
        float defaults[ED_PARAMS];
        for (int i = 0; i < ED_PARAMS; i++) defaults[i] = 0.5f;
        SynthEdit a, b, m;
        edit_reset(&a, defaults);
        check(a.set == 0 && a.unison == 1, "an untouched edit overrides nothing");
        b = a;
        edit_set(&b, ED_CUTOFF, 0.9f);
        edit_set(&b, ED_ATTACK, 1.7f);  // clamped
        b.mono = 1;
        edit_morph(&a, &b, 0.5f, &m);
        check(m.p[ED_CUTOFF] > 0.69f && m.p[ED_CUTOFF] < 0.71f && m.p[ED_ATTACK] == 0.75f && (m.set >> ED_CUTOFF & 1) && m.mono == 1,
              "MORPH half-way blends the values and takes B's switches");
        SynthEdit mu = a;
        edit_mutate(&mu, 0.1f, 1234u);
        int moved = 0, in_range = 1;
        for (int i = 0; i < ED_PARAMS; i++) {
            moved += mu.p[i] != a.p[i];
            in_range &= mu.p[i] >= 0.4f - 1e-6f && mu.p[i] <= 0.6f + 1e-6f;
        }
        check(moved >= 8 && in_range && mu.p[ED_GLIDE] == 0.5f, "MUTATE nudges the sound a little (not how it's played)");
        DrawWave w;
        static int16_t cyc[DRAW_CYCLE];
        draw_preset(&w, 1);
        draw_stroke(&w, 0.5f, 1.0f, 0.75f, -1.0f);
        draw_render(&w, cyc);
        long sum = 0;
        int peak = 0;
        for (int i = 0; i < DRAW_CYCLE; i++) {
            sum += cyc[i];
            if (abs(cyc[i]) > peak) peak = abs(cyc[i]);
        }
        check(labs(sum) / DRAW_CYCLE < 300 && peak > 29000 && peak < 30000, "a drawn wave plays centred, at a steady level");
        Preset pr = {4, 0, {0.3f, 0.6f}, b, w}, back;
        storage_remove("build/test.vmp");
        check(preset_save("build/test.vmp", &pr) && preset_load("build/test.vmp", &back) && back.sound == 4 &&
                  memcmp(&back.edit.p, &pr.edit.p, sizeof(pr.edit.p)) == 0 && back.edit.set == pr.edit.set &&
                  memcmp(back.wave.pt, w.pt, DRAW_POINTS) == 0,
              "a preset saves and loads back exactly");
        FILE *pf = fopen("build/test.vmp", "r+b");
        fseek(pf, 12, SEEK_SET);
        fputc(0x77, pf);
        fclose(pf);
        check(!preset_load("build/test.vmp", &back), "a damaged preset is refused");
    }

    // --- keys and scales ------------------------------------------------------
    {
        music_set_key(9, 1);  // A minor
        int n[3], ok = 1;
        static const int want[8] = {69, 71, 72, 74, 76, 77, 79, 81};
        for (int k = 0; k < 8; k++) {
            music_key_notes(k, PLAY_NOTE, 0, n);
            ok &= n[0] == want[k];
        }
        check(ok, "A minor: the keys play A B C D E F G A");
        static const char *const chords[8] = {"Am", "Bdim", "C", "Dm", "Em", "F", "G", "Am"};
        ok = 1;
        for (int k = 0; k < 8; k++) ok &= strcmp(music_key_label(k, PLAY_CHORD), chords[k]) == 0;
        check(ok, "A minor's chords are named Am Bdim C Dm Em F G Am");
        check(music_in_scale(70) == false && music_in_scale(72) && music_key_of_pitch(74) == 3 && music_key_of_pitch(70) == -1,
              "the roll and the key flashes follow the scale");
        music_set_key(4, 6);  // E minor pentatonic: E G A B D, then on up
        static const int penta[8] = {64, 67, 69, 71, 74, 76, 79, 81};
        ok = 1;
        for (int k = 0; k < 8; k++) {
            music_key_notes(k, PLAY_NOTE, 0, n);
            ok &= n[0] == penta[k];
        }
        check(ok && strcmp(music_key_label(5, PLAY_NOTE), "E+") == 0, "a 5-note scale carries on up the keys");
        music_key_notes(0, PLAY_NOTE, -1, n);
        check(n[0] == 52 && music_degree(52) == -5 && music_degree(63) == -1, "octaves down count degrees down");
        check(sampler_slice_of_pitch(64, 4) == 0 && sampler_slice_of_pitch(67, 4) == 1 && sampler_slice_of_pitch(76, 4) == 1,
              "CHOP slices follow the scale's keys");
        // A chopped part's notes, moved when the key changes, play the same
        // slices in every key and scale -- and the keys still walk them.
        int kept = 0, tried = 0, walks = 1;
        for (int from = 0; from < 12 * MUSIC_SCALES; from++)
            for (int to = 0; to < 12 * MUSIC_SCALES; to += 5)
                for (int pitch = 40; pitch < 90; pitch++) {
                    music_set_key(from % 12, from / 12);
                    const int before = sampler_slice_of_pitch(pitch, 8);
                    music_set_key(to % 12, to / 12);
                    kept += sampler_slice_of_pitch(sampler_slice_note_moved(pitch, from % 12, from / 12), 8) == before;
                    tried++;
                }
        for (int k = 0; k < 12 * MUSIC_SCALES; k++) {
            music_set_key(k % 12, k / 12);
            for (int key = 0; key < MUSIC_KEYS; key++) {
                music_key_notes(key, PLAY_NOTE, 0, n);
                walks &= sampler_slice_of_pitch(n[0], 8) == key;
            }
        }
        check(kept == tried && walks, "moved with a key change, a chopped note keeps its slice, in any key");
        music_set_key(0, 0);
    }

    // --- drum kits ------------------------------------------------------------
    {
        DrumKit k;
        drum_kit_stock(&k, 1);
        check(drum_kit_count() == 7 && k.edited == 0 && k.lane[0].level == 100, "seven stock kits, as they come");
        bool all = true;
        for (int i = 0; i < drum_kit_count(); i++) {
            drum_kit_stock(&k, i);
            for (int l = 0; l < DRUM_LANES; l++) all = all && drum_lane_gain(&k, l) > 0.5f && drum_lane_note(&k, l) > 20;
        }
        check(all, "every lane of every kit has a sample, a note and a level");
        int lanes_ok = 0;
        for (int l = 0; l < DRUM_LANES; l++) {
            int n[MUSIC_MAX_NOTES];
            music_key_notes(l, PLAY_DRUM, 0, n);
            lanes_ok += drum_lane_of_note(n[0]) == l;
        }
        check(lanes_ok == DRUM_LANES && drum_lane_of_note(60) == -1, "each drum key's note finds its lane");
        drum_kit_stock(&k, 0);
        const uint16_t first = k.lane[0].preset;
        for (int i = 0; i < 155; i++) drum_lane_step(&k, 0, 1);
        check(k.lane[0].preset == first && (k.edited & 1), "stepping through all 155 samples comes back round");
        drum_lane_set_tune(&k, 0, 99);
        drum_lane_set_level(&k, 0, 999);
        check(k.lane[0].tune == DRUM_TUNE_MAX && k.lane[0].level == DRUM_LEVEL_MAX, "TUNE and LEVEL stay in range");
        drum_lane_use_own(&k, 3);
        check(k.lane[3].preset == DRUM_USER_PRESET + 3 && drum_lane_note(&k, 3) == 60.0f, "a lane can play its own sample");
        k.lane[5].preset = 9999;  // damaged: back to the kit's own
        drum_kit_clamp(&k);
        check(k.lane[5].preset != 9999 && k.lane[3].preset == DRUM_USER_PRESET + 3, "an unknown sample falls back to the kit's");
    }

    // --- sample edits ---------------------------------------------------------
    {
        SampleEdit e = {0.25f, 0.75f, 4, {0}};
        sampler_edit_even(&e);
        int first, n = sampler_region(&e, 1000, -1, &first);
        check(first == 250 && n == 500, "START..END picks the middle of the take");
        int f1, n1 = sampler_region(&e, 1000, 1, &f1), f3, n3 = sampler_region(&e, 1000, 3, &f3);
        check(f1 == 375 && n1 == 125 && f3 + n3 == 750, "CHOP 4 cuts the region into four equal slices");
        static const int pitches[] = {60, 62, 64, 65, 67, 69, 71, 72, 61, 59};
        static const int want[] = {0, 1, 2, 3, 0, 1, 2, 3, 0, 3};  // B3 is one step below C4: the last slice
        int right = 0;
        for (int i = 0; i < 10; i++) right += sampler_slice_of_pitch(pitches[i], 4) == want[i];
        check(right == 10, "the keys walk through the slices, wrapping; sharps take the slice below");
        SampleEdit bad = {0.9f, 0.1f, 1, {0}};
        sampler_edit_clamp(&bad);
        check(bad.start < bad.end && bad.slices == 0, "a back-to-front edit is put right");

        // Cuts moved by hand: slices of different lengths.
        SampleEdit u = {0.0f, 1.0f, 4, {0.1f, 0.5f, 0.6f}};
        int fa, na = sampler_region(&u, 1000, 0, &fa), fb, nb = sampler_region(&u, 1000, 1, &fb);
        int fc, nc = sampler_region(&u, 1000, 3, &fc);
        check(fa == 0 && na == 100 && fb == 100 && nb == 400 && fc == 600 && nc == 400, "uneven cuts make uneven slices");
        // Cuts out of order or outside START..END are put back in line.
        SampleEdit m2 = {0.2f, 0.8f, 4, {0.7f, 0.1f, 0.95f}};
        sampler_edit_clamp(&m2);
        bool ordered = m2.start < m2.cut[0] && m2.cut[0] < m2.cut[1] && m2.cut[1] < m2.cut[2] && m2.cut[2] < m2.end;
        check(ordered && m2.cut[3] == 0.0f, "cuts stay in order inside START..END");
        // Moving START past cuts pushes them along rather than crossing them.
        SampleEdit pu = {0.0f, 1.0f, 4, {0.25f, 0.5f, 0.75f}};
        pu.start = 0.6f;
        sampler_edit_clamp(&pu);
        check(pu.cut[0] > 0.6f && pu.cut[0] < pu.cut[1] && pu.cut[2] < 1.0f, "START dragged over the cuts pushes them along");

        // Auto-chop: four drum-like hits (a click and a decay) at known places
        // in a quiet bed; CHOP 4 cuts just before hits 2, 3 and 4.
        static int16_t loop[SAMPLER_RATE * 2];
        const int n2 = SAMPLER_RATE * 2, at[4] = {800, 9000, 15000, 26000};
        for (int i = 0; i < n2; i++) loop[i] = (int16_t)(((i * 7919) % 200) - 100);  // a quiet hiss
        for (int h = 0; h < 4; h++)
            for (int i = 0; i < 3000 && at[h] + i < n2; i++)
                loop[at[h] + i] += (int16_t)(20000.0 * exp(-i / 500.0) * sin(i * 0.31));
        SampleEdit ac = {0.0f, 1.0f, 4, {0}};
        const int hits = sampler_auto_chop(loop, n2, &ac);
        int near_hits = 0;
        for (int k = 0; k < 3; k++) {
            const int f = (int)(ac.cut[k] * n2);
            near_hits += f <= at[k + 1] && f > at[k + 1] - SAMPLER_RATE / 100;  // within 10 ms before
        }
        check(hits == 3 && near_hits == 3, "CHOP 4 cuts just before each hit");
        // No hits (a steady tone): even slices instead.
        for (int i = 0; i < n2; i++) loop[i] = (int16_t)(8000 * sin(i * 0.05));
        SampleEdit flat = {0.0f, 1.0f, 4, {0}};
        const int fh = sampler_auto_chop(loop, n2, &flat);
        check(fh == 0 && fabsf(flat.cut[1] - 0.5f) < 0.01f, "with no hits, the slices are even");
        // Snapping lands on a zero crossing.
        const float sn = sampler_snap(loop, n2, 0.3f);
        const int si = (int)(sn * n2);
        check(si > 0 && ((loop[si - 1] < 0) != (loop[si] < 0) || loop[si] == 0) && fabsf(sn - 0.3f) < 0.003f,
              "a cut snaps to the nearest zero crossing");
        static int16_t in[2205], out[4000];
        for (int i = 0; i < 2205; i++) in[i] = (int16_t)(i * 10);
        int m = sampler_resample(in, 2205, 22050, out, 4000, SAMPLER_RATE);
        check(abs(m - 1637) <= 1 && abs(out[m / 2] - in[(int)(m / 2 * 22050.0 / SAMPLER_RATE)]) <= 10,
              "resampling 22.05 kHz tape to the sampler's rate keeps length and shape");
    }

    // --- WAV ------------------------------------------------------------------
    {   // A streamed stereo WAV (the mixdown): blocks in, sizes patched on close.
        WavStream ws;
        bool ok = wav_stream_open(&ws, "build/stream.wav", 44100, 2);
        static int16_t blk[256 * 2];
        for (int b = 0; b < 10 && ok; b++) {
            for (int i = 0; i < 256; i++) blk[2 * i] = blk[2 * i + 1] = (int16_t)(b * 256 + i);
            ok = wav_stream_write(&ws, blk, 256);
        }
        ok &= wav_stream_close(&ws);
        static int16_t back[4000];
        int srate = 0, sn = wav_read("build/stream.wav", back, 4000, &srate);
        check(ok && sn == 2560 && srate == 44100 && back[0] == 0 && back[2559] == 2559,
              "a streamed stereo WAV reads back whole, with the right length");
    }
    static int16_t wav_in[4000], wav_out[4000];
    for (int i = 0; i < 4000; i++) wav_in[i] = (int16_t)((i * 37) % 30000 - 15000);
    int rate = 0;
    check(wav_write("build/test.wav", wav_in, 4000, 22050), "a WAV file is written");
    int got = wav_read("build/test.wav", wav_out, 4000, &rate);
    check(got == 4000 && rate == 22050 && memcmp(wav_in, wav_out, sizeof(wav_in)) == 0, "it reads back sample-exact at its rate");
    check(wav_read("build/missing.wav", wav_out, 4000, &rate) < 0, "a missing WAV is reported");

    printf(fails ? "\n%d logic problem(s)\n" : "\nall logic OK\n", fails);
    return fails ? 1 : 0;
}
