// gfx_gles.c -- citro2d's shapes and text on OpenGL ES 2, and the EGL
// surface they go to.
//
// Everything is triangles in one vertex batch (position in device pixels,
// texture coordinate, colour), drawn with one shader: untextured shapes
// sample a white corner of the font atlas, so shapes and text share a
// draw call. Each 3DS screen is a scaled rectangle of the phone's screen
// (set by platform.c), clipped with the scissor.

#include <citro2d.h>

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <android/log.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "vm_android.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "VibeMachine", __VA_ARGS__)

// ------------------------------------------------------------------- EGL

static EGLDisplay s_dpy = EGL_NO_DISPLAY;
static EGLContext s_ctx = EGL_NO_CONTEXT;
static EGLSurface s_surf = EGL_NO_SURFACE;
static EGLConfig s_cfg;
static int s_w, s_h;
static bool s_gl_ready;

static bool gl_setup(void);

static bool choose_config(void) {
    // 4x multisampling smooths the triangles' edges at phone scale; fall
    // back to none if the device has no such config.
    const EGLint msaa[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8,
                           EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_SAMPLE_BUFFERS, 1, EGL_SAMPLES, 4, EGL_NONE};
    const EGLint plain[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8,
                            EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
    EGLint n = 0;
    if (eglChooseConfig(s_dpy, msaa, &s_cfg, 1, &n) && n > 0) return true;
    return eglChooseConfig(s_dpy, plain, &s_cfg, 1, &n) && n > 0;
}

bool gfx_android_attach(ANativeWindow *win) {
    if (s_dpy == EGL_NO_DISPLAY) {
        s_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (!eglInitialize(s_dpy, NULL, NULL) || !choose_config()) {
            LOG("EGL setup failed");
            return false;
        }
    }
    if (s_ctx == EGL_NO_CONTEXT) {
        const EGLint attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
        s_ctx = eglCreateContext(s_dpy, s_cfg, EGL_NO_CONTEXT, attrs);
        if (s_ctx == EGL_NO_CONTEXT) return false;
        s_gl_ready = false;
    }
    s_surf = eglCreateWindowSurface(s_dpy, s_cfg, win, NULL);
    if (s_surf == EGL_NO_SURFACE || !eglMakeCurrent(s_dpy, s_surf, s_surf, s_ctx)) {
        LOG("EGL surface failed: %x", eglGetError());
        return false;
    }
    eglSwapInterval(s_dpy, 1);
    eglQuerySurface(s_dpy, s_surf, EGL_WIDTH, &s_w);
    eglQuerySurface(s_dpy, s_surf, EGL_HEIGHT, &s_h);
    if (!s_gl_ready) s_gl_ready = gl_setup();
    return s_gl_ready;
}

void gfx_android_detach(void) {
    if (s_surf != EGL_NO_SURFACE) {
        eglMakeCurrent(s_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, s_ctx);
        eglDestroySurface(s_dpy, s_surf);
        s_surf = EGL_NO_SURFACE;
    }
}

bool gfx_android_ready(void) { return s_surf != EGL_NO_SURFACE && s_gl_ready; }

void gfx_android_size(int *w, int *h) {
    if (s_surf != EGL_NO_SURFACE) {
        eglQuerySurface(s_dpy, s_surf, EGL_WIDTH, &s_w);
        eglQuerySurface(s_dpy, s_surf, EGL_HEIGHT, &s_h);
    }
    *w = s_w;
    *h = s_h;
}

// ------------------------------------------------------------ the font

#define ATLAS 1024
#define ATLAS_PACK_H (ATLAS - 4)  // the last rows: the white patch shapes sample
#define FONT_PX 48.0f             // baked size, in atlas pixels
#define FIRST_CHAR 32
#define NUM_CHARS 95
// The 3DS system font, which citro2d's scales are relative to: a 30-unit
// line at scale 1, glyphs sitting on a baseline 25 units down.
#define UNITS_PER_FONT_PX (30.0f / FONT_PX)
#define LINE_UNITS 30.0f
#define BASELINE_UNITS 24.0f
// Glyph size against the 3DS font (tuned against screenshots).
#define FONT_FIT 0.92f

static stbtt_packedchar s_chars[NUM_CHARS];
static float s_white_u, s_white_v;
static GLuint s_tex;

static unsigned char *read_file(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *buf = malloc((size_t)*size);
    if (buf && fread(buf, 1, (size_t)*size, f) != (size_t)*size) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    return buf;
}

static bool font_setup(void) {
    // Ours (Fredoka, round and chunky as the 3DS's is: android/assets), or the phone's.
    const char *const paths[] = {vm_romfs_path("font.ttf"), "/system/fonts/Roboto-Regular.ttf", "/system/fonts/NotoSans-Regular.ttf",
                                 "/system/fonts/DroidSans.ttf"};
    unsigned char *ttf = NULL;
    long size = 0;
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]) && !ttf; i++) {
        ttf = read_file(paths[i], &size);
        if (ttf) LOG("font: %s", paths[i]);
    }
    unsigned char *pixels = calloc(ATLAS, ATLAS);
    if (!pixels) return false;
    if (ttf) {
        stbtt_pack_context pc;
        stbtt_PackBegin(&pc, pixels, ATLAS, ATLAS_PACK_H, ATLAS, 1, NULL);
        stbtt_PackSetOversampling(&pc, 2, 2);
        stbtt_PackFontRange(&pc, ttf, 0, FONT_PX, FIRST_CHAR, NUM_CHARS, s_chars);
        stbtt_PackEnd(&pc);
        free(ttf);
    } else {
        LOG("no font: text will not show");
    }
    for (int y = ATLAS_PACK_H; y < ATLAS; y++) memset(pixels + y * ATLAS + ATLAS - 4, 0xFF, 4);
    s_white_u = (ATLAS - 2) / (float)ATLAS;
    s_white_v = (ATLAS - 2) / (float)ATLAS;
    glGenTextures(1, &s_tex);
    glBindTexture(GL_TEXTURE_2D, s_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, ATLAS, ATLAS, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(pixels);
    return true;
}

