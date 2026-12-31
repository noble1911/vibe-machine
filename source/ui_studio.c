// Native 320x240 MY SYNTHS studio. The hardware keys still play notes
// when the whole touch screen is being used to edit a patch.
#include "studio.h"
#include "core.h"
#include "crewface.h"
#include "shapes.h"
#include "ui.h"
#include "ui_style.h"
#include <math.h>
#include <stdio.h>

static u32 solid(uint32_t c) {
    return rgba(c, 255);
}
static uint32_t card(void) {
    return ui_theme()->card;
}
static u32 ink(void) {
    return solid(ui_theme()->ink);
}
static u32 text_on(uint32_t face) {
    return solid(ink_on(ui_theme(), face));
}

static void button(int x, int y, int w, int h, uint32_t face, const char *label) {
    sh_card(x, y, w, h, solid(face), ink(), 2);
    ui_text(x + w / 2, y + (h - 13) / 2, 0.37f, text_on(face), C2D_AlignCenter, "%s", label);
}
static void strip(int i, int n, int y, uint32_t face, const char *label) {
    button(studio_strip_x(i, n), y, studio_strip_w(i, n), 24, face, label);
}
static void title(const char *name) {
    button(4, 4, 59, 24, card(), "BACK");
    ui_text(74, 7, 0.44f, text_on(crew_floor()), 0, "%s", name);
}
static void slider(int x, int y, float value, uint32_t colour) {
    sh_rect(x, y - 4, 164, 8, rgba(ui_theme()->ink, 0x66));
    sh_rect(x, y - 4, value * 164, 8, solid(colour));
    sh_circle(x + value * 164, y, 7.5f, ink());
    sh_circle(x + value * 164, y, 5.5f, solid(colour));
}
static void line(float x, float y, float ex, float ey, u32 c, float w) {
    if (fabsf(x - ex) + fabsf(y - ey) > 0.05f) C2D_DrawLine(x, y, c, ex, ey, c, w, 0.5f);
}

static void cable(int k, const CrewWatch *watch) {
    const CrewWire *wire = &part_crew()->wire[k];
    const int from = wire->from;
    u32 c = solid(crew_rgb(part_crew()->one[from].kind));
    float points[ST_LINK_POINTS][2];
    studio_wire_points(k, points);
    for (int i = 1; i < ST_LINK_POINTS; i++) {
        float *a = points[i - 1], *b = points[i];
        line(a[0], a[1], b[0], b[1], c, 1.2f + wire->amount * 2.1f);
    }
    if (watch->playing && (watch->loud[from] > 0.01f || from == CREW_PAD)) {
        int i = 1 + (g_app.frame / 2 + from) % (ST_LINK_POINTS - 2);
        sh_circle(points[i][0], points[i][1], 2.6f, solid(card()));
    }
}

static void port(int i, int p, const char *label) {
    const Studio *s = &g_studio;
    int cell = s->cell[i], kind = part_crew()->one[i].kind;
    int x = studio_port_x(cell, p), y = studio_port_y(cell, kind, p);
    bool selected = s->link == i && s->port == p;
    uint32_t c = studio_fits(i, p) ? (p == ST_IN ? card() : crew_rgb(kind)) : crew_grey();
    if (selected) sh_ring(x, y, 11, 2, solid(crew_hue(1)));
    sh_circle(x, y, 10, ink());
    sh_circle(x, y, 9, solid(c));
    ui_text(x, y - 5, 0.28f, text_on(c), C2D_AlignCenter, "%s", label);
}

