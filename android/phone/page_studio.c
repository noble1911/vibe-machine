// page_studio.c -- the studio, where you wire your own synths up, and the
// list they're kept in. It has the whole screen: a creature has its first knob
// under it, its IN to the left of that and its OUT to the right, and a wire can
// be pulled from either. Tap a creature for the rest of its knobs.

#define FILE_ID 11
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "phone.h"
#include "shapes.h"
#include "songs.h"
#include "vm_android.h"

#define GAP 6.0f

static bool s_open;
static int s_bubble = -1;  // whose knobs are up
static R s_bubble_r;
static R s_field, s_floor, s_tray;  // the field, and what of it they stand on (a line's left under it to say things)
static float s_r;        // how big a creature is
static char s_say[64];
static int s_say_t;
static bool s_changed;   // the crew, this frame: the sound has to hear of it
static bool s_editing;   // this touch has changed something: one step to undo
static float s_sway;     // 0..1, the wires move: only while a note does
static float s_hop[CREW_MAX];

static void say(const char *s) {
    snprintf(s_say, sizeof(s_say), "%s", s);
    s_say_t = 170;
}
static void edit(void) {
    if (!s_editing) crew_before_edit();
    s_editing = s_changed = true;
}
static const char *name_of(int slot) { return crew_kind_name(part_crew()->one[slot].kind); }
static bool sound_wanted(int slot) {  // it does nothing without one
    return slot == CREW_SPEAKER || crew_job(part_crew()->one[slot].kind) == CREW_CHANGES;
}
static void hungry(int slot) {
    char s[64];
    snprintf(s, sizeof(s), "%s IS HUNGRY: FEED IT A SOUND", name_of(slot));
    say(s);
}

void studio_open(void) {
    if (g_phone.track >= PARTS) pick_track(g_app.part);
    for (int k = 0; k < PARTS && g_app.sound != sound_crew_index(); k++)  // (from the menu: to the part that has one)
        if (g_app.parts[k].sound == sound_crew_index()) pick_track(k);
    if (g_app.sound != sound_crew_index()) select_sound(sound_crew_index());
    go_tab(TAB_SOUND);
    s_open = true;
    s_bubble = -1;
    s_say_t = 0;
    say("PULL A WIRE FROM AN OUT TO AN IN");
}
void studio_close(void) {
    if (s_editing) crew_edit_end();
    s_open = s_editing = false;
    release_all();
}
bool studio_shown(void) { return s_open; }

// -------------------------------------------------------- where things are

static void place(int slot, float *x, float *y) {
    const CrewOne *o = &part_crew()->one[slot];
    crew_place(s_floor, s_r, o->x, o->y, x, y);
}
static void unplace(float px, float py, float *x, float *y) {
    float x0, y0, x1, y1;
    crew_place(s_floor, s_r, 0, 0, &x0, &y0);
    crew_place(s_floor, s_r, 1, 1, &x1, &y1);
    *x = fminf(1, fmaxf(0, (px - x0) / (x1 - x0)));
    *y = fminf(1, fmaxf(0, (py - y0) / (y1 - y0)));
}
#define ROW_Y (s_r * 1.62f)  // the knob's, under the creature
static float pill_w(void) { return s_r * 0.62f; }
static void in_at(int slot, float *x, float *y) {
    place(slot, x, y);
    *x -= s_r * 1.26f, *y += ROW_Y;
}
static void out_at(int slot, int port, float *x, float *y) {
    place(slot, x, y);
    *x += slot == CREW_PAD ? s_r * (port ? 0.72f : -0.72f) : s_r * 1.26f;
    *y += ROW_Y;
}
static bool on_pill(float px, float py, float x, float y) { return fabsf(px - x) < pill_w() + 7 && fabsf(py - y) < 17; }
static bool on_body(int slot, float x, float y) {
    float cx, cy;
    place(slot, &cx, &cy);
    const float w = part_crew()->one[slot].kind == CR_STEPPER ? s_r * 1.9f : s_r * 1.15f;
    return fabsf(x - cx) < w && fabsf(y - cy) < s_r * 1.15f;
}

// -------------------------------------------------------------- the wires

#define ROPE 12
typedef struct {
    bool on;
    uint8_t from, port, to;
    float p[ROPE][2], was[ROPE][2];
} Rope;
static Rope s_rope[CREW_WIRES];
typedef struct {
    int t;
    uint32_t rgb;
    float w, p[ROPE][2], was[ROPE][2];
} Loose;
static Loose s_loose[8];

static void rope_lay(float p[ROPE][2], float was[ROPE][2], float x0, float y0, float x1, float y1) {
    for (int i = 0; i < ROPE; i++) {
        const float t = (float)i / (ROPE - 1);
        p[i][0] = was[i][0] = x0 + (x1 - x0) * t;
        p[i][1] = was[i][1] = y0 + (y1 - y0) * t;
    }
}
static void rope_step(float p[ROPE][2], float was[ROPE][2], const float *a, const float *b, float slack) {
    for (int i = 0; i < ROPE; i++)
        for (int k = 0; k < 2; k++) {
            const float v = (p[i][k] - was[i][k]) * 0.9f;
            was[i][k] = p[i][k];
            p[i][k] += v + (k ? 0.5f : 0);
        }
    const float len = (a && b ? hypotf(a[0] - b[0], a[1] - b[1]) * 1.1f + slack : 120) / (ROPE - 1);
    for (int pass = 0; pass < 7; pass++) {
        for (int i = 0; i + 1 < ROPE; i++) {
            const float dx = p[i + 1][0] - p[i][0], dy = p[i + 1][1] - p[i][1], d = fmaxf(0.5f, hypotf(dx, dy)), e = (d - len) / d * 0.5f;
            p[i][0] += dx * e, p[i][1] += dy * e;
            p[i + 1][0] -= dx * e, p[i + 1][1] -= dy * e;
        }
        if (a) p[0][0] = a[0], p[0][1] = a[1];
        if (b) p[ROPE - 1][0] = b[0], p[ROPE - 1][1] = b[1];
    }
}

