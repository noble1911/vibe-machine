// tape_probe -- records a known tone onto the tape and checks playback,
// reverse, mute, clear and the idle pass-through.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tape.h"

#define RATE 44100
#define BLOCK 128

static int fails;
static void check(int ok, const char *what) {
    printf("%-58s %s\n", what, ok ? "ok" : "FAIL");
    fails += !ok;
}

static long s_t;
// Run `secs`; feed a 440 Hz tone if `tone`, else silence. Returns output RMS
// and (via *corr) correlation with a 440 Hz sine at the tape's own clock.
static double run(double secs, int tone, double *pitch_hz) {
    int16_t b[BLOCK * 2];
    double sq = 0;
    long n = 0, crossings = 0;
    int prev = 0;
    for (int done = 0; done < (int)(secs * RATE); done += BLOCK) {
        for (int i = 0; i < BLOCK; i++, s_t++) {
            int16_t v = tone ? (int16_t)(0.5 * 32767 * sin(2 * M_PI * 440.0 * s_t / RATE)) : 0;
            b[2 * i] = b[2 * i + 1] = v;
        }
        tape_process(b, BLOCK, RATE);
        for (int i = 0; i < BLOCK; i++) {
            int x = b[2 * i];
            sq += (double)x * x;
            if ((x >= 0) != (prev >= 0)) crossings++;
            prev = x;
            n++;
        }
    }
    if (pitch_hz) *pitch_hz = crossings / 2.0 / secs;
    return sqrt(sq / n) / 32768.0;
}

// --- with the sequencer -----------------------------------------------------
// A stand-in for it: steps at `bpm` from frame 0, and a synth that plays a
// different pitch on each beat of a `bars`-bar pattern, with a tail that rings
// into the next beat.
static long s_f;       // frames since it started
static int s_next;     // the next step to fire
static int s_synth = 1;  // it's heard (and recorded)
static float s_peakjump;
static int s_lastout;
static int s_stop_at;    // the song ends at this step (0: it goes on)...
static long s_stopped;   // ...and did, so long ago: the synth's tail rings (700 Hz), or -1
static double s_base = 200.0;
static double s_ph;
static void beat_start(void) { s_f = 0, s_next = 0, s_stopped = -1, s_ph = 0; }
static double beat_run(double secs, int bpm, int bars, int16_t *out, long max) {
    int16_t b[BLOCK * 2];
    double sq = 0;
    long n = 0;
    const double step = RATE * 15.0 / bpm;
    s_peakjump = 0;
    for (long done = 0; done < (long)(secs * RATE); done += BLOCK) {
        int fired = 0;
        if (s_stopped >= 0) {
            tape_clock(bpm, false, false, 0, bars);
        } else {
            if (s_f >= s_next * step) fired = 1, s_next++;
            const bool over = s_stop_at && s_next > s_stop_at;
            tape_clock(bpm, !over, fired && !over, (s_next - 1) % (16 * bars), bars);
            if (over) tape_song_over(), s_stopped = 0;
        }
        for (int i = 0; i < BLOCK; i++) {
            const double beat = (s_f + i) / (step * 4);
            const double hz = s_stopped >= 0 ? 700.0 : s_base + 40.0 * ((long)beat % (4 * bars));
            s_ph += 2 * M_PI * hz / RATE;
            const double loud = s_stopped >= 0 ? 8000 * exp(-4.0 * (s_stopped + i) / RATE) : 8000;
            b[2 * i] = b[2 * i + 1] = s_synth ? (int16_t)(loud * sin(s_ph)) : 0;
        }
        if (s_stopped >= 0) s_stopped += BLOCK;
        tape_process(b, BLOCK, RATE);
        for (int i = 0; i < BLOCK; i++, n++) {
            const float j = fabsf((float)(b[2 * i] - s_lastout));
            if (j > s_peakjump) s_peakjump = j;
            s_lastout = b[2 * i];
            sq += (double)b[2 * i] * b[2 * i];
            if (out && n < max) out[n] = b[2 * i];
        }
        s_f += BLOCK;
    }
    return sqrt(sq / n) / 32768.0;
}
// The pitch of out[a..b).
static double pitch(const int16_t *o, long a, long b) {
    long c = 0;
    for (long i = a + 1; i < b; i++) c += (o[i] >= 0) != (o[i - 1] >= 0);
    return c / 2.0 / ((b - a) / (double)RATE);
}