static void graph(void) {
    Studio *s = &g_studio;
    const Crew *c = part_crew();
    const CrewWatch *watch = crew_live();
    uint16_t fed = crew_fed(c);
    sh_grid(0, 30, 320, 174, 10, rgba(card(), 0x12));
    for (int k = 0; k < c->wires; k++)
        cable(k, watch);
    if (s->drag == ST_LINK && s->link >= 0) {
        int a = s->cell[s->link];
        line(studio_port_x(a, s->port), studio_port_y(a, c->one[s->link].kind, s->port), s->x, s->y, solid(crew_hue(1)), 3);
    }
    for (int i = 0; i < CREW_MAX; i++) {
        const CrewOne *o = &c->one[i];
        int slot = s->cell[i], kind = o->kind;
        if (slot < 0) continue;
        int x = studio_x(slot), y = studio_y(slot);
        bool asleep = (crew_job(kind) == CREW_CHANGES || i == CREW_SPEAKER) && !(fed & (1u << i));
        uint32_t face = asleep ? crew_grey() : crew_rgb(kind);
        crew_one(o, x, y, kind == CR_STEPPER ? 9 : 12, watch->loud[i], watch->at[i], asleep ? CREW_ASLEEP : CREW_AWAKE);
        if (crew_has_in(kind)) port(i, ST_IN, crew_job(kind) == CREW_MAKES ? "B" : "IN");
        if (crew_has_out(kind)) port(i, ST_OUT, i == CREW_PAD ? "X" : "OUT");
        if (i == CREW_PAD) port(i, ST_UP, "Y");
        sh_card(x - 27, y + 14, 54, 12, solid(face), ink(), 1);
        ui_text(x, y + 14, 0.29f, text_on(face), C2D_AlignCenter, "%d %s", i + 1, crew_kind_name(kind));
    }
    if (s->drag == ST_BODY && s->moved) {
        int target = s->x / 80 + ((s->y - 28) / 58) * 4;
        if (s->y >= 28 && s->y < 201) sh_ring(studio_x(target), studio_y(target), 21, 2, solid(crew_hue(1)));
        crew_one(&c->one[s->node], s->x, s->y, 13, 0, 0, CREW_AWAKE);
    }
    strip(0, 6, 3, card(), "DONE");
    strip(1, 6, 3, crew_hue(1), "+ ADD");
    strip(2, 6, 3, crew_hue(2), "LIST");
    strip(3, 6, 3, crew_hue(3), "SAVE");
    strip(4, 6, 3, crew_undo_any(false) ? card() : crew_grey(), "UNDO");
    strip(5, 6, 3, crew_undo_any(true) ? card() : crew_grey(), "REDO");
    if (s->link >= 0) {
        button(4, 209, 310, 26, crew_hue(1),
               s->port == ST_IN ? "TAP AN OUTPUT OR CANCEL HERE" : "TAP AN INPUT OR CANCEL HERE");
    } else {
        char label[24];
        snprintf(label, sizeof(label), "WIRES %d", (int)c->wires);
        strip(0, 4, 210, card(), "NEW");
        strip(1, 4, 210, crew_hue(0), "DICE");
        strip(2, 4, 210, crew_hue(4), label);
        strip(3, 4, 210, crew_hue(3), "XY PAD");
    }
}

static void picker(void) {
    title("ADD A CREATURE");
    for (int i = 0; i < CR_KINDS - 3; i++) {
        int kind = studio_kinds[i], x = 5 + (i % 2) * 158, y = 40 + (i / 2) * 38;
        uint32_t face = card();
        sh_card(x, y, 151, 33, solid(face), ink(), 2);
        sh_rect(x + 1, y + 1, 38, 31, solid(crew_floor()));
        CrewOne o = {.kind = kind};
        crew_one(&o, x + 20, y + 16, 10, 0, 0, CREW_AWAKE);
        ui_text(x + 47, y + 2, 0.39f, text_on(face), 0, "%s", crew_kind_name(kind));
        CrewJob job = crew_job(kind);
        ui_text(x + 47, y + 17, 0.3f, text_on(face), 0, "%s",
                job == CREW_MAKES     ? "MAKE SOUND"
                : job == CREW_CHANGES ? "CHANGE IT"
                                      : "MOVE THINGS");
    }
}