static Rope *rope_of(const CrewWire *w) {
    Rope *spare = NULL;
    for (int i = 0; i < CREW_WIRES; i++) {
        Rope *q = &s_rope[i];
        if (q->on && q->from == w->from && q->port == w->port && q->to == w->to) return q;
        if (!q->on && !spare) spare = q;
    }
    if (!spare) return &s_rope[0];  // (there's one for every wire)
    *spare = (Rope){.on = true, .from = w->from, .port = w->port, .to = w->to};
    float a[2], b[2];
    out_at(w->from, w->port, &a[0], &a[1]);
    in_at(w->to, &b[0], &b[1]);
    rope_lay(spare->p, spare->was, a[0], a[1], b[0], b[1]);
    return spare;
}
static void ropes_tidy(void) {  // the ones whose wire has gone
    for (int i = 0; i < CREW_WIRES; i++)
        if (s_rope[i].on && crew_find_wire(part_crew(), s_rope[i].from, s_rope[i].port, s_rope[i].to) < 0) s_rope[i].on = false;
}
static void fall(const float p[ROPE][2], uint32_t rgb, float w) {
    Loose *l = &s_loose[0];
    for (int i = 1; i < 8; i++)
        if (s_loose[i].t < l->t) l = &s_loose[i];
    l->t = 50, l->rgb = rgb, l->w = w;
    memcpy(l->p, p, sizeof(l->p));
    memcpy(l->was, p, sizeof(l->was));
}
static float wire_w(float amount) { return s_r * (0.09f + 0.2f * amount); }
static void snip(int wire) {
    const CrewWire w = part_crew()->wire[wire];
    fall((const float(*)[2])rope_of(&w)->p, crew_rgb(part_crew()->one[w.from].kind), wire_w(w.amount));
    edit();
    crew_cut(part_crew(), wire);
    say("SNIP");
}
static int wire_near(float x, float y) {
    int best = -1;
    float bd = 17;
    for (int i = 0; i < part_crew()->wires; i++) {
        const Rope *q = rope_of(&part_crew()->wire[i]);
        for (int k = 2; k < 2 * ROPE - 3; k++) {  // (the points, and halfway between them)
            const int a = k / 2, b = a + (k & 1);
            const float d = hypotf((q->p[a][0] + q->p[b][0]) / 2 - x, (q->p[a][1] + q->p[b][1]) / 2 - y);
            if (d < bd) bd = d, best = i;
        }
    }
    return best;
}

// ------------------------------------------------------------- the fingers

typedef enum { DO_NOTHING, DO_KNOB, DO_WIRE, DO_MOVE, DO_PULL, DO_STEPS, DO_NEW } Do;
typedef struct {
    Do what;
    int slot, port;  // DO_NEW: slot is the kind
    bool back;       // the wire was pulled out of an IN
    float v, dx, dy, x, y;
    float p[ROPE][2], was[ROPE][2];
} Drag;
#define DRAGS 4
static Drag s_drag[DRAGS];

#define TILES 4  // in a group, at most
static const uint8_t kTray[3][TILES] = {{CR_WAVE, CR_NOISE, CR_SHAPER, CR_MORPH}, {CR_FILTER, CR_CRUNCH, CR_ECHO}, {CR_WOBBLE, CR_PUFF, CR_STEPPER}};
static R s_tile[3][TILES];  // (0: nobody there)

static void steps_paint(int slot, float x, float y) {
    float cx, cy;
    place(slot, &cx, &cy);
    const int i = (int)((x - cx + s_r * 1.68f) / (s_r * 0.42f));
    const float v = (cy + s_r * 0.92f - y) / (s_r * 1.1f);
    const uint8_t to = v < 0.1f ? 0 : v > 1 ? 255 : (uint8_t)(v * 255);
    uint8_t *at = &part_crew()->one[slot].step[i < 0 ? 0 : i >= CREW_STEPS ? CREW_STEPS - 1 : i];
    if (*at == to) return;
    edit();
    *at = to;
}

static void grab(Drag *d, const Finger *f) {
    const Crew *c = part_crew();
    const float x = f->x, y = f->y;
    float px, py;
    *d = (Drag){.x = x, .y = y};
    for (int i = CREW_MAX - 1; i >= 0; i--) {
        const CrewOne *o = &c->one[i];
        if (o->kind == CR_NONE) continue;
        for (int port = 0; port < (i == CREW_PAD ? 2 : 1) && crew_has_out(o->kind); port++) {
            out_at(i, port, &px, &py);
            if (!on_pill(x, y, px, py)) continue;
            d->what = DO_WIRE, d->slot = i, d->port = port;
            rope_lay(d->p, d->was, px, py, x, y);
            return;
        }
        if (crew_has_in(o->kind)) {
            in_at(i, &px, &py);
            if (on_pill(x, y, px, py)) {
                d->what = DO_WIRE, d->slot = i, d->back = true;
                rope_lay(d->p, d->was, px, py, x, y);
                return;
            }
        }
        place(i, &px, &py);
        if (crew_knobs(o->kind) && hypotf(px - x, py + ROW_Y - y) < s_r * 0.44f + 9) {
            d->what = DO_KNOB, d->slot = i, d->v = o->knob[0];
            return;
        }
    }
    for (int i = CREW_MAX - 1; i >= 0; i--) {
        if (c->one[i].kind == CR_NONE || !on_body(i, x, y)) continue;
        place(i, &px, &py);
        d->slot = i;
        if (c->one[i].kind == CR_STEPPER && y > py - s_r * 0.3f) {
            d->what = DO_STEPS;
            steps_paint(i, x, y);
            return;
        }
        d->what = DO_MOVE, d->dx = px - x, d->dy = py - y;
        return;
    }
    const int w = wire_near(x, y);
    if (w < 0) {
        s_bubble = -1;
        return;
    }
    d->what = DO_PULL, d->slot = c->wire[w].from, d->port = c->wire[w].port;
    d->dx = c->wire[w].to;  // (the wire itself: its number may change)
    d->v = c->wire[w].amount;
}