// ------------------------------------------------------------ the batch

typedef struct {
    float x, y, u, v;
    u32 c;
} Vtx;

#define MAX_VTX (3 * 16384)
static Vtx s_vtx[MAX_VTX];
static int s_n;
static GLuint s_prog;
static GLint s_u_size;

// The current transform: 3DS units -> device pixels.
static float s_ox, s_oy, s_k = 1.0f;
static float s_sx = 1, s_sy = 1, s_tx, s_ty;

// Local body transform, independent of the page zoom and hit rectangles.
void gfx_android_stretch(float x, float y, float sx, float sy) {
    s_sx = sx;
    s_sy = sy;
    s_tx = x * (1 - sx);
    s_ty = y * (1 - sy);
}
static VmScreenRect s_screens[2];

static const char *VS = "attribute vec2 a_pos; attribute vec2 a_uv; attribute vec4 a_col;\n"
                        "uniform vec2 u_size; varying vec2 v_uv; varying vec4 v_col;\n"
                        "void main() {\n"
                        "  v_uv = a_uv; v_col = a_col;\n"
                        "  gl_Position = vec4(a_pos.x / u_size.x * 2.0 - 1.0, 1.0 - a_pos.y / u_size.y * 2.0, 0.0, 1.0);\n"
                        "}\n";
static const char *FS = "precision mediump float; uniform sampler2D u_tex; varying vec2 v_uv; varying vec4 v_col;\n"
                        "void main() { gl_FragColor = vec4(v_col.rgb, v_col.a * texture2D(u_tex, v_uv).a); }\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        LOG("shader: %s", log);
    }
    return s;
}

static bool gl_setup(void) {
    s_prog = glCreateProgram();
    glAttachShader(s_prog, compile(GL_VERTEX_SHADER, VS));
    glAttachShader(s_prog, compile(GL_FRAGMENT_SHADER, FS));
    glBindAttribLocation(s_prog, 0, "a_pos");
    glBindAttribLocation(s_prog, 1, "a_uv");
    glBindAttribLocation(s_prog, 2, "a_col");
    glLinkProgram(s_prog);
    GLint ok = 0;
    glGetProgramiv(s_prog, GL_LINK_STATUS, &ok);
    if (!ok) return false;
    glUseProgram(s_prog);
    s_u_size = glGetUniformLocation(s_prog, "u_size");
    glUniform1i(glGetUniformLocation(s_prog, "u_tex"), 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    return font_setup();
}

static void flush(void) {
    if (!s_n) return;
    glUniform2f(s_u_size, (float)s_w, (float)s_h);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s_tex);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), &s_vtx[0].x);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), &s_vtx[0].u);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), &s_vtx[0].c);
    glDrawArrays(GL_TRIANGLES, 0, s_n);
    s_n = 0;
}

static inline void vtx(float x, float y, float u, float v, u32 c) {
    Vtx *p = &s_vtx[s_n++];
    p->x = s_ox + (x * s_sx + s_tx) * s_k;
    p->y = s_oy + (y * s_sy + s_ty) * s_k;
    p->u = u;
    p->v = v;
    p->c = c;
}

static inline void room(int n) {
    if (s_n + n > MAX_VTX) flush();
}

static bool s_drawing;  // inside a frame (draws outside one, with no window, are dropped)