// One pass of the synth's pattern onto the tape. (`track` -1: just record it.)
static void bounce(int track, int bars, bool merge, int bpm) {
    tape_bounce(bars, false, bpm);
    s_stop_at = 16 * bars;
    s_synth = 1;
    beat_start();
    for (int k = 0; k < 400 && tape_status().bounce != TAPE_BOUNCE_DONE; k++) beat_run(0.05, bpm, bars, NULL, 0);
    s_stop_at = 0;
    s_synth = 0;
    if (track >= 0) check(tape_bounce_keep(track, merge), merge ? "a bounce merges onto a track" : "a bounce goes onto a track");
}

static void with_the_beat(void) {
    static int16_t out[RATE * 12];
    for (int t = 0; t < TAPE_TRACKS; t++) tape_clear(t), tape_mute(t, false);
    tape_record(false);
    tape_set_speed(1.0f);
    tape_follow(true);
    // Bounce a two-bar pattern at 120 (a bar is 2 s): one pass, and its tail.
    s_synth = 1;
    tape_bounce(2, false, 120);
    s_stop_at = 32;
    beat_start();
    beat_run(3.9, 120, 2, NULL, 0);
    TapeStatus st = tape_status();
    check(st.bounce == TAPE_BOUNCE_REC && fabsf(st.bounce_at - 0.975f) < 0.01f && !st.used[1], "a bounce records the pattern from its top");
    beat_run(0.3, 120, 2, NULL, 0);
    check(tape_status().bounce == TAPE_BOUNCE_TAIL && !tape_status().playing, "...then what rings on after it");
    beat_run(3.0, 120, 2, NULL, 0);
    check(tape_status().bounce == TAPE_BOUNCE_DONE && !tape_status().used[1], "...until that has died away; the tape is as it was");
    check(tape_bounce_keep(1, false), "...and then it goes onto a track");
    s_stop_at = 0;
    st = tape_status();
    int len = 0;
    const int16_t *data = tape_track_data(1, &len);
    const float tail = (len - 4 * TAPE_RATE) / (float)TAPE_RATE;
    printf("  its tail: %.2f s\n", tail);
    check(!st.bounce && st.loop[1] == 2 && st.tail[1] == 2 && tail > 0.8f && tail < 2.5f && data[0] < 2500, "it loops the pass, with the tail after it");
    check(st.bpm == 120 && fabsf(st.bar - 2.0f) < 0.001f && fabsf(st.length - 60.0f) < 0.01f, "the tape knows its tempo, and bars");
    // The song plays it, twice round, and ends: the tape stops with it, and rings.
    s_synth = 0;
    tape_select(0);
    tape_rewind();
    tape_play(true);
    s_stop_at = 64;
    beat_start();
    beat_run(7.9, 120, 2, NULL, 0);
    const bool ran = tape_status().playing;
    beat_run(0.15, 120, 2, NULL, 0);
    const double ring = beat_run(0.3, 120, 2, out, RATE * 12), ring_hz = pitch(out, 0, (long)(0.28 * RATE));
    const bool stopped = !tape_status().playing;
    beat_run(2.5, 120, 2, NULL, 0);
    const double after = beat_run(1.0, 120, 2, NULL, 0);
    printf("  after the song: rms %.3f at %.0f Hz, then %.5f\n", ring, ring_hz, after);
    check(ran && stopped && fabs(ring_hz - 700) < 25 && ring > 0.02, "when the song ends the tape stops, and its tail rings out");
    check(after < 1e-4, "...and then there's silence");
    // Cut short: nothing.
    tape_bounce(2, false, 120);
    s_stop_at = 12;
    beat_start();
    beat_run(2.0, 120, 2, NULL, 0);
    s_stop_at = 0;
    check(!tape_status().bounce && tape_status().used[1], "a bounce you stop leaves the tape as it was");
    tape_rewind();
    tape_play(true);
    beat_start();
    s_synth = 0;
    beat_run(0.1, 120, 2, NULL, 0);
    double rms = beat_run(12.0, 120, 2, out, RATE * 12);  // from 8.2 s: 0.2 s into the loop
    int good = 0, all = 0;
    for (int beat = 0; beat < 23; beat++) {  // the middle of each beat
        const long a = (long)((beat * 0.5 + 0.35 - 0.2 + 0.0) * RATE), b = a + RATE / 10;
        if (a < 0 || b > RATE * 12) continue;
        all++;
        good += fabs(pitch(out, a, b) - (200.0 + 40.0 * (beat % 8))) < 12.0;
    }
    printf("  looped: %d of %d beats right, rms %.3f, biggest jump %.0f\n", good, all, rms, s_peakjump);
    check(good == all && all > 20, "the loop plays on in time, beat for beat");
    check(s_peakjump < 1500, "...with no click where it goes round");

    // Faster: the tape keeps up, at a higher pitch.
    beat_start();
    tape_rewind();
    beat_run(4.0, 150, 2, out, RATE * 12);
    good = all = 0;
    for (int beat = 0; beat < 8; beat++) {  // 0.4 s a beat
        const long a = (long)((beat * 0.4 + 0.15) * RATE), b = a + RATE / 10;
        all++;
        good += fabs(pitch(out, a, b) - 1.25 * (200.0 + 40.0 * (beat % 8))) < 14.0;
    }
    check(good == all && tape_status().bpm == 120, "at a new tempo it stays on the beat (and its pitch goes with it)");
    // For minutes: no drift.
    beat_run(95.0, 137, 2, NULL, 0);
    {
        st = tape_status();
        const double at = fmod(st.seconds / st.bar, 1.0), beat = fmod(s_f / (RATE * 240.0 / 137), 1.0);
        (void)at, (void)beat;
        double secs = 0;  // run up to a bar line, and look at the head there
        const int n0 = s_next;
        while (s_next == n0 || (s_next - 1) % 16) beat_run(0.0029, 137, 2, NULL, 0), secs += 0.0029;
        st = tape_status();
        double off = fmod(st.seconds / st.bar, 1.0);
        if (off > 0.5) off -= 1.0;
        printf("  after 95 s at 137: %.1f ms off the bar\n", off * st.bar * 1000);
        check(fabs(off * st.bar) < 0.012 && secs < 2.0, "...and after a minute and a half it still is");
    }
    // Scratched away, it finds the beat again at the next bar.
    tape_scrub(true, 3.0f);
    beat_run(0.33, 120, 2, NULL, 0);
    tape_scrub(false, 0.0f);
    beat_start();
    beat_run(4.6, 120, 2, NULL, 0);
    st = tape_status();
    {
        double off = fmod(st.seconds - 4.6 + 60.0, 4.0);
        if (off > 2.0) off -= 4.0;
        check(fabs(off) < 0.02, "scratched away, it's back with the pattern by the next bar");
    }
    // Any track can loop; one that's longer than the tape plays it all.
    tape_set_loop(1, 5);
    const int four = tape_status().loop[1];
    tape_set_loop(1, 1);
    check(four == 4 && tape_track_frame(1, 5.0f) == TAPE_RATE && tape_track_frame(0, 5.0f) == 5 * TAPE_RATE,
          "loops are 1, 2, 4... bars, and fold along the tape");
    // Merged with one bar of something else: both, for the longer loop.
    tape_set_loop(1, 2);
    tape_play(false);
    beat_run(1.0, 120, 2, NULL, 0);
    {
        static int16_t was[4 * TAPE_RATE];
        memcpy(was, tape_track_data(1, &len), sizeof(was));
        s_base = 900.0;
        bounce(1, 1, true, 120);
        s_base = 200.0;
        st = tape_status();
        const int16_t *d = tape_track_data(1, &len);
        double same = 0, first = 0, second = 0;
        for (int i = 2000; i < 2 * TAPE_RATE - 2000; i++) {
            const double a = d[i] - was[i], b = d[i + 2 * TAPE_RATE] - was[i + 2 * TAPE_RATE];
            first += a * a, second += b * b, same += (double)was[i] * was[i];
        }
        check(st.loop[1] == 2 && first > same * 0.2 && second > same * 0.2, "...the shorter one goes round under the longer one");
        bounce(2, 2, false, 120);
        check(tape_bounce_keep(2, false) == false && tape_status().used[2], "(once)");
        // A row of the song without it: silent, after its tail; and back, from its start.
        tape_mute(2, true);
        tape_rewind();
        tape_play(true);
        beat_start();
        beat_run(4.0, 120, 2, NULL, 0);
        tape_row(0x2, TAPE_ROW_START);
        const double ringing = beat_run(0.2, 120, 2, NULL, 0);
        beat_run(2.6, 120, 2, NULL, 0);
        const double off = beat_run(1.2, 120, 2, NULL, 0);
        tape_row(0, TAPE_ROW_START);
        beat_run(0.1, 120, 2, NULL, 0);
        const double on = beat_run(1.0, 120, 2, NULL, 0);
        printf("  a row without it: %.3f, %.5f; then %.3f\n", ringing, off, on);
        check(ringing > 0.01 && off < 1e-4 && on > 0.05, "a track sits out a row of the song, once its tail is over");
        const int at = tape_track_frame(1, tape_status().seconds);
        check(abs(at - (int)(1.1 * TAPE_RATE)) < 600, "...and starts from its top with the next");
        tape_play(false);
        beat_run(0.5, 120, 2, NULL, 0);
        tape_clear(2);
        tape_mute(2, false);
    }
    tape_mute(1, true);
    // Recording while the tape runs fast leaves no holes.
    s_synth = 1;
    tape_select(0);
    tape_rewind();
    tape_play(true);
    beat_start();
    tape_record(true);
    beat_run(1.0, 240 + 60, 1, NULL, 0);  // 2.5 x
    tape_record(false);
    tape_play(false);
    s_synth = 0;
    beat_run(0.5, 120, 1, NULL, 0);
    {
        const int16_t *d = tape_track_data(0, &len);
        int run = 0, worst = 0;
        for (int i = 0; i < len; i++) {
            run = d[i] == 0 ? run + 1 : 0;
            if (run > worst) worst = run;
        }
        check(len > 2.3 * TAPE_RATE && worst < 12, "a take at a fast tempo leaves no gaps on the tape");
    }
    for (int t = 0; t < TAPE_TRACKS; t++) tape_clear(t), tape_mute(t, false);
    tape_clock(96, false, false, 0, 1);
    check(tape_status().bpm == 96 && tape_status().loop[1] == 0, "wiped, the tape takes the sequencer's tempo again");
    tape_follow(false);
}