// Who a wire being pulled is over, or -1. For one out of an IN, *port is which of their OUTs.
static int wire_target(const Drag *d, int *port) {
    const Crew *c = part_crew();
    int best = -1;
    float bd = s_r * 1.9f, px, py;
    *port = d->port;
    for (int i = 0; i < CREW_MAX; i++) {
        const int kind = c->one[i].kind;
        if (kind == CR_NONE || !(d->back ? crew_has_out(kind) : crew_has_in(kind))) continue;
        for (int q = 0; q < (d->back && i == CREW_PAD ? 2 : 1); q++) {
            if (d->back) out_at(i, q, &px, &py);
            else in_at(i, &px, &py);
            float far = hypotf(px - d->x, py - d->y);
            if (on_body(i, d->x, d->y)) far = fminf(far, s_r * 0.9f);
            if (far < bd) {
                bd = far, best = i;
                if (d->back) *port = q;
            }
        }
    }
    return best;
}

static void plug(const Drag *d) {
    Crew *c = part_crew();
    int port;
    const int other = wire_target(d, &port);
    if (other < 0) {
        fall(d->p, crew_rgb(c->one[d->slot].kind), wire_w(0.5f));
        return;
    }
    const int from = d->back ? other : d->slot, to = d->back ? d->slot : other;
    const char *does = crew_says(c, from, to);
    char s[64];
    if (!does) {
        snprintf(s, sizeof(s), "%s DOESN'T WANT THAT", name_of(to));
        say(s);
        fall(d->p, crew_rgb(c->one[d->slot].kind), wire_w(0.5f));
        return;
    }
    const int had = crew_find_wire(c, from, port, to);
    edit();
    if (had >= 0) {
        c->wire[had].amount = fminf(1, c->wire[had].amount + 0.25f);
        say("EVEN MORE!");
        return;
    }
    const int w = crew_connect(c, from, port, to, 0.5f);
    if (w < 0) {
        say("THAT'S ALL THE WIRE THERE IS");
        return;
    }
    Rope *q = rope_of(&c->wire[w]);  // it's the one that was in your hand
    for (int i = 0; i < ROPE; i++) memcpy(q->p[i], d->p[d->back ? ROPE - 1 - i : i], sizeof(q->p[i])), memcpy(q->was[i], q->p[i], sizeof(q->p[i]));
    s_hop[to] = 1;
    const uint16_t fed = crew_fed(c);
    if (sound_wanted(from) && !((fed >> from) & 1u)) hungry(from);
    else if (sound_wanted(to) && to != CREW_SPEAKER && !((fed >> to) & 1u)) hungry(to);
    else {
        if (from == to) snprintf(s, sizeof(s), "%s IS EATING ITS OWN TAIL", name_of(to));
        else snprintf(s, sizeof(s), "%s %s %s", name_of(from), does, name_of(to));
        say(s);
    }
}

static void arrive(int kind, float x, float y) {
    edit();
    const int slot = crew_add(part_crew(), kind, x, y);
    if (slot < 0) {
        say(kind == CR_ECHO && crew_count(part_crew()) < CREW_MAX ? "TWO ECHOES IS PLENTY" : "THE STUDIO IS FULL");
        return;
    }
    s_hop[slot] = 1;
    char s[64];
    if (sound_wanted(slot)) hungry(slot);
    else {
        snprintf(s, sizeof(s), crew_job(kind) == CREW_MAKES ? "WIRE %s'S OUT TO THE SPEAKER" : "WIRE %s'S OUT TO SOMEBODY'S IN", crew_kind_name(kind));
        say(s);
    }
}
static void arrive_somewhere(int kind) {  // the emptiest spot
    float bx = 0.5f, by = 0.5f, best = -1;
    for (int k = 0; k < 49; k++) {
        const float x = 0.02f + (k % 7) * 0.16f, y = 0.02f + (k / 7) * 0.16f;
        float px, py, qx, qy, near = 1e9f;
        crew_place(s_floor, s_r, x, y, &px, &py);
        for (int i = 0; i < CREW_MAX; i++) {
            if (part_crew()->one[i].kind == CR_NONE) continue;
            place(i, &qx, &qy);
            near = fminf(near, hypotf((px - qx) / 1.6f, (py - qy) / 1.4f));
        }
        near -= hypotf(x - 0.5f, y - 0.5f) * 4;  // (the middle, if it's all the same)
        if (near > best) best = near, bx = x, by = y;
    }
    arrive(kind, bx, by);
}

static bool bin_open(void) {  // somebody's being carried
    for (int k = 0; k < DRAGS; k++) {
        const Finger *f = held((FILE_ID << 24) | k);
        if (f && f->moved && s_drag[k].what == DO_MOVE) return true;
    }
    return false;
}

