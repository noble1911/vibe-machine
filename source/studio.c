// Studio controls for the classic layout. The sound, library, history and
// file format all belong to the same core as the phone editor.
#include "studio.h"
#include "core.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

Studio g_studio;
const int studio_kinds[] = {CR_WAVE,   CR_NOISE, CR_SHAPER, CR_MORPH, CR_FILTER,
                            CR_CRUNCH, CR_ECHO,  CR_WOBBLE, CR_PUFF,  CR_STEPPER};

static float unit(float v) {
    return fmaxf(0, fminf(1, v));
}
void studio_pad_pos(int x, int y, float *nx, float *ny) {
    *nx = unit((float)(x - ST_PAD_X) / ST_PAD_W);
    *ny = unit((float)(ST_PAD_Y + ST_PAD_H - y) / ST_PAD_H);
}
static bool occupied(int slot) {
    return part_crew()->one[slot].kind != CR_NONE;
}
static void board(void) {
    Studio *s = &g_studio;
    s->page = ST_GRAPH;
    s->link = -1;
    // Fit even a crowded phone patch to distinct stylus targets. Keep the
    // original fractional positions until the user actually moves a node.
    _Static_assert(CREW_MAX == 12, "the studio has a four by three grid");
    unsigned taken = 0;
    for (int i = 0; i < CREW_MAX; i++) {
        s->cell[i] = -1;
        if (!occupied(i)) continue;
        const CrewOne *o = &part_crew()->one[i];
        float best = 1e6f;
        for (int j = 0; j < CREW_MAX; j++) {
            if (taken & (1u << j)) continue;
            float dx = o->x * 3 - j % 4, dy = o->y * 2 - j / 4;
            float d = dx * dx + dy * dy;
            if (d < best) best = d, s->cell[i] = j;
        }
        taken |= 1u << s->cell[i];
    }
}

static void library(void) {
    Studio *s = &g_studio;
    synths_open();
    s->selected = -1;
    for (int i = 0; i < g_app.synth_count; ++i)
        if (!memcmp(part_crew(), &g_app.synths[i], sizeof(Crew))) {
            s->selected = i;
            break;
        }
    s->first = s->selected > 0 ? s->selected / ST_ROWS * ST_ROWS : 0;
    s->page = ST_LIST;
}

void studio_enter(bool list) {
    g_app.edit_view = g_app.kit_view = g_app.shots_view = false;
    g_studio = (Studio){.link = -1, .selected = -1};
    if (list)
        library();
    else
        board();
}

static void changed(void) {
    if (!g_studio.changed) crew_before_edit();
    g_studio.changed = true;
}

static void apply(void) {
    crew_apply();
    crew_edit_end();
}

static void wires(int index) {
    if (!part_crew()->wires) {
        notice("DRAG AN OUT TO AN IN");
        return;
    }
    g_studio.page = ST_WIRES;
    g_studio.wire = index;
    g_studio.first = index / ST_ROWS * ST_ROWS;
}

void studio_wire_points(int index, float xy[ST_LINK_POINTS][2]) {
    const CrewWire *w = &part_crew()->wire[index];
    const int a = g_studio.cell[w->from], b = g_studio.cell[w->to];
    const float x = studio_port_x(a, w->port), y = studio_port_y(a, part_crew()->one[w->from].kind, w->port);
    const float end_x = studio_port_x(b, ST_IN), end_y = studio_y(b);
    // Backward and self cables pass between rows, clear of the faces.
    const float bend = end_x <= x ? (y > 150 ? -35 : 35) : 7;
    for (int i = 0; i < ST_LINK_POINTS; i++) {
        float t = (float)i / (ST_LINK_POINTS - 1), u = 1 - t;
        float travel = t * t * (3 - 2 * t);
        xy[i][0] = x + (end_x - x) * travel + 30 * t * u * (1 - 2 * t);
        xy[i][1] = y + (end_y - y) * travel + 4 * t * u * bend;
    }
}