static void tri(float x0, float y0, u32 c0, float x1, float y1, u32 c1, float x2, float y2, u32 c2) {
    if (!s_drawing) return;
    room(3);
    vtx(x0, y0, s_white_u, s_white_v, c0);
    vtx(x1, y1, s_white_u, s_white_v, c1);
    vtx(x2, y2, s_white_u, s_white_v, c2);
}

// --------------------------------------------------------- the frame

static C3D_RenderTarget s_targets[2][2];

C3D_RenderTarget *C2D_CreateScreenTarget(gfxScreen_t screen, gfx3dSide_t side) {
    C3D_RenderTarget *t = &s_targets[screen][side];
    t->screen = screen;
    t->side = side;
    return t;
}

void gfx_android_set_screens(VmScreenRect top, VmScreenRect bottom) {
    s_screens[GFX_TOP] = top;
    s_screens[GFX_BOTTOM] = bottom;
}

static void target_box(const C3D_RenderTarget *t, int *x, int *y, int *w, int *h) {
    const VmScreenRect r = s_screens[t->screen];
    const float sw = t->screen == GFX_TOP ? 400.0f : 320.0f;
    *x = (int)lroundf(r.x);
    *w = (int)lroundf(r.x + sw * r.s) - *x;
    const int top = (int)lroundf(r.y);
    *h = (int)lroundf(r.y + 240.0f * r.s) - top;
    *y = s_h - (top + *h);  // (GL counts from the bottom)
}