static void fingers(void) {
    Crew *c = part_crew();
    for (int k = 0; k < DRAGS; k++) {
        const int id = (FILE_ID << 24) | k;  // (line 0: no ID() is)
        Drag *d = &s_drag[k];
        Finger *f = held(id);
        if (!f) {
            d->what = DO_NOTHING;
            for (int g = 0; g < 3 * TILES && !f; g++)
                if (s_tile[g / TILES][g % TILES].w > 0 && (f = claim(id, s_tile[g / TILES][g % TILES]))) *d = (Drag){.what = DO_NEW, .slot = kTray[g / TILES][g % TILES], .x = f->x, .y = f->y};
            if (!f && (f = claim(id, s_field))) grab(d, f);
            continue;
        }
        d->x = f->x, d->y = f->y;
        if (d->what != DO_NEW && d->what != DO_NOTHING && c->one[d->slot].kind == CR_NONE) d->what = DO_NOTHING;  // (undone under your finger)
        switch (d->what) {
            case DO_KNOB:
                if (f->moved) {
                    const float v = d->v + (f->x - f->x0 + f->y0 - f->y) / 170, to = v < 0 ? 0 : v > 1 ? 1 : v;
                    if (to != c->one[d->slot].knob[0]) edit(), c->one[d->slot].knob[0] = to;
                } else if (f->up) s_bubble = s_bubble == d->slot ? -1 : d->slot;
                break;
            case DO_WIRE:
                if (!f->up) break;
                if (f->moved) plug(d);
                else say(d->back ? "IN: PULL A WIRE FROM HERE TO SOMEBODY'S OUT" : "OUT: PULL A WIRE FROM HERE TO SOMEBODY'S IN");
                break;
            case DO_MOVE:
                if (f->moved) {
                    float x, y;
                    unplace(f->x + d->dx, f->y + d->dy, &x, &y);
                    if (!s_editing) edit();
                    c->one[d->slot].x = x, c->one[d->slot].y = y;
                    if (f->up && in_rect(inset(s_tray, -6), f->x, f->y)) {
                        char s[64];
                        snprintf(s, sizeof(s), d->slot <= CREW_PAD ? "THE %s STAYS" : "BYE, %s", name_of(d->slot));
                        say(s);
                        if (d->slot > CREW_PAD) {
                            if (s_bubble == d->slot) s_bubble = -1;
                            burst(f->x, f->y, 8, 16);
                            crew_remove(c, d->slot);
                        }
                    }
                } else if (f->up) {
                    s_bubble = s_bubble == d->slot ? -1 : d->slot;
                    s_hop[d->slot] = 1;
                }
                break;
            case DO_PULL: {
                const int w = crew_find_wire(c, d->slot, d->port, (int)d->dx);
                if (w < 0) break;
                if (f->moved) {
                    const float v = d->v + (f->y0 - f->y) / 150, to = v < 0.03f ? 0.03f : v > 1 ? 1 : v;
                    if (to != c->wire[w].amount) edit(), c->wire[w].amount = to;
                } else if (f->up) snip(w);
                break;
            }
            case DO_STEPS: steps_paint(d->slot, f->x, f->y); break;
            case DO_NEW:
                if (!f->up) break;
                if (!f->moved) arrive_somewhere(d->slot);
                else if (in_rect(s_field, f->x, f->y)) {
                    float x, y;
                    unplace(f->x, f->y, &x, &y);
                    arrive(d->slot, x, y);
                }
                break;
            default: break;
        }
    }
}

// ------------------------------------------------------------- drawing it

static void pill(float x, float y, const char *s, uint32_t rgb, bool pointed, float k) {
    const Theme *t = ui_theme();
    const float w = pill_w() * k, h = 8.5f * k;
    for (int pass = 0; pass < 2; pass++) {
        const float e = pass ? 0 : 2.5f;
        const u32 c = opaque(pass ? rgb : t->ink);
        if (pointed) sh_quad(x - w - e * 1.6f, y, x - w + h, y - h - e, x - w + h, y + h + e, x - w - e * 1.6f, y, c),
                     sh_quad(x + w + e * 1.6f, y, x + w - h, y - h - e, x + w - h, y + h + e, x + w + e * 1.6f, y, c);
        else sh_circle(x - w + h, y, h + e, c), sh_circle(x + w - h, y, h + e, c);
        sh_rect(x - w + h, y - h - e, 2 * (w - h), 2 * (h + e), c);
    }
    text(x, y, 10 * k, opaque(ink_on(t, rgb)), CENTER, 2 * w - 7, s);
}

static void knob(float x, float y, float r, float v, uint32_t rgb) {
    const Theme *t = ui_theme();
    const u32 ink = opaque(t->ink);
    sh_circle(x, y, r + 4, ink);
    for (int i = 0; i <= 14; i++) {  // a ring of dots, lit up to where it is
        const float a = 2.356f + 4.712f * i / 14;
        sh_circle(x + cosf(a) * (r + 0.8f), y + sinf(a) * (r + 0.8f), 1.5f, i / 14.0f <= v + 0.01f ? opaque(rgb) : rgba(t->card, 0x50));
    }
    sh_circle(x, y, r - 2.5f, opaque(t->card));
    const float a = 2.356f + 4.712f * v;
    C2D_DrawLine(x + cosf(a) * r * 0.1f, y + sinf(a) * r * 0.1f, ink, x + cosf(a) * (r - 4), y + sinf(a) * (r - 4), ink, 3, 0.5f);
}

static uint32_t in_rgb(void) { return crew_hue(1); }
static uint32_t out_rgb(void) { return crew_hue(0); }
static uint32_t grey(void) { return rgb_lerp(ui_theme()->card, ui_theme()->ink, 0.45f); }

static void draw_wires(uint16_t fed) {
    const Crew *c = part_crew();
    for (int i = 0; i < c->wires; i++) {
        const CrewWire *w = &c->wire[i];
        Rope *q = rope_of(w);
        const bool idle = sound_wanted(w->from) && !((fed >> w->from) & 1u), sound = crew_carries_sound(c, fed, w->from);
        float a[2], b[2];
        out_at(w->from, w->port, &a[0], &a[1]);
        in_at(w->to, &b[0], &b[1]);
        rope_step(q->p, q->was, a, b, w->from == w->to ? 60 : idle ? 60 : 22);
        const float buzz = idle ? 0 : s_sway * (sound ? 1.5f : 2.0f + 2.5f * w->amount);
        wire_draw((const float(*)[2])q->p, ROPE, opaque(idle ? grey() : crew_rgb(c->one[w->from].kind)), wire_w(w->amount), buzz, sound ? 0.3f : 0.09f);
        for (int k = 0; k < 3 && !idle; k++) {  // which way it goes
            const float t = fmodf(g_tick * 0.005f + k / 3.0f, 1) * (ROPE - 1), u = t - floorf(t), z = 2 + wire_w(w->amount) * 0.16f;
            const int at = (int)t < ROPE - 1 ? (int)t : ROPE - 2;
            const float x = q->p[at][0] + (q->p[at + 1][0] - q->p[at][0]) * u, y = q->p[at][1] + (q->p[at + 1][1] - q->p[at][1]) * u;
            sh_circle(x, y, z + 1.3f, opaque(ui_theme()->ink));
            sh_circle(x, y, z, opaque(0xFFFFFF));
        }
    }
    for (int i = 0; i < 8; i++) {
        Loose *l = &s_loose[i];
        if (l->t <= 0) continue;
        l->t--;
        for (int k = 0; k < ROPE; k++) l->p[k][1] += 2.5f;
        rope_step(l->p, l->was, NULL, NULL, 0);
        wire_draw((const float(*)[2])l->p, ROPE, opaque(l->rgb), l->w, 0, 0);
    }
}