static int wire_at(int x, int y) {
    float best = 36, xy[ST_LINK_POINTS][2];
    int wire = -1;
    for (int k = 0; k < part_crew()->wires; k++) {
        studio_wire_points(k, xy);
        for (int j = 1; j < ST_LINK_POINTS; j++) {
            float dx = xy[j][0] - xy[j - 1][0], dy = xy[j][1] - xy[j - 1][1];
            float a = x - xy[j - 1][0], b = y - xy[j - 1][1];
            float t = unit((a * dx + b * dy) / fmaxf(0.001f, dx * dx + dy * dy));
            a -= t * dx;
            b -= t * dy;
            if (a * a + b * b < best) best = a * a + b * b, wire = k;
        }
    }
    return wire;
}

static int port_at(int x, int y, int *port) {
    for (int i = 0; i < CREW_MAX; i++) {
        int cell = g_studio.cell[i];
        if (cell < 0) continue;
        int kind = part_crew()->one[i].kind;
        for (int p = crew_has_in(kind) ? ST_IN : ST_OUT; p <= (i == CREW_PAD ? ST_UP : ST_OUT); p++) {
            if (p >= 0 && !crew_has_out(kind)) continue;
            if (abs(x - studio_port_x(cell, p)) <= 11 && abs(y - studio_port_y(cell, kind, p)) <= 10) {
                *port = p;
                return i;
            }
        }
    }
    return -1;
}

bool studio_fits(int slot, int port) {
    const Studio *s = &g_studio;
    if (s->link < 0 || (s->link == slot && s->port == port)) return true;
    if ((s->port == ST_IN) == (port == ST_IN)) return false;
    return port == ST_IN ? crew_says(part_crew(), s->link, slot) != NULL : crew_says(part_crew(), slot, s->link) != NULL;
}

static void connect_port(int slot, int port) {
    Studio *s = &g_studio;
    if (slot == s->link && port == s->port) {
        s->link = -1;
        return;
    }
    if (!studio_fits(slot, port)) {
        notice("CONNECT AN OUT TO AN IN");
        return;
    }
    int from = port == ST_IN ? s->link : slot, to = port == ST_IN ? slot : s->link;
    int way = port == ST_IN ? s->port : port;
    s->link = -1;
    Crew *c = part_crew();
    int old = crew_find_wire(c, from, way, to);
    if (old >= 0) {
        wires(old);
        return;
    }
    if (c->wires == CREW_WIRES) {
        notice("ALL 24 WIRES IN USE");
        return;
    }
    crew_before_edit();
    crew_connect(c, from, way, to, 0.6f);
    apply();
}

static int node_at(int x, int y) {
    for (int i = 0; i < CREW_MAX; ++i) {
        int cell = g_studio.cell[i];
        if (cell >= 0 && abs(x - studio_x(cell)) <= 24 && y >= studio_y(cell) - 17 && y <= studio_y(cell) + 26) return i;
    }
    return -1;
}

static void position(int i, int cell) {
    CrewOne *o = &part_crew()->one[i];
    o->x = (cell % 4) / 3.0f;
    o->y = (cell / 4) / 2.0f;
}

static void add_node(int kind) {
    Crew *c = part_crew();
    int cell = -1, echoes = 0;
    for (int i = 0; i < CREW_MAX; i++) {
        if (c->one[i].kind == CR_ECHO) echoes++;
        // Try the middle of the board before its edges.
        int candidate = (i + 5) % CREW_MAX;
        if (cell < 0 && node_at(studio_x(candidate), studio_y(candidate)) < 0) cell = candidate;
    }
    if (cell < 0) {
        notice("ALL 12 PLACES IN USE");
        return;
    }
    if (kind == CR_ECHO && echoes >= CREW_ECHOES) {
        notice("TWO ECHOES MAX");
        return;
    }
    crew_before_edit();
    int i = crew_add(c, kind, 0, 0);
    if (i >= 0) position(i, cell);
    apply();
    board();
}

static int strip(int x, int n) {
    for (int i = 0; i < n; i++)
        if (x >= studio_strip_x(i, n) - 2 && x < studio_strip_x(i + 1, n) - 2) return i;
    return n - 1;
}

static void save(bool (*ask)(char *, const char *)) {
    Studio *s = &g_studio;
    if (!ask(s->name, "Save synth as") || !*s->name) return;
    synths_open();
    if (synth_named(s->name)) {
        s->page = ST_CONFIRM;
        s->prompt = ST_REPLACE;
    } else
        synth_keep(s->name);
}

