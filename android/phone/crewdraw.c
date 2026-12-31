// Wire animation and previews on the phone. Creature poses are shared.
#include <math.h>
#include "phone.h"
#include "shapes.h"


void wire_draw(const float (*pt)[2], int n, u32 c, float w, float buzz, float rate) {
    enum { SUB = 3, MOST = 64 };
    float p[MOST][2];
    int m = 0;
    for (int i = 0; i + 1 < n; i++) {
        const float dx = pt[i + 1][0] - pt[i][0], dy = pt[i + 1][1] - pt[i][1], d = fmaxf(1, sqrtf(dx * dx + dy * dy));
        for (int j = 0; j < SUB && m < MOST - 1; j++) {
            const float u = (float)j / SUB, t = (i + u) / (n - 1), o = sinf(t * 10 - g_tick * rate) * buzz * sinf(t * 3.1416f);
            p[m][0] = pt[i][0] + dx * u - dy / d * o;
            p[m++][1] = pt[i][1] + dy * u + dx / d * o;
        }
    }
    p[m][0] = pt[n - 1][0], p[m++][1] = pt[n - 1][1];
    const u32 ink = opaque(ui_theme()->ink);
    for (int pass = 0; pass < 2; pass++) {
        const u32 k = pass ? c : ink;
        const float t = pass ? w : w + 4;
        for (int i = 0; i < m; i++) {
            if (t > 3) sh_circle(p[i][0], p[i][1], t / 2, k);
            if (i) C2D_DrawLine(p[i - 1][0], p[i - 1][1], k, p[i][0], p[i][1], k, t, 0.5f);
        }
    }
}

void crew_place(R f, float r, float x, float y, float *px, float *py) {
    const float side = r * 2.0f, top = r * 1.35f, foot = r * 2.75f;
    *px = f.x + side + x * (f.w - 2 * side);
    *py = f.y + top + y * (f.h - top - foot);
}

// The whole crew, small: no knobs. Over a stage (live) it plays.
float wire_activity(const CrewWatch *w, int from) {
    if (from == CREW_PAD) return w->playing ? 0.35f : 0;
    return fminf(1, w->loud[from] * 2.5f);
}

void crew_picture(const Crew *c, R f, bool live) {
    const float r = fminf(f.w / 12, f.h / 9.5f);
    const CrewWatch *w = live ? crew_live() : NULL;
    const uint16_t fed = crew_fed(c);
    float at[CREW_MAX][2];
    Crew all = *c;
    crew_spread(&all);
    for (int i = 0; i < CREW_MAX; i++) crew_place(f, r, all.one[i].x, all.one[i].y, &at[i][0], &at[i][1]);
    for (int i = 0; i < c->wires; i++) {
        const CrewWire *q = &c->wire[i];
        const bool idle = crew_job(c->one[q->from].kind) == CREW_CHANGES && !((fed >> q->from) & 1u);
        const float x0 = at[q->from][0] + r * 0.6f, y0 = at[q->from][1] + r * 0.5f, x1 = at[q->to][0] - r * 0.6f, y1 = at[q->to][1] + r * 0.5f;
        const float sag = r * 0.8f + 0.1f * fabsf(x1 - x0);
        float pt[9][2];
        for (int k = 0; k < 9; k++) {
            const float t = k / 8.0f;
            pt[k][0] = x0 + (x1 - x0) * t;
            pt[k][1] = y0 + (y1 - y0) * t + 4 * sag * t * (1 - t);
        }
        wire_draw((const float(*)[2])pt, 9, opaque(idle ? crew_grey() : crew_rgb(c->one[q->from].kind)), fmaxf(1.2f, r * (0.1f + 0.22f * q->amount)), live && !idle ? wire_activity(w, q->from) * r * 0.14f : 0, 0.12f);
    }
    for (int i = 0; i < CREW_MAX; i++) {
        const CrewOne *o = &c->one[i];
        if (o->kind == CR_NONE) continue;
        const bool hungry = (crew_job(o->kind) == CREW_CHANGES || i == CREW_SPEAKER) && !((fed >> i) & 1u);
        crew_one(o, at[i][0], at[i][1], r, live ? w->loud[i] : 0, live ? w->at[i] : 0, hungry ? CREW_ASLEEP : CREW_AWAKE);
    }
}