static const Drag *pulling(void) {
    for (int k = 0; k < DRAGS; k++)
        if (s_drag[k].what == DO_WIRE && held((FILE_ID << 24) | k)) return &s_drag[k];
    return NULL;
}

static void draw_crew(uint16_t fed) {
    const Theme *t = ui_theme();
    const Crew *c = part_crew();
    const CrewWatch *w = crew_live();
    const Drag *d = pulling();
    const float beat = 1 + 0.12f * sinf(g_tick * 0.18f);
    for (int i = 0; i < CREW_MAX; i++) {
        const CrewOne *o = &c->one[i];
        if (o->kind == CR_NONE) continue;
        float x, y, px, py;
        place(i, &x, &y);
        s_hop[i] *= 0.88f;
        const bool fits = !d || (d->back ? crew_says(c, i, d->slot) : crew_says(c, d->slot, i)) != NULL, mine = d && d->slot == i;
        const bool asleep = sound_wanted(i) && !((fed >> i) & 1u);
        crew_one(o, x, y - s_hop[i] * s_r * 0.4f, s_r, w->loud[i], w->at[i], d && !fits && !mine ? CREW_PALE : asleep ? CREW_ASLEEP : CREW_AWAKE);
        char val[24];
        text(x, y + ROW_Y + s_r * 0.44f + 12, 10, opaque(ink_on(t, crew_floor())), CENTER, s_r * 3.4f, crew_kind_name(o->kind));
        if (crew_knobs(o->kind)) knob(x, y + ROW_Y, s_r * 0.44f, o->knob[0], asleep ? grey() : crew_rgb(o->kind));
        if (crew_has_in(o->kind)) {
            in_at(i, &px, &py);
            const bool may = d && !d->back && fits;
            pill(px, py, crew_job(o->kind) == CREW_MAKES ? "BEND" : "IN", d && !may && !(mine && d->back) ? grey() : in_rgb(), false, may ? beat : 1);
        }
        for (int port = 0; port < (i == CREW_PAD ? 2 : 1) && crew_has_out(o->kind); port++) {
            out_at(i, port, &px, &py);
            const bool may = d && d->back && fits;
            pill(px, py, i == CREW_PAD ? port ? "UP" : "ACROSS" : "OUT", d && !may && !(mine && !d->back) ? grey() : out_rgb(), !crew_carries_sound(c, fed, i), may ? beat : 1);
        }
        for (int k = 0; k < DRAGS; k++)  // what a knob's at, over your finger
            if (s_drag[k].what == DO_KNOB && s_drag[k].slot == i && held((FILE_ID << 24) | k)) {
                crew_knob_value(o, 0, val, sizeof(val));
                const R tag = {x - 48, y - s_r * 1.2f - 30, 96, 24};
                flat(tag, t->card, t->ink);
                textf(tag.x + 48, tag.y + 12, 11, opaque(ink_on(t, t->card)), CENTER, 90, "%s  %s", crew_knob_name(o->kind, 0), val);
            }
    }
    for (int k = 0; k < DRAGS; k++) {  // what's in your hand
        Drag *q = &s_drag[k];
        if (!held((FILE_ID << 24) | k)) continue;
        if (q->what == DO_WIRE) {
            float a[2], b[2] = {q->x, q->y};
            if (q->back) in_at(q->slot, &a[0], &a[1]);
            else out_at(q->slot, q->port, &a[0], &a[1]);
            rope_step(q->p, q->was, a, b, 20);
            const u32 rgb = opaque(q->back ? in_rgb() : crew_rgb(c->one[q->slot].kind));
            wire_draw((const float(*)[2])q->p, ROPE, rgb, wire_w(0.5f), 0, 0);
            sh_circle(b[0], b[1], 10, opaque(t->ink));
            sh_circle(b[0], b[1], 7, rgb);
        }
        if (q->what == DO_PULL) {
            const int wire = crew_find_wire(c, q->slot, q->port, (int)q->dx);
            if (wire < 0) continue;
            const R tag = {q->x - 30, q->y - 52, 60, 24};
            flat(tag, t->card, t->ink);
            textf(tag.x + 30, tag.y + 12, 12, opaque(ink_on(t, t->card)), CENTER, 54, "%d%%", (int)lrintf(c->wire[wire].amount * 100));
        }
    }
}