static void graph_press(int x, int y, bool (*ask)(char *, const char *)) {
    Studio *s = &g_studio;
    if (y < 28) {
        s->link = -1;
        switch (strip(x, 6)) {
            case 0:
                s->page = ST_CLOSED;
                break;
            case 1:
                s->page = ST_ADD;
                break;
            case 2:
                library();
                break;
            case 3:
                save(ask);
                break;
            case 4:
            case 5:
                crew_undo_step(strip(x, 6) == 5);
                board();
                break;
        }
    } else if (y >= 207) {
        if (s->link >= 0) {
            s->link = -1;
            return;
        }
        switch (strip(x, 4)) {
            case 0:
                crew_new();
                board();
                break;
            case 1:
                crew_roll();
                board();
                break;
            case 2:
                wires(0);
                break;
            case 3:
                s->node = CREW_PAD;
                s->page = ST_KNOBS;
                break;
        }
    } else {
        int port, i = port_at(x, y, &port);
        if (i >= 0) {
            if (s->link >= 0)
                connect_port(i, port);
            else
                s->link = i, s->port = port, s->drag = ST_LINK;
        } else if (s->link >= 0) {
            int node = node_at(x, y);
            if (node >= 0 && s->port >= 0)
                connect_port(node, ST_IN);
            else
                s->link = -1;
        } else if ((i = node_at(x, y)) >= 0) {
            s->node = i;
            s->drag = ST_BODY;
        } else if ((i = wire_at(x, y)) >= 0)
            wires(i);
    }
}

static void knob_press(int x, int y) {
    Studio *s = &g_studio;
    CrewOne *o = &part_crew()->one[s->node];
    if (y < 32) {
        if (x < 70)
            board();
        else if (x >= 238 && s->node > CREW_PAD) {
            crew_before_edit();
            crew_remove(part_crew(), s->node);
            apply();
            board();
        }
    } else if (s->node == CREW_PAD) {
        if (y >= 57 && y < 220) s->drag = ST_PARAM;
    } else if (y < 72) {
        int n = crew_flavours(o->kind);
        if (crew_can_lock(o->kind) && x >= 229) {
            crew_before_edit();
            o->lock ^= 1;
            apply();
        } else if (n) {
            int flavour = (x - 57) * n / (crew_can_lock(o->kind) ? 170 : 260);
            if (x >= 57 && flavour >= 0 && flavour < n && flavour != o->flavour) {
                crew_before_edit();
                o->flavour = flavour;
                apply();
            }
        }
    } else if (o->kind == CR_STEPPER && y >= 122 && y <= 226) {
        s->drag = ST_STEPS;
    } else {
        for (int k = 0; k < crew_knobs(o->kind); k++)
            if (y >= studio_knob_y(k) - 3 && y <= studio_knob_y(k) + 30 && x >= 74) s->drag = ST_PARAM, s->knob = k;
    }
}

static void list_press(int x, int y, bool (*ask)(char *, const char *)) {
    Studio *s = &g_studio;
    bool list = s->page == ST_LIST;
    int count = list ? g_app.synth_count : part_crew()->wires;
    if (y < 34) {
        if (x < 68)
            board();
        else if (x >= 221) {
            int next = s->first + (x >= 270 ? ST_ROWS : -ST_ROWS);
            if (next < 0 || next >= count) return;
            s->first = next;
            if (list)
                s->selected = -1;
            else
                s->wire = next;
        }
    } else if (y >= 38 && y < 198) {
        int i = s->first + (y - 38) / 32;
        if (i >= count) return;
        if (!list)
            s->wire = i;
        else {
            s->selected = i;
            synth_use(i);
        }
    } else if (y >= 202 && !list) {
        if (x < 241)
            s->drag = ST_AMOUNT;
        else {
            crew_before_edit();
            crew_cut(part_crew(), s->wire);
            apply();
            if (part_crew()->wires)
                wires(s->wire < part_crew()->wires ? s->wire : s->wire - 1);
            else
                board();
        }
    } else if (y >= 202 && list) {
        const int i = s->selected;
        switch (strip(x, 4)) {
            case 0:
                board();
                break;
            case 1:
                if (i >= 0 && synth_copy(i)) {
                    library();
                    s->first = 0;
                    notice("SYNTH COPIED");
                }
                break;
            case 2:
                if (i >= 0 && i < g_app.synth_yours && ask(s->name, "Rename synth") && synth_rename(i, s->name)) library();
                break;
            case 3:
                if (i >= 0 && i < g_app.synth_yours) {
                    snprintf(s->name, sizeof(s->name), "%.*s", CREW_NAME, g_app.synths[i].name);
                    s->prompt = ST_DELETE;
                    s->page = ST_CONFIRM;
                }
                break;
        }
    }
}