static void pad(float x, float y, float w, float h) {
    const Crew *c = part_crew();
    const float cx = x + g_app.macro[0] * w, cy = y + (1 - g_app.macro[1]) * h;
    sh_grid(x, y, w, h, 12, rgba(ui_theme()->ink, 0x20));
    line(cx, y, cx, y + h, solid(crew_hue(0)), 1.5f);
    line(x, cy, x + w, cy, solid(crew_hue(2)), 1.5f);
    char label[2][24];
    for (int i = 0; i < 2; i++)
        crew_pad_label(c, i, label[i], sizeof(label[i]));
    ui_text(x + 3, y, 0.32f, text_on(card()), 0, "Y  %s", label[1]);
    ui_text(x + w - 3, y + h - 12, 0.32f, text_on(card()), C2D_AlignRight, "X  %s", label[0]);
    crew_one(&c->one[CREW_PAD], cx, cy, 9, 0, 0, CREW_AWAKE);
}

void ui_studio_pad(void) {
    ui_text(115, 32, 0.34f, text_on(card()), 0, "MY SYNTHS");
    button(191, 29, 47, 19, crew_hue(1), "EDIT");
    button(244, 29, 44, 19, crew_hue(2), "LIST");
    pad(ST_PAD_X, ST_PAD_Y, ST_PAD_W, ST_PAD_H);
}

static void knobs(void) {
    const int node = g_studio.node;
    const CrewOne *o = &part_crew()->one[node];
    int kind = o->kind;
    title(crew_kind_name(kind));
    if (node > CREW_PAD) button(239, 4, 75, 24, crew_hue(0), "REMOVE");
    if (node == CREW_PAD) {
        sh_card(6, 44, 306, 184, solid(card()), ink(), 3);
        pad(ST_BIG_X, ST_BIG_Y, ST_BIG_W, ST_BIG_H);
        return;
    }
    const CrewWatch *watch = crew_live();
    crew_one(o, 27, 51, 13, watch->loud[node], watch->at[node], CREW_AWAKE);
    int n = crew_flavours(kind), w = crew_can_lock(kind) ? 170 : 260;
    for (int k = 0; k < n; k++)
        button(57 + k * w / n, 38, w / n - 4, 27, k == o->flavour ? crew_rgb(kind) : card(), crew_flavour_name(kind, k));
    if (crew_can_lock(kind)) button(230, 38, 84, 27, o->lock ? crew_hue(3) : card(), o->lock ? "SYNC ON" : "SYNC OFF");
    for (int k = 0; k < crew_knobs(kind); k++) {
        int y = studio_knob_y(k);
        sh_card(5, y, 308, 30, solid(card()), ink(), 2);
        ui_text(10, y + 8, 0.34f, text_on(card()), 0, "%s", crew_knob_name(kind, k));
        slider(80, y + 15, o->knob[k], crew_rgb(kind));
        char v[32];
        crew_knob_value(o, k, v, sizeof(v));
        ui_text(309, y + 8, 0.34f, text_on(card()), C2D_AlignRight, "%s", v);
    }
    if (kind == CR_STEPPER) {
        for (int i = 0; i < CREW_STEPS; i++) {
            int h = (int)(91.0f * o->step[i] / 255);
            sh_card(8 + i * 38, 124, 34, 100, solid(card()), ink(), 2);
            sh_rect(10 + i * 38, 219 - h, 30, h + 2,
                    solid(watch->playing && (int)watch->at[node] == i ? crew_hue(0) : crew_rgb(kind)));
        }
    } else if (crew_knobs(kind) < 4) {
        const char *hint = kind == CR_SPEAKER                       ? "ONE NOTE MAKES THE PITCH GLIDE"
                           : crew_can_lock(kind)                    ? "SYNC FOLLOWS THE SONG TEMPO"
                           : crew_job(kind) == CREW_MAKES           ? "B IS THE BEND INPUT"
                           : ((crew_fed(part_crew()) >> node) & 1u) ? "HOLD A NOTE AND DRAG A SLIDER"
                                                                    : "WIRE A SOUND TO THE INPUT";
        ui_text(160, 204, 0.38f, text_on(crew_floor()), C2D_AlignCenter, "%s", hint);
    }
}