static void draw_tray(void) {
    static const char *const kName[3] = {"MAKE SOUND", "CHANGE IT", "MOVE THINGS"};
    const Theme *t = ui_theme();
    const bool bin = bin_open();
    for (int g = 0; g < 3; g++) {
        int n = 0;
        while (n < TILES && kTray[g][n]) n++;
        R all = row(s_tray, 3, g, 4);
        if (!g_phone.wide) {  // side by side: as wide as they have tiles
            const float one = (s_tray.w - 16) / 10;
            all = (R){s_tray.x + one * (g ? g * 3 + 1 : 0) + 8 * g, s_tray.y, one * n, s_tray.h};
        }
        const R p = panel(all, bin ? NULL : kName[g]);
        for (int k = 0; k < TILES; k++) {
            s_tile[g][k] = bin || k >= n ? (R){0} : col(p, n, k, n > 3 ? 3 : 4);
            if (bin || k >= n) continue;
            const R c = s_tile[g][k];
            const int kind = kTray[g][k];
            bool down = false;
            for (int q = 0; q < DRAGS; q++) down |= s_drag[q].what == DO_NEW && s_drag[q].slot == kind && held((FILE_ID << 24) | q);
            card(c, t->card, down);
            CrewOne o = {.kind = (uint8_t)kind, .knob = {0.5f}, .step = {255, 0, 150, 0, 255, 80, 200, 0}};
            const float r = fminf(c.w * (kind == CR_STEPPER ? 0.2f : kind == CR_MORPH ? 0.26f : 0.3f), (c.h - 18) * 0.31f);
            crew_one(&o, c.x + c.w / 2 - 1.5f, c.y + (c.h - 14) / 2, r, 0, 0, CREW_AWAKE);
            text(c.x + c.w / 2 - 1.5f, c.y + c.h - 11, c.w < 42 ? 7.2f : 8.5f, opaque(ink_on(t, t->card)), CENTER, c.w - 6, crew_kind_name(kind));
        }
    }
    if (!bin) return;
    card(s_tray, hue(0), false);
    const float x = s_tray.x + s_tray.w / 2, y = s_tray.y + s_tray.h / 2;
    const u32 ink = opaque(ink_on(t, hue(0)));
    sh_rect(x - 13, y - 18, 26, 4, ink), sh_rect(x - 4, y - 22, 8, 4, ink), sh_rect(x - 11, y - 12, 22, 22, ink);
    text(x, y + 22, 12, ink, CENTER, s_tray.w - 10, "DROP IT IN THE BIN");
}

// ------------------------------------------------------------- the bubble

// Everything the creature has: its flavours and its knobs.
static float bubble_h(const CrewOne *o) {
    float h = 34 + 12;
    if (crew_flavours(o->kind)) h += 40;
    if (crew_can_lock(o->kind)) h += 40;
    if (o->kind == CR_PUFF) h += 128;
    if (o->kind == CR_PAD) h += 130;
    return h + crew_knobs(o->kind) * 40;
}
static void bubble(void) {
    const Theme *t = ui_theme();
    if (s_bubble < 0) return;
    CrewOne *o = &part_crew()->one[s_bubble];
    if (o->kind == CR_NONE) {
        s_bubble = -1;
        return;
    }
    float x, y;
    place(s_bubble, &x, &y);
    const R all = {s_field.x, s_field.y, s_field.w, g_phone.wide ? s_field.h : s_tray.y + s_tray.h - s_field.y};
    const float w = fminf(300, all.w - 12), h = fminf(bubble_h(o), all.h);
    const float above = y - s_r * 1.25f - 10, below = y + s_r * 2.6f + 8;
    R b = {x - w / 2, below, w, h};
    const float side = s_r * 2.1f;
    if (below + h > all.y + all.h && above - h >= all.y) b.y = above - h;
    else if (below + h > all.y + all.h) {  // no room over or under it: beside it if there is, else wherever
        b.y = y - h / 2;
        if (x + side + w <= all.x + all.w) b.x = x + side;
        else if (x - side - w >= all.x) b.x = x - side - w;
        else b.y = y > all.y + all.h / 2 ? all.y : all.y + all.h - h;
    }
    b.x = fmaxf(all.x + 4, fminf(b.x, all.x + all.w - w - 4));
    b.y = fmaxf(all.y, fminf(b.y, all.y + all.h - h));
    s_bubble_r = b;
    const uint32_t face = crew_rgb(o->kind), back = rgb_lerp(t->bg_a, t->bg_b, 0.5f);
    sh_card(b.x, b.y, b.w, b.h, opaque(back), opaque(t->ink), 5);
    R in = inset(b, 6);
    R head = cut_top(&in, 34, 6);
    if (icon_button(ID(0), cut_right(&head, 40, 6), hue(0), ACT, IC_CLOSE)) {
        s_bubble = -1;
        return;
    }
    text(head.x + 6, head.y + head.h / 2, 16, opaque(t->on_bg), LEFT, head.w - 60, crew_kind_name(o->kind));
    if (crew_can_lock(o->kind)) {
        if (button(ID(1), cut_top(&in, 34, 6), face, o->lock, o->lock ? "KEEPS THE SONG'S TIME" : "KEEP THE SONG'S TIME")) edit(), o->lock = !o->lock;
    }
    const int nf = crew_flavours(o->kind);
    if (nf) {
        const R a = cut_top(&in, 34, 6);
        for (int k = 0; k < nf; k++)
            if (button(ID(10 + k), col(a, nf, k, 4), face, o->flavour == k, crew_flavour_name(o->kind, k)) && o->flavour != k) {
                edit();
                o->flavour = (uint8_t)k;
                s_hop[s_bubble] = 1;
            }
    }
    if (o->kind == CR_PUFF) {
        float v[4] = {o->knob[PUFF_ATTACK], o->knob[PUFF_DECAY], o->knob[PUFF_SUSTAIN], o->knob[PUFF_RELEASE]};
        if (env_shape(ID(20), cut_top(&in, 122, 6), face, v)) {
            edit();
            o->knob[PUFF_ATTACK] = v[0], o->knob[PUFF_DECAY] = v[1], o->knob[PUFF_SUSTAIN] = v[2], o->knob[PUFF_RELEASE] = v[3];
        }
    }
    if (o->kind == CR_PAD) {  // try it
        const R a = cut_top(&in, 124, 6);
        float px = g_app.macro[0], py = g_app.macro[1];
        if (xy_pad(ID(21), a, &px, &py, NULL)) set_macro(0, px), set_macro(1, py);
        card(a, rgb_lerp(t->card, face, 0.2f), false);
        const R q = inset(a, 8);
        sh_rect(q.x + px * q.w - 0.75f, a.y + 2, 1.5f, a.h - 7, rgba(t->ink, 0x70));
        sh_rect(a.x + 2, q.y + (1 - py) * q.h - 0.75f, a.w - 7, 1.5f, rgba(t->ink, 0x70));
        char s[32];
        const u32 ink = opaque(ink_on(t, t->card));
        crew_pad_label(part_crew(), 0, s, sizeof(s));
        textf(a.x + a.w - 12, a.y + a.h - 16, 11, ink, RIGHT, a.w * 0.7f, "ACROSS: %s", s);
        crew_pad_label(part_crew(), 1, s, sizeof(s));
        textf(a.x + 9, a.y + 12, 11, ink, LEFT, a.w * 0.7f, "UP: %s", s);
        sh_circle(q.x + px * q.w, q.y + (1 - py) * q.h, 11, opaque(t->ink));
        sh_circle(q.x + px * q.w, q.y + (1 - py) * q.h, 8, opaque(hue(0)));
    }
    static const uint8_t kPuff[4] = {PUFF_ATTACK, PUFF_DECAY, PUFF_SUSTAIN, PUFF_RELEASE};  // (in the order they happen)
    for (int i = 0; i < crew_knobs(o->kind); i++) {
        const int k = o->kind == CR_PUFF ? kPuff[i] : i;
        char val[24];
        crew_knob_value(o, k, val, sizeof(val));
        float v = o->knob[k];
        const R a = cut_top(&in, 34, 6);
        const char *name = crew_knob_name(o->kind, k);
        const bool mid = !strcmp(name, "TUNE");
        if ((mid ? slider_mid(ID(30 + k), a, face, &v, name, val) : slider(ID(30 + k), a, face, &v, name, val)) && v != o->knob[k]) edit(), o->knob[k] = v;
    }
    claim(ID(0), b);  // (a tap between them isn't for what's behind)
}