void studio_press(int x, int y, bool (*ask)(char *, const char *)) {
    Studio *s = &g_studio;
    s->start_x = s->x = x;
    s->start_y = s->y = y;
    s->drag = ST_IDLE;
    s->moved = s->changed = false;
    switch (s->page) {
        case ST_GRAPH:
            graph_press(x, y, ask);
            break;
        case ST_KNOBS:
            knob_press(x, y);
            break;
        case ST_LIST:
        case ST_WIRES:
            list_press(x, y, ask);
            break;
        case ST_ADD:
            if (y < 34 && x < 70)
                board();
            else if (y >= 40 && y < 230)
                add_node(studio_kinds[(y - 40) / 38 * 2 + (x >= 160)]);
            break;
        case ST_CONFIRM:
            if (y < 133 || y > 168 || x < 32 || x >= 288 || (x >= 155 && x < 164)) break;
            if (s->prompt == ST_DELETE) {
                if (x >= 164) synth_delete(s->selected);
                library();
            } else {
                if (x >= 164) synth_keep(s->name);
                board();
            }
            break;
        case ST_CLOSED:
            break;
    }
}

void studio_move(int x, int y) {
    Studio *s = &g_studio;
    s->x = x;
    s->y = y;
    if (abs(x - s->start_x) > 5 || abs(y - s->start_y) > 5) s->moved = true;
    if (s->drag == ST_PARAM && s->node == CREW_PAD) {
        set_macro(0, unit((float)(x - ST_BIG_X) / ST_BIG_W));
        set_macro(1, unit((float)(ST_BIG_Y + ST_BIG_H - y) / ST_BIG_H));
        return;
    }
    if (s->drag == ST_PARAM || s->drag == ST_AMOUNT) {
        float *value = s->drag == ST_PARAM ? &part_crew()->one[s->node].knob[s->knob] : &part_crew()->wire[s->wire].amount;
        float v = s->drag == ST_PARAM ? unit((x - 80) / 164.0f) : unit((x - 64) / 164.0f);
        if (s->drag == ST_PARAM && x > 254 && !s->moved) return;
        if (*value != v) {
            changed();
            *value = v;
            crew_apply();
        }
    } else if (s->drag == ST_STEPS) {
        int k = (x - 8) / 38;
        if (k < 0 || k >= CREW_STEPS) return;
        uint8_t v = (uint8_t)(unit((219 - y) / 91.0f) * 255 + 0.5f);
        uint8_t *step = &part_crew()->one[s->node].step[k];
        if (*step != v) {
            changed();
            *step = v;
            crew_apply();
        }
    }
}

void studio_lift(void) {
    Studio *s = &g_studio;
    if (s->drag == ST_LINK && s->moved) {
        int port, node = port_at(s->x, s->y, &port);
        if (node < 0) {
            node = node_at(s->x, s->y);
            port = s->port == ST_IN ? ST_OUT : ST_IN;
        }
        if (node >= 0)
            connect_port(node, port);
        else
            s->link = -1;
    } else if (s->drag == ST_BODY) {
        if (!s->moved)
            s->page = ST_KNOBS;
        else if (s->y >= 28 && s->y < 201) {
            const int cell = s->x / 80 + ((s->y - 28) / 58) * 4;
            if (cell != s->cell[s->node]) {
                crew_before_edit();
                // Save the complete layout only on explicit rearrangement.
                // Swapping cells never changes a port or a wire.
                for (int i = 0; i < CREW_MAX; ++i) {
                    if (!occupied(i)) continue;
                    position(i, i == s->node ? cell : s->cell[i] == cell ? s->cell[s->node] : s->cell[i]);
                }
                crew_edit_end();
                board();
            }
        }
    }
    if (s->changed) crew_edit_end();
    s->drag = ST_IDLE;
    s->changed = false;
}
