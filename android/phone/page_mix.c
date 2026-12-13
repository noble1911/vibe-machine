// page_mix.c -- a strip for each track and the master: a fader with its
// meter, MUTE and SOLO; the picked strip's effects as sliders; and MIXDOWN.

#define FILE_ID 6
#include <math.h>
#include <stdio.h>

#include "phone.h"
#include "shapes.h"
#include "ui.h"

#define GAP 6.0f
#define MASTER MIX_STRIPS
#define VOLUME_DEFAULT 0.4f  // (a new song's: core.c)

static bool s_master;  // the master's picked, rather than the current track

static void strip(R r, int k) {
    const Theme *t = ui_theme();
    const bool on = k == MASTER ? s_master : !s_master && g_phone.track == k;
    const uint32_t face = k == MASTER ? hue(4) : track_rgb(k);
    char name[20];
    if (k == MASTER) snprintf(name, sizeof(name), "MASTER");
    else if (k >= MIX_DRUMS) snprintf(name, sizeof(name), "%s", strip_name(k));
    else snprintf(name, sizeof(name), "%d %s", k + 1, sound_get(k == g_app.part ? g_app.sound : g_app.parts[k].sound)->name);
    if (button_now(ID(k), cut_top(&r, 40, 4), face, on, name)) {
        s_master = k == MASTER;
        if (k != MASTER) pick_track(k);
    }
    if (k == MASTER) {
        float v = g_app.params[PARAM_VOLUME], m = 0;
        for (int i = 0; i < MIX_STRIPS; i++) m = fmaxf(m, g_app.mix_meter[i]);
        const R val = cut_bottom(&r, 40, 4);
        if (fader(ID(k), r, face, &v, VOLUME_DEFAULT, m * sqrtf(v / VOLUME_DEFAULT), false)) set_param(PARAM_VOLUME, v);
        card(val, t->card, false);
        textf(val.x + val.w / 2 - 1.5f, val.y + val.h / 2 - 1.5f, 14, opaque(ink_on(t, t->card)), CENTER, val.w - 8, "%d%%", (int)lrintf(v * 100));
        return;
    }
    const int tape = part_on_tape(k);  // (the live one's quiet, the tape plays it)
    char on_tape[12];
    snprintf(on_tape, sizeof(on_tape), "TAPE %c", (char)('1' + tape));
    const bool muted = (g_app.seq.muted >> k) & 1u, solo = (g_app.mix_solo >> k) & 1u;
    const R ms = cut_bottom(&r, g_phone.wide ? 40 : 84, 4);
    if (button_now(ID(k), g_phone.wide ? col(ms, 2, 0, 4) : row(ms, 2, 0, 4), hue(0), muted, tape >= 0 ? on_tape : "MUTE")) mix_mute(k);
    if (button_now(ID(k), g_phone.wide ? col(ms, 2, 1, 4) : row(ms, 2, 1, 4), hue(3), solo, "SOLO")) mix_solo(k);
    if (fader(ID(k), r, face, &g_app.mix[k].level, mix_default_value(k, MIX_GRAB_FADER), g_app.mix_meter[k], !mix_audible(k))) mix_apply(k);
    track_creature(k, r.x + r.w / 2 - 1.5f, fader_y(r, g_app.mix[k].level) - 9, 13, on ? t->card : face);  // (riding it)
}

static void tone_label(char *out, size_t len, float v) {
    const int d = (int)lrintf((v - 0.5f) * 200);
    if (d) snprintf(out, len, "%s %d", d < 0 ? "DARK" : "BRIGHT", d < 0 ? -d : d);
    else snprintf(out, len, "FLAT");
}

static void knob(int id, R r, int k, MixKnob i) {
    float *v = mix_value(k, MIX_GRAB_KNOB + i);
    const float was = *v;
    char val[16];
    const int p = (int)lrintf((*v - 0.5f) * 200);
    if (i == MIX_TONE) tone_label(val, sizeof(val), *v);
    else if (i != MIX_PAN) snprintf(val, sizeof(val), "%d%%", (int)lrintf(*v * 100));
    else if (p) snprintf(val, sizeof(val), "%c%d", p < 0 ? 'L' : 'R', p < 0 ? -p : p);
    else snprintf(val, sizeof(val), "MIDDLE");
    const bool set = i == MIX_TONE || i == MIX_PAN ? slider_mid(id, r, track_rgb(k), v, mixer_knob_name(i), val)
                                                   : slider(id, r, track_rgb(k), v, mixer_knob_name(i), val);
    if (set && *v != was) mix_apply(k);
}

static void master_knob(int id, R r, EngineParam p) {
    const uint32_t face = hue(4);
    float v = g_app.params[p];
    char val[16];
    if (p == PARAM_TONE) tone_label(val, sizeof(val), v);
    else snprintf(val, sizeof(val), "%d%%", (int)lrintf(v * 100));
    if (p == PARAM_TONE ? slider_mid(id, r, face, &v, engine_param_name(p), val) : slider(id, r, face, &v, engine_param_name(p), val)) set_param(p, v);
}

static void mixdown(R r) {
    char label[48];
    const int s = (int)g_app.mixdown_secs;
    if (g_app.mixdown) snprintf(label, sizeof(label), "%s %d:%02d - TAP TO STOP", g_app.mixdown == 2 ? "ECHOES" : "RECORDING", s / 60, s % 60);
    else snprintf(label, sizeof(label), "MIXDOWN: SAVE IT AS A WAV");
    if (button(ID(0), r, hue(0), g_app.mixdown && ((g_tick / 20) & 1) ? ON : ACT, label)) mixdown_button();
}

static void knobs(R r) {
    if (s_master) {
        static const EngineParam kP[3] = {PARAM_TONE, PARAM_ECHO, PARAM_REVERB};
        for (int i = 0; i < 3; i++) master_knob(ID(i), row(r, 3, i, GAP), kP[i]);
        return;
    }
    static const MixKnob kK[MIX_KNOBS] = {MIX_TONE, MIX_PAN, MIX_ECHO, MIX_VERB, MIX_DRIVE, MIX_CRUSH};
    const int cols = g_phone.wide ? 1 : 2;
    for (int i = 0; i < MIX_KNOBS; i++) knob(ID(i), col(row(r, MIX_KNOBS / cols, i / cols, GAP), cols, i % cols, GAP), g_phone.track, kK[i]);
}

void page_mix(R r) {
    char label[40];
    if (s_master) snprintf(label, sizeof(label), "MASTER");
    else if (g_phone.track >= DRUMS) snprintf(label, sizeof(label), "%s", strip_name(g_phone.track));
    else snprintf(label, sizeof(label), "TRACK %d: %s", g_phone.track + 1, sound_get(g_app.sound)->name);
    if (g_phone.wide) {
        track_row(&r);
        R side = cut_right(&r, r.w * 0.4f, 12);
        mixdown(section_bottom(&side, 38, NULL));
        knobs(panel(side, label));
    } else {
        mixdown(section(&r, 40, "THE WHOLE SONG"));
        knobs(section_bottom(&r, 3 * 44, label));
        r = panel(r, "LEVELS");
    }
    for (int k = 0; k <= MASTER; k++) strip(col(r, MASTER + 1, k, 4), k);
}