// --------------------------------------------------------------- the page

static void top_row(R r) {
    const Theme *t = ui_theme();
    if (icon_button(ID(0), cut_left(&r, 46, GAP), hue(0), ACT, IC_LEFT)) studio_close();
    const bool playing = g_app.seq.playing;
    if (icon_button_now(ID(1), cut_left(&r, 46, GAP), hue(1), playing ? ON : ACT, playing ? IC_STOP : IC_PLAY)) start_pressed();
    if (icon_button(ID(2), cut_right(&r, 46, GAP), hue(2), ACT, IC_DICE)) {
        crew_roll();
        s_bubble = -1;
        static const char *const kWow[5] = {"WHAT HAVE WE DONE", "SCIENCE!", "SOMEBODY STOP THEM", "THAT SHOULD NOT WORK", "OOPS, MUSIC"};
        say(kWow[(g_tick / 7) % 5]);
        audition(music_degree_note(0) + 12 * g_app.octave);
    }
    if (icon_button(ID(3), cut_right(&r, 40, GAP), hue(3), crew_undo_any(true) ? ACT : OFF, IC_REDO)) crew_undo_step(true);
    if (icon_button(ID(4), cut_right(&r, 40, GAP), hue(3), crew_undo_any(false) ? ACT : OFF, IC_UNDO)) crew_undo_step(false);
    if (claim(ID(5), r)) synths_sheet();
    card(r, t->card, false);
    corner(r, hue(1));
    const u32 ink = opaque(ink_on(t, t->card));
    text(r.x + r.w / 2 - 1.5f, r.y + r.h * 0.36f, 15, ink, CENTER, r.w - 14, part_crew()->name[0] ? part_crew()->name : "MY SYNTH");
    textf(r.x + r.w / 2 - 1.5f, r.y + r.h * 0.73f, 8.5f, ink, CENTER, r.w - 20, "PART %d: TAP FOR THE LIST", g_app.part + 1);
}

void page_studio(R r) {
    const Theme *t = ui_theme();
    if (g_app.sound != sound_crew_index()) {  // (a song loaded, say)
        studio_close();
        return;
    }
    top_row(cut_top(&r, 46, GAP));
    pads_strip(&r);
    s_tray = g_phone.wide ? cut_left(&r, 178, 10) : cut_bottom(&r, 78, 8);
    s_field = s_floor = r;
    s_floor.h -= 20;
    s_r = fminf(34, fmaxf(15, fminf(r.w * 0.074f, r.h * 0.07f)));
    const uint16_t fed = crew_fed(part_crew());
    const CrewWatch *w = crew_live();
    s_sway += ((w->playing ? 1.0f : 0.0f) - s_sway) * 0.06f;
    ropes_tidy();
    sh_rect(r.x - 2, r.y - 2, r.w + 4, r.h + 4, opaque(t->ink));
    sh_rect(r.x, r.y, r.w, r.h, opaque(crew_floor()));
    clip(r);
    draw_wires(fed);
    unclip();
    draw_tray();
    draw_crew(fed);
    if (s_say_t > 0) {
        s_say_t--;
        const float tw = fminf(r.w - 12, gfx_android_text_width(s_say, 12 / 27.6f) + 20), a = fminf(1, s_say_t / 14.0f);
        const R tag = {r.x + (r.w - tw) / 2, r.y + r.h - 28 + (1 - a) * 26, tw, 22};
        flat(tag, hue(2), t->ink);
        text(tag.x + tw / 2, tag.y + 11, 12, opaque(ink_on(t, hue(2))), CENTER, tw - 10, s_say);
    }
    for (int k = 0; k < DRAGS; k++) {  // somebody new, on the way in
        const Drag *d = &s_drag[k];
        const Finger *f = held((FILE_ID << 24) | k);
        if (!f || d->what != DO_NEW || !f->moved) continue;
        CrewOne o = {.kind = (uint8_t)d->slot, .knob = {0.5f}, .step = {255, 0, 150, 0, 255, 80, 200, 0}};
        crew_one(&o, d->x, d->y, s_r, 0, 0, CREW_AWAKE);
    }
    bubble();
    fingers();  // (last: what's drawn over the field had its go first)
    if (s_changed) crew_apply();
    s_changed = false;
    bool any = false;
    for (int i = 0; i < FINGERS; i++) any |= g_fingers[i].on && !g_fingers[i].up;
    if (!any && s_editing) crew_edit_end(), s_editing = false;
}

