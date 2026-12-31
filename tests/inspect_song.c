// inspect_song -- print what a saved song (.vms) holds, on the build
// machine: patterns, parts, mixer, arrangement, FX moves. Handy for
// checking what the story build (make STORY=1) actually made.
//   make -C tests build/inspect_song && tests/build/inspect_song path/to/song.vms
#include <stdio.h>
#include <string.h>

#include "storage.h"

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    static SaveState st;
    if (!storage_load(argv[1], &st)) {
        printf("can't load %s\n", argv[1]);
        return 1;
    }
    printf("name \"%s\"  bpm %d  swing %.2f  song %d  slot %c  part %d  muted 0x%x\n", st.name, st.bpm, st.swing, st.song,
           'A' + st.slot, st.part + 1, st.muted);
    for (int k = 0; k < PARTS; k++)
        printf("part %d: sound %d patch %d macros %.2f %.2f\n", k + 1, st.parts[k].sound, st.parts[k].patch,
               st.parts[k].macro[0], st.parts[k].macro[1]);
    for (int k = 0; k < PARTS; k++) {
        const Crew *c = &st.crew[k];
        if (crew_empty(c)) continue;
        printf("part %d synth %.*s, %d wires\n", k + 1, CREW_NAME, c->name, (int)c->wires);
        for (int i = 0; i < CREW_MAX; i++) {
            const CrewOne *o = &c->one[i];
            if (!o->kind) continue;
            printf("  %2d %s", i + 1, crew_kind_name(o->kind));
            if (crew_flavours(o->kind)) printf(" %s", crew_flavour_name(o->kind, o->flavour));
            if (o->lock) printf(" SYNC");
            for (int j = 0; j < crew_knobs(o->kind); j++) printf(" %s=%.3f", crew_knob_name(o->kind, j), o->knob[j]);
            putchar('\n');
        }
        for (int i = 0; i < c->wires; i++) {
            const CrewWire *w = &c->wire[i];
            printf("  %2d%s -> %2d %.3f\n", w->from + 1, w->from == CREW_PAD ? (w->port ? "Y" : "X") : " ", w->to + 1, w->amount);
        }
    }
    for (int i = 0; i < SEQ_SLOTS; i++) {
        const SeqPattern *p = &st.slots[i];
        int hits = 0, fx = 0, punch = 0;
        for (int s = 0; s < SEQ_STEPS_MAX; s++) {
            for (int l = 0; l < 8; l++) hits += (p->drums[s] >> l) & 1;
            fx += p->fx[s] != 0;
            punch += p->punch[s] != 0;
        }
        if (!hits && !p->count && !fx && !punch) continue;
        printf("slot %c: %d bar(s), %d drum hits, %d notes, %d FX steps, %d PUNCH steps\n", 'A' + i, seq_bars(p), hits,
               p->count, fx, punch);
        for (int l = 0; l < DRUM_LANES; l++) {
            printf("   %-6s ", drum_lane_name(l));
            for (int s = 0; s < seq_len(p); s++) putchar(!((p->drums[s] >> l) & 1) ? '.' : seq_drum_again(p, s, l) ? '2' : seq_drum_late(p, s, l) ? 'l' : 'x');
            putchar('\n');
        }
        printf("   accent ");
        for (int s = 0; s < seq_len(p); s++) putchar((p->accents >> s) & 1 ? 'x' : '.');
        putchar('\n');
        for (int n = 0; n < p->count; n++)
            printf("   note part %d step %2d pitch %d len %d vel %d flags %d\n", p->notes[n].part + 1, p->notes[n].step + 1,
                   p->notes[n].pitch, p->notes[n].len, p->notes[n].vel, p->notes[n].flags);
        if (fx) {
            printf("   fx ");
            for (int s = 0; s < seq_len(p); s++) putchar(p->fx[s] ? '0' + p->fx[s] : '.');
            putchar('\n');
        }
        for (int s = 0; s < seq_len(p) && punch; s++)
            if (p->punch[s]) printf("   punch step %2d: 0x%04x\n", s + 1, p->punch[s]);
    }
    for (int k = 0; k < MIX_STRIPS; k++)
        printf("strip %d: level %.2f drive %.2f crush %.2f tone %.2f pan %.2f echo %.2f verb %.2f\n", k + 1, st.mix[k].level,
               st.mix[k].knob[MIX_DRIVE], st.mix[k].knob[MIX_CRUSH], st.mix[k].knob[MIX_TONE], st.mix[k].knob[MIX_PAN],
               st.mix[k].knob[MIX_ECHO], st.mix[k].knob[MIX_VERB]);
    printf("key %d scale %d; arp %s mode %d rate %d octaves %d\n", st.key_root, st.key_scale, st.arp.on ? "on" : "off",
           st.arp.mode, st.arp.rate, st.arp.octaves);
    printf("arrangement: %d rows, %s\n", st.arr.count, st.arr.loop ? "LOOP" : "STOP");
    for (int i = 0; i < st.arr.count; i++)
        printf("   %c x%d mutes 0x%x\n", 'A' + st.arr.rows[i].slot, st.arr.rows[i].reps, st.arr.rows[i].mutes);
    return 0;
}