int main(void) {
    check(tape_init(), "tape memory allocates");

    // Idle: bit-exact pass-through.
    int16_t in[BLOCK * 2], out[BLOCK * 2];
    for (int i = 0; i < BLOCK * 2; i++) in[i] = (int16_t)(i * 97 - 9000);
    memcpy(out, in, sizeof(in));
    tape_process(out, BLOCK, RATE);
    check(memcmp(in, out, sizeof(in)) == 0, "a stopped tape leaves the live sound untouched");

    // Record 2 s of tone on track 0.
    tape_select(0);
    tape_record(true);
    tape_play(true);
    run(2.0, 1, NULL);
    tape_play(false);
    tape_record(false);
    run(0.3, 0, NULL);
    TapeStatus st = tape_status();
    check(st.used[0] && !st.used[1], "recording marks only the armed track as used");

    // Play it back over silence.
    tape_rewind();
    tape_play(true);
    double hz;
    double rms = run(1.5, 0, &hz);
    printf("  playback: rms %.3f  pitch %.0f Hz\n", rms, hz);
    check(rms > 0.2 && fabs(hz - 440) < 15, "playback returns the tone at its pitch");

    // Double speed: an octave up.
    tape_rewind();
    tape_set_speed(2.0f);
    run(0.2, 0, NULL);
    run(0.5, 0, &hz);
    printf("  double speed: pitch %.0f Hz\n", hz);
    check(fabs(hz - 880) < 30, "double speed plays an octave up");

    // Reverse: still the same pitch, head moving backwards.
    tape_set_speed(-1.0f);
    run(0.2, 0, NULL);
    float before = tape_status().seconds;
    run(0.4, 0, &hz);
    float after = tape_status().seconds;
    printf("  reverse: pitch %.0f Hz, head %.2f -> %.2f s\n", hz, before, after);
    check(fabs(hz - 440) < 15 && after < before, "reverse plays backwards at pitch");

    // Mute and clear.
    tape_set_speed(1.0f);
    tape_rewind();
    tape_mute(0, true);
    rms = run(0.5, 0, NULL);
    check(rms < 0.001, "a muted track is silent");
    tape_mute(0, false);
    tape_clear(0);
    rms = run(0.5, 0, NULL);
    check(rms < 0.001 && !tape_status().used[0], "a cleared track is empty");

    // A take is what you play: not the other tracks. A bounce of the mix has
    // them in it, and the FX.
    {
        for (int t = 0; t < TAPE_TRACKS; t++) tape_clear(t), tape_mute(t, false);
        tape_select(0);
        tape_rewind();
        tape_record(true);
        tape_play(true);
        run(1.0, 1, NULL);
        tape_play(false);
        tape_record(false);
        run(0.3, 0, NULL);
        tape_select(2);
        tape_rewind();
        tape_record(true);
        tape_bounce(1, true, 240);  // (a second)
        tape_clock(240, true, true, 0, 1);
        tape_play(true);
        int16_t b[BLOCK * 2];
        for (int done = 0; done < RATE; done += BLOCK) {
            memset(b, 0, sizeof(b));
            tape_play_block(b, BLOCK, RATE);
            for (int i = 0; i < BLOCK * 2; i++) b[i] = (int16_t)(b[i] / 2);  // an "FX" over the tape: half as loud
            tape_record_block(b, BLOCK);
        }
        tape_clock(240, false, false, 0, 1);
        tape_play(false);
        tape_record(false);
        run(1.5, 0, NULL);
        check(tape_status().bounce == TAPE_BOUNCE_DONE && tape_bounce_keep(3, false), "a bounce of the mix");
        int l0 = 0, l2 = 0, l3 = 0;
        const int16_t *t0 = tape_track_data(0, &l0), *t2 = tape_track_data(2, &l2), *t3 = tape_track_data(3, &l3);
        double e0 = 0, e2 = 0, e3 = 0;
        for (int i = TAPE_RATE / 4; i < TAPE_RATE * 3 / 4; i++) e0 += (double)t0[i] * t0[i], e2 += (double)t2[i] * t2[i], e3 += (double)t3[i] * t3[i];
        printf("  the mix is %.2f x track 1\n", sqrt(e3 / e0));
        check(e2 < e0 * 1e-4, "a take doesn't record the other tracks");
        check(sqrt(e3 / e0) > 0.3 && sqrt(e3 / e0) < 0.5, "...a bounce of the mix does, after the FX");
        tape_clear(3);

        // A take that reaches the end of the tape stops there.
        TapeStatus before = tape_status();
        tape_select(3);
        tape_rewind();
        tape_record(true);
        tape_play(true);
        run(TAPE_SECONDS + 1.0, 1, NULL);
        TapeStatus after = tape_status();
        int len3 = 0;
        tape_track_data(3, &len3);
        check(after.ends == before.ends + 1 && !after.playing && !after.recording && len3 >= TAPE_FRAMES - 2,
              "a take stops at the end of the tape instead of wrapping");
        int16_t first = tape_track_data(3, &len3)[TAPE_RATE / 2];
        check(first != 0, "...so the start of the take is still there");
        tape_clear(3);

        // A take running when the song ends goes on until what it hears has died away.
        tape_follow(true);
        tape_select(3);
        tape_rewind();
        tape_record(true);
        tape_play(true);
        s_synth = 1;
        s_stop_at = 16;
        beat_start();
        beat_run(2.3, 120, 1, NULL, 0);
        const bool on = tape_status().recording;
        beat_run(4.0, 120, 1, NULL, 0);
        s_synth = 0;
        s_stop_at = 0;
        tape_track_data(3, &len3);
        printf("  a take over the end of a song: %.2f s\n", len3 / (float)TAPE_RATE);
        check(on && !tape_status().playing && tape_status().overs == 1 && len3 > 2.8 * TAPE_RATE && len3 < 5 * TAPE_RATE, "a take gets the song's tail, and stops");
        tape_follow(false);
        tape_clear(3);
    }

    // Record and play through both 3DS render rates.
    const int rates[] = {32728, 24546};
    for (int r = 0; r < 2; ++r) {
        const int R2 = rates[r];
        tape_clear(2);
        for (int m = 0; m < TAPE_TRACKS; m++) tape_mute(m, true);  // just the tone going in
        tape_select(2);
        tape_rewind();
        tape_record(true);
        tape_play(true);
        int16_t b[BLOCK * 2];
        long t2 = 0;
        for (int done = 0; done < R2; done += BLOCK) {
            for (int i = 0; i < BLOCK; i++, t2++) b[2 * i] = b[2 * i + 1] = (int16_t)(0.5 * 32767 * sin(2 * M_PI * 440.0 * t2 / R2));
            tape_process(b, BLOCK, R2);
        }
        tape_play(false);
        tape_record(false);
        for (int k = 0; k < 40; k++) {
            memset(b, 0, sizeof(b));
            tape_process(b, BLOCK, R2);
        }
        {
            int len2 = 0;
            const int16_t *d2 = tape_track_data(2, &len2);
            double q = 0;
            int zeros = 0;
            for (int i = 1000; i < len2 - 1000; i++) {
                q += (double)d2[i] * d2[i];
                zeros += d2[i] == 0;
            }
            check(len2 > 21000 && len2 < 23500, "a 1-second take is 1 second of tape (nothing stray)");
            (void)q;
            (void)zeros;
        }
        for (int m = 0; m < TAPE_TRACKS; m++) tape_mute(m, m != 2);
        tape_rewind();
        tape_play(true);
        long cross = 0, n2 = 0;
        int prev = 0;
        double sq = 0;
        for (int done = 0; done < R2 * 3 / 4; done += BLOCK) {
            memset(b, 0, sizeof(b));
            tape_process(b, BLOCK, R2);
            for (int i = 0; i < BLOCK; i++, n2++) {
                if (n2 > R2 / 10 && (b[2 * i] >= 0) != (prev >= 0)) cross++;
                prev = b[2 * i];
                sq += (double)b[2 * i] * b[2 * i];
            }
        }
        tape_play(false);
        const double hz = cross / 2.0 / ((n2 - R2 / 10) / (double)R2);
        printf("  at %d Hz: pitch %.0f Hz, rms %.3f\n", R2, hz, sqrt(sq / n2) / 32768.0);
        check(fabs(hz - 440) < 10 && sqrt(sq / n2) / 32768.0 > 0.2, "recording and playing keeps the pitch");
        for (int m = 0; m < TAPE_TRACKS; m++) tape_mute(m, false);
    }

    {   // Saving: a track is dirty once recorded on; a save marks the version
        // it read, so recording more while it was writing keeps it dirty.
        for (int t = 0; t < TAPE_TRACKS; t++) tape_mark_saved(t);
        const int clean = !tape_dirty(0) && !tape_dirty(1);
        tape_select(1);
        tape_rewind();
        tape_record(true);
        tape_play(true);
        run(0.2, 1, NULL);
        const int dirty = tape_dirty(1) && !tape_dirty(0);
        const uint32_t read_at = tape_track_generation(1);  // a background save reads the track here...
        run(0.2, 1, NULL);                                 // ...while more is recorded
        tape_mark_saved_at(1, read_at);
        const int still = tape_dirty(1);
        tape_play(false);
        tape_record(false);
        run(0.1, 0, NULL);
        tape_mark_saved_at(1, tape_track_generation(1));
        const int saved = !tape_dirty(1);
        tape_set_dirty(1);
        const int forced = tape_dirty(1);
        tape_mark_saved(1);
        tape_clear(1);
        check(clean && dirty && still && saved && forced && tape_dirty(1),
              "a save marks what it read: recording on meanwhile keeps it dirty");
    }

    with_the_beat();

    tape_exit();
    printf(fails ? "\n%d tape problem(s)\n" : "\nall tape OK\n", fails);
    return fails ? 1 : 0;
}