// --------------------------------------------------------------- the list

static Scroll s_scroll;
static int s_pick = -1;
static char s_name[CREW_NAME + 1];

static void list_row(int i, R r, bool pressed) {
    const Theme *t = ui_theme();
    const bool on = i == s_pick;
    const uint32_t face = on ? hue(1) : t->card;
    if (on || pressed || (i & 1)) sh_rect(r.x, r.y, r.w, r.h, on ? opaque(face) : rgba(hue(1), pressed ? 0x80 : 0x18));
    R c = inset(r, 4);
    const R pic = cut_left(&c, c.h * 1.75f, 10);
    flat(pic, crew_floor(), t->ink);
    crew_picture(&g_app.synths[i], pic, false);
    const u32 ink = opaque(ink_on(t, face));
    text(c.x, c.y + c.h * 0.36f, 15, ink, LEFT, c.w - 8, g_app.synths[i].name);
    text(c.x, c.y + c.h * 0.74f, 10, ink, LEFT, c.w - 8, i < g_app.synth_yours ? "YOURS" : "READY-MADE");
}

static void pick_named(const char *name) {
    s_pick = -1;
    for (int i = 0; i < g_app.synth_yours; i++)
        if (!strcmp(g_app.synths[i].name, name)) s_pick = i;
}
static void list_again(void) {
    const Scroll was = s_scroll;
    const int pick = s_pick;
    synths_sheet();
    s_scroll = was;
    s_pick = pick < g_app.synth_count ? pick : -1;
}
static void keep_now(void) {
    synth_keep(s_name);
    pick_named(s_name);
    list_again();
}
static void fit(const char *name) {  // a synth's name is shorter than a song's
    snprintf(s_name, sizeof(s_name), "%s", name);
    for (size_t n = strlen(s_name); n && s_name[n - 1] == ' '; n--) s_name[n - 1] = 0;
}
static void keep_named(const char *name) {
    fit(name);
    if (!synth_named(s_name)) {
        keep_now();
        return;
    }
    char q[48];
    snprintf(q, sizeof(q), "REPLACE %s?", s_name);
    ask(q, "REPLACE", keep_now);
}
static void rename_to(const char *name) {
    fit(name);
    if (synth_rename(s_pick, s_name)) pick_named(s_name);
    list_again();
}
static void delete_now(void) {
    synth_delete(s_pick);
    s_pick = -1;
    list_again();
}
static void hear(void) {
    s_bubble = -1;
    audition(music_degree_note(0) + 12 * g_app.octave);
}

static void list_sheet(R r) {
    const Theme *t = ui_theme();
    R foot = cut_bottom(&r, 44, 6), low = cut_bottom(&r, 40, 8);
    if (button(ID(0), col(low, 3, 0, GAP), hue(4), ACT, "NEW")) crew_new(), s_pick = -1, hear();
    if (button(ID(1), col(low, 3, 1, GAP), hue(2), ACT, "SURPRISE")) crew_roll(), s_pick = -1, hear();
    const bool undo = crew_undo_any(false);
    if (button(ID(2), col(low, 3, 2, GAP), hue(3), undo ? ACT : OFF, "UNDO") && undo) crew_undo_step(false), s_pick = -1, hear();
    const bool sel = s_pick >= 0 && s_pick < g_app.synth_count, yours = sel && s_pick < g_app.synth_yours;
    if (button(ID(3), cut_left(&foot, foot.w * 0.34f, GAP), hue(3), ACT, "SAVE THIS")) {
        ask_text("NAME THE SYNTH", part_crew()->name[0] ? part_crew()->name : "MY SYNTH", keep_named);
        return;
    }
    if (button(ID(4), col(foot, 3, 0, GAP), hue(2), sel ? ACT : OFF, "COPY") && sel && synth_copy(s_pick)) s_pick = -1;
    if (button(ID(5), col(foot, 3, 1, GAP), hue(4), yours ? ACT : OFF, "RENAME") && yours) {
        ask_text("NAME THE SYNTH", g_app.synths[s_pick].name, rename_to);
        return;
    }
    if (button(ID(6), col(foot, 3, 2, GAP), hue(0), yours ? ACT : OFF, "DELETE") && yours) {
        char q[48];
        snprintf(q, sizeof(q), "DELETE %s?", g_app.synths[s_pick].name);
        ask(q, "DELETE", delete_now);
        return;
    }
    card(r, t->card, false);
    const R in = {r.x + 2, r.y + 2, r.w - 7, r.h - 7};
    const int hit = list(ID(7), in, &s_scroll, g_app.synth_count, 62, list_row);
    if (hit >= 0) {
        s_pick = hit;
        synth_use(hit);
        hear();
    }
}

void synths_sheet(void) {
    synths_open();
    s_scroll = (Scroll){0};
    s_pick = -1;
    for (int i = 0; i < g_app.synth_count && s_pick < 0; i++)
        if (!memcmp(&g_app.synths[i], part_crew(), sizeof(Crew))) s_pick = i;
    if (s_pick > 4) scroll_to(&s_scroll, s_pick, 62, 300);
    sheet_open(list_sheet, 440, 520, "MY SYNTHS");
}

// The next one in the list, from the SOUND page's arrows.
void synth_step(int d) {
    synths_open();
    int at = d > 0 ? -1 : 0;
    for (int i = 0; i < g_app.synth_count; i++)
        if (!strcmp(g_app.synths[i].name, part_crew()->name)) at = i;
    synth_use((at + d + g_app.synth_count) % g_app.synth_count);
}