bool C3D_FrameBegin(u8 flags) {
    (void)flags;
    if (!gfx_android_ready()) return false;
    glViewport(0, 0, s_w, s_h);
    glDisable(GL_SCISSOR_TEST);
    const u32 bg = platform_background();
    glClearColor((bg & 0xFF) / 255.0f, ((bg >> 8) & 0xFF) / 255.0f, ((bg >> 16) & 0xFF) / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    s_n = 0;
    s_drawing = true;
    return true;
}

void C2D_TargetClear(C3D_RenderTarget *target, u32 color) {
    if (!s_drawing || target->side == GFX_RIGHT) return;
    flush();
    int x, y, w, h;
    target_box(target, &x, &y, &w, &h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, y, w, h);
    glClearColor((color & 0xFF) / 255.0f, ((color >> 8) & 0xFF) / 255.0f, ((color >> 16) & 0xFF) / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void C2D_SceneBegin(C3D_RenderTarget *target) {
    if (!s_drawing) return;
    flush();
    int x, y, w, h;
    target_box(target, &x, &y, &w, &h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, y, w, h);
    const VmScreenRect r = s_screens[target->screen];
    s_ox = r.x;
    s_oy = r.y;
    s_k = r.s;
}

void gfx_android_begin_phone(float k) {
    if (!s_drawing) return;
    flush();
    glDisable(GL_SCISSOR_TEST);
    s_ox = s_oy = 0.0f;
    s_k = k;
}

// (The vertices are already in pixels, so nothing needs flushing.)
void gfx_android_view(float x, float y, float k) {
    s_ox += x * s_k;
    s_oy += y * s_k;
    s_k *= k;
}

void gfx_android_clip(float x, float y, float w, float h) {
    if (!s_drawing) return;
    flush();
    const int x0 = (int)(x * s_k), y0 = (int)(y * s_k), x1 = (int)ceilf((x + w) * s_k), y1 = (int)ceilf((y + h) * s_k);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x0, s_h - y1, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0);  // (GL counts from the bottom)
}

void gfx_android_unclip(void) {
    if (!s_drawing) return;
    flush();
    glDisable(GL_SCISSOR_TEST);
}

void gfx_android_begin_overlay(void) {
    flush();
    glDisable(GL_SCISSOR_TEST);
    s_ox = s_oy = 0.0f;
    s_k = 1.0f;
}

// Everything in the app counts 60ths of a second by frames. Screens that
// refresh faster (90, 120 Hz) wait for the time to come round.
static void pace(void) {
    static struct timespec next;
    const long frame = 1000000000L / 60;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    const long long ahead = (next.tv_sec - now.tv_sec) * 1000000000LL + (next.tv_nsec - now.tv_nsec);
    if (ahead > 1500000 && ahead < 2 * frame) {  // (a 60 Hz screen's vsync keeps time by itself)
        const struct timespec wait = {0, (long)ahead - 1000000};
        nanosleep(&wait, NULL);
    } else if (ahead < -frame || ahead >= 2 * frame) {
        next = now;  // fell behind (or the first frame): start counting from here
    }
    next.tv_nsec += frame;
    if (next.tv_nsec >= 1000000000L) next.tv_nsec -= 1000000000L, next.tv_sec++;
}

void C3D_FrameEnd(u8 flags) {
    (void)flags;
    if (!s_drawing) return;
    flush();
    platform_draw_overlay();
    flush();
    s_drawing = false;
    eglSwapBuffers(s_dpy, s_surf);
    pace();
}

// ------------------------------------------------------------- shapes

void C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 c) {
    (void)z;
    C2D_DrawRectangle(x, y, z, w, h, c, c, c, c);
}

void C2D_DrawRectangle(float x, float y, float z, float w, float h, u32 c0, u32 c1, u32 c2, u32 c3) {
    (void)z;
    tri(x, y, c0, x + w, y, c1, x, y + h, c2);
    tri(x + w, y, c1, x + w, y + h, c3, x, y + h, c2);
}

void C2D_DrawTriangle(float x0, float y0, u32 c0, float x1, float y1, u32 c1, float x2, float y2, u32 c2, float z) {
    (void)z;
    tri(x0, y0, c0, x1, y1, c1, x2, y2, c2);
}

void C2D_DrawLine(float x0, float y0, u32 c0, float x1, float y1, u32 c1, float thickness, float z) {
    (void)z;
    float dx = x1 - x0, dy = y1 - y0;
    const float len = sqrtf(dx * dx + dy * dy);
    if (len <= 0.0f) return;
    const float k = thickness * 0.5f / len;
    const float px = -dy * k, py = dx * k;
    tri(x0 + px, y0 + py, c0, x1 + px, y1 + py, c1, x0 - px, y0 - py, c0);
    tri(x1 + px, y1 + py, c1, x1 - px, y1 - py, c1, x0 - px, y0 - py, c0);
}

// --------------------------------------------------------------- text

struct C2D_TextBuf_s {
    int unused;
};

C2D_TextBuf C2D_TextBufNew(size_t max_glyphs) {
    (void)max_glyphs;
    return calloc(1, sizeof(struct C2D_TextBuf_s));
}
void C2D_TextBufDelete(C2D_TextBuf buf) { free(buf); }
void C2D_TextBufClear(C2D_TextBuf buf) { (void)buf; }
const char *C2D_TextParse(C2D_Text *text, C2D_TextBuf buf, const char *str) {
    (void)buf;
    text->str = str;
    return str + strlen(str);
}

static float line_width(const char *s, const char *end) {
    float w = 0.0f;
    for (; s < end; s++) {
        const int ch = (unsigned char)*s;
        if (ch >= FIRST_CHAR && ch < FIRST_CHAR + NUM_CHARS) w += s_chars[ch - FIRST_CHAR].xadvance;
    }
    return w * UNITS_PER_FONT_PX * FONT_FIT;
}

float gfx_android_text_width(const char *s, float scale) { return line_width(s, s + strlen(s)) * scale; }

void vm_draw_text(const C2D_Text *text, u32 flags, float x, float y, float z, float sx, float sy, u32 color) {
    (void)z;
    if (!s_drawing) return;
    if (!(flags & C2D_WithColor)) color = C2D_Color32(0, 0, 0, 0xFF);
    const float kx = sx * UNITS_PER_FONT_PX * FONT_FIT, ky = sy * UNITS_PER_FONT_PX * FONT_FIT;
    float base = (flags & C2D_AtBaseline) ? y : y + BASELINE_UNITS * sy;
    const char *s = text->str;
    while (*s) {
        const char *end = strchr(s, '\n');
        if (!end) end = s + strlen(s);
        float pen = x;
        const u32 align = flags & (3u << 2);
        if (align == C2D_AlignRight) pen = x - line_width(s, end) * sx;
        else if (align == C2D_AlignCenter) pen = x - line_width(s, end) * sx * 0.5f;
        float fx = 0.0f, fy = 0.0f;  // the pen in font pixels
        for (const char *p = s; p < end; p++) {
            const int ch = (unsigned char)*p;
            if (ch < FIRST_CHAR || ch >= FIRST_CHAR + NUM_CHARS) continue;
            stbtt_aligned_quad q;
            stbtt_GetPackedQuad(s_chars, ATLAS, ATLAS, ch - FIRST_CHAR, &fx, &fy, &q, 0);
            if (ch == ' ') continue;
            const float x0 = pen + q.x0 * kx, x1 = pen + q.x1 * kx;
            const float y0 = base + q.y0 * ky, y1 = base + q.y1 * ky;
            room(6);
            vtx(x0, y0, q.s0, q.t0, color);
            vtx(x1, y0, q.s1, q.t0, color);
            vtx(x0, y1, q.s0, q.t1, color);
            vtx(x1, y0, q.s1, q.t0, color);
            vtx(x1, y1, q.s1, q.t1, color);
            vtx(x0, y1, q.s0, q.t1, color);
        }
        if (!*end) break;
        s = end + 1;
        base += LINE_UNITS * sy;
    }
}
