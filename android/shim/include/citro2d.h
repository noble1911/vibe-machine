// citro2d.h (Android) -- the part of citro2d (and citro3d) Vibe Machine
// draws with, on OpenGL ES 2 (gfx_gles.c). Only on the Android build's
// include path.
//
// Colours are citro2d's: 0xAABBGGRR. Depth (z) is ignored: as on the 3DS
// (no depth test), later draws cover earlier ones.
#pragma once

#include <3ds.h>

static inline u32 C2D_Color32(u8 r, u8 g, u8 b, u8 a) { return r | (g << 8) | (b << 16) | ((u32)a << 24); }

typedef struct C3D_RenderTarget {
    gfxScreen_t screen;
    gfx3dSide_t side;
} C3D_RenderTarget;

#define C3D_DEFAULT_CMDBUF_SIZE 0x40000
#define C2D_DEFAULT_MAX_OBJECTS 4096
enum { C3D_FRAME_SYNCDRAW = 1, C3D_FRAME_NONBLOCK = 2 };

static inline bool C3D_Init(size_t cmdbuf) {
    (void)cmdbuf;
    return true;
}
static inline void C3D_Fini(void) {}
static inline bool C2D_Init(size_t max_objects) {
    (void)max_objects;
    return true;
}
static inline void C2D_Fini(void) {}
static inline void C2D_Prepare(void) {}

C3D_RenderTarget *C2D_CreateScreenTarget(gfxScreen_t screen, gfx3dSide_t side);
bool C3D_FrameBegin(u8 flags);
void C3D_FrameEnd(u8 flags);
void C2D_TargetClear(C3D_RenderTarget *target, u32 color);
void C2D_SceneBegin(C3D_RenderTarget *target);

void C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 c);
// Corner colours: top left, top right, bottom left, bottom right.
void C2D_DrawRectangle(float x, float y, float z, float w, float h, u32 c0, u32 c1, u32 c2, u32 c3);
void C2D_DrawTriangle(float x0, float y0, u32 c0, float x1, float y1, u32 c1, float x2, float y2, u32 c2, float z);
void C2D_DrawLine(float x0, float y0, u32 c0, float x1, float y1, u32 c1, float thickness, float z);

// Text: the system font is a TrueType font from the device, sized like the
// 3DS's (a line is 30 units at scale 1).
enum {
    C2D_AtBaseline = BIT(0),
    C2D_WithColor = BIT(1),
    C2D_AlignLeft = 0 << 2,
    C2D_AlignRight = 1 << 2,
    C2D_AlignCenter = 2 << 2,
    C2D_AlignJustified = 3 << 2,
    C2D_WordWrap = BIT(4),
};
typedef struct C2D_TextBuf_s *C2D_TextBuf;
typedef struct {
    const char *str;  // (the caller's string: drawn before it goes away)
} C2D_Text;
C2D_TextBuf C2D_TextBufNew(size_t max_glyphs);
void C2D_TextBufDelete(C2D_TextBuf buf);
void C2D_TextBufClear(C2D_TextBuf buf);
const char *C2D_TextParse(C2D_Text *text, C2D_TextBuf buf, const char *str);
static inline void C2D_TextOptimize(const C2D_Text *text) { (void)text; }
void vm_draw_text(const C2D_Text *text, u32 flags, float x, float y, float z, float sx, float sy, u32 color);
// (citro2d takes the colour as a variadic argument after a float, which C
// leaves undefined: a fixed signature instead.)
#define C2D_DrawText(text, flags, x, y, z, sx, sy, ...) vm_draw_text(text, flags, x, y, z, sx, sy, (u32)(0xFF000000u, ##__VA_ARGS__))