static void list(void) {
    Studio *s = &g_studio;
    const Crew *c = part_crew();
    bool library = s->page == ST_LIST;
    int count = library ? g_app.synth_count : c->wires;
    char header[30];
    snprintf(header, sizeof(header), "%s  %d/%d", library ? "SYNTHS" : "WIRES", 1 + s->first / ST_ROWS,
             (count + ST_ROWS - 1) / ST_ROWS);
    title(header);
    button(223, 4, 42, 24, s->first ? card() : crew_grey(), "<");
    button(270, 4, 44, 24, s->first + ST_ROWS < count ? card() : crew_grey(), ">");
    for (int r = 0; r < ST_ROWS && r + s->first < count; r++) {
        int i = r + s->first, y = studio_row_y(r);
        bool on = i == (library ? s->selected : s->wire);
        uint32_t face = on ? crew_hue(1) : card();
        sh_card(5, y, 308, 27, solid(face), ink(), on ? 0 : 2);
        if (library) {
            const Crew *item = &g_app.synths[i];
            ui_text(12, y + 6, 0.4f, text_on(face), 0, "%s", item->name);
            int x = 221;
            for (int j = 2; j < CREW_MAX && x < 294; j++) {
                if (!item->one[j].kind) continue;
                crew_one(&item->one[j], x, y + 13, 7, 0, 0, CREW_AWAKE);
                x += 22;
            }
            ui_text(203, y + 8, 0.29f, text_on(face), C2D_AlignRight, "%s", i < g_app.synth_yours ? "MINE" : "STOCK");
        } else {
            const CrewWire *w = &c->wire[i];
            int a = c->one[w->from].kind, b = c->one[w->to].kind;
            const char *from = a == CR_PAD ? (w->port ? "PAD Y" : "PAD X") : crew_kind_name(a);
            ui_text(11, y + 6, 0.36f, text_on(face), 0, "%d %s   >   %d %s", w->from + 1, from, w->to + 1,
                    crew_kind_name(b));
            ui_text(306, y + 6, 0.36f, text_on(face), C2D_AlignRight, "%d%%", (int)(100 * w->amount + 0.5f));
        }
    }
    if (library) {
        bool yours = s->selected >= 0 && s->selected < g_app.synth_yours;
        strip(0, 4, 207, crew_hue(2), "EDIT");
        strip(1, 4, 207, s->selected >= 0 ? card() : crew_grey(), "COPY");
        strip(2, 4, 207, yours ? card() : crew_grey(), "RENAME");
        strip(3, 4, 207, yours ? crew_hue(0) : crew_grey(), "DELETE");
    } else {
        sh_card(5, 205, 233, 28, solid(card()), ink(), 2);
        ui_text(10, 212, 0.32f, text_on(card()), 0, "AMOUNT");
        slider(64, 219, c->wire[s->wire].amount, crew_hue(2));
        button(246, 205, 67, 28, crew_hue(0), "CUT");
    }
}

void ui_studio(void) {
    sh_rect(0, 0, 320, 240, solid(crew_floor()));
    switch (g_studio.page) {
        case ST_GRAPH:
            graph();
            break;
        case ST_ADD:
            picker();
            break;
        case ST_KNOBS:
            knobs();
            break;
        case ST_WIRES:
        case ST_LIST:
            list();
            break;
        case ST_CONFIRM: {
            bool del = g_studio.prompt == ST_DELETE;
            sh_card(24, 59, 270, 121, solid(card()), ink(), 4);
            ui_text(160, 73, 0.42f, text_on(card()), C2D_AlignCenter, del ? "DELETE SAVED SYNTH?" : "REPLACE SAVED SYNTH?");
            ui_text(160, 99, 0.54f, text_on(card()), C2D_AlignCenter, "%s", g_studio.name);
            button(34, 134, 119, 32, crew_hue(2), "CANCEL");
            button(165, 134, 119, 32, crew_hue(0), del ? "DELETE" : "REPLACE");
            break;
        }
        case ST_CLOSED:
            break;
    }
}
