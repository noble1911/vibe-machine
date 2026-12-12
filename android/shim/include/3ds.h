// 3ds.h (Android) -- the part of libctru Vibe Machine uses, on Android.
//
// Only on the Android build's include path: source/ includes <3ds.h> and
// gets this. Locks, events and threads are pthreads; the system tick is
// the monotonic clock in ARM11 ticks (so every tick-based sum in source/
// stays as it is); ndsp is played by AAudio (ndsp_aaudio.c); hid is fed by
// the touchscreen, the on-screen pad and gamepads (platform.c).
#pragma once

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef s32 Result;
typedef u32 Handle;

#define BIT(n) (1U << (n))
#define R_FAILED(r) ((Result)(r) < 0)
#define R_SUCCEEDED(r) ((Result)(r) >= 0)
#ifndef U64_MAX
#define U64_MAX UINT64_MAX
#endif
#define SYSCLOCK_ARM11 268111856ULL
#define CUR_THREAD_HANDLE 0xFFFF8000

// ------------------------------------------------------------- the clock
u64 svcGetSystemTick(void);
void svcSleepThread(s64 ns);

// ------------------------------------------------------ locks and events
typedef struct {
    pthread_mutex_t m;
} LightLock;
void LightLock_Init(LightLock *l);
void LightLock_Lock(LightLock *l);
void LightLock_Unlock(LightLock *l);

typedef enum { RESET_ONESHOT = 0, RESET_STICKY = 1, RESET_PULSE = 2 } ResetType;
typedef struct {
    pthread_mutex_t m;
    pthread_cond_t c;
    int signaled;
    ResetType type;
} LightEvent;
void LightEvent_Init(LightEvent *e, ResetType type);
void LightEvent_Signal(LightEvent *e);
void LightEvent_Wait(LightEvent *e);
int LightEvent_WaitTimeout(LightEvent *e, s64 ns);  // 0: signalled, 1: timed out

// --------------------------------------------------------------- threads
typedef void (*ThreadFunc)(void *);
typedef struct VmThread *Thread;
// prio below the caller's (a smaller number) asks for an audio-priority thread.
Thread threadCreate(ThreadFunc entry, void *arg, size_t stack_size, int prio, int core_id, bool detached);
Result threadJoin(Thread t, u64 timeout_ns);
void threadFree(Thread t);
void *getThreadLocalStorage(void);  // unique per thread

// The engine asks the 3DS kernel which cores and priorities it may use.
// On Android every answer is yes (the system schedules the cores).
Result svcGetThreadPriority(s32 *prio, Handle h);
Result svcCreateThread(Handle *h, ThreadFunc entry, u32 arg, u32 *stack_top, s32 prio, s32 core);
void svcExitThread(void);
Result svcWaitSynchronization(Handle h, s64 ns);
Result svcCloseHandle(Handle h);
Result APT_SetAppCpuTimeLimit(u32 percent);
Result APT_GetAppCpuTimeLimit(u32 *percent);

// ---------------------------------------------------------------- memory
static inline void *linearAlloc(size_t n) { return malloc(n); }
static inline void linearFree(void *p) { free(p); }
static inline Result DSP_FlushDataCache(const void *p, u32 n) {
    (void)p;
    (void)n;
    return 0;
}

// ------------------------------------------------------------ app, romfs
bool aptMainLoop(void);  // pumps Android's events; false when the app must close
static inline Result romfsInit(void) { return 0; }
float osGet3DSliderState(void);  // always 0: one eye

// ------------------------------------------------------------------- hid
enum {
    KEY_A = BIT(0),
    KEY_B = BIT(1),
    KEY_SELECT = BIT(2),
    KEY_START = BIT(3),
    KEY_DRIGHT = BIT(4),
    KEY_DLEFT = BIT(5),
    KEY_DUP = BIT(6),
    KEY_DDOWN = BIT(7),
    KEY_R = BIT(8),
    KEY_L = BIT(9),
    KEY_X = BIT(10),
    KEY_Y = BIT(11),
    KEY_ZL = BIT(14),
    KEY_ZR = BIT(15),
    KEY_TOUCH = BIT(20),
    KEY_CSTICK_RIGHT = BIT(24),
    KEY_CSTICK_LEFT = BIT(25),
    KEY_CSTICK_UP = BIT(26),
    KEY_CSTICK_DOWN = BIT(27),
    KEY_CPAD_RIGHT = BIT(28),
    KEY_CPAD_LEFT = BIT(29),
    KEY_CPAD_UP = BIT(30),
    KEY_CPAD_DOWN = BIT(31),
    KEY_UP = KEY_DUP | KEY_CPAD_UP,
    KEY_DOWN = KEY_DDOWN | KEY_CPAD_DOWN,
    KEY_LEFT = KEY_DLEFT | KEY_CPAD_LEFT,
    KEY_RIGHT = KEY_DRIGHT | KEY_CPAD_RIGHT,
};
typedef struct {
    u16 px, py;
} touchPosition;
typedef struct {
    s16 dx, dy;
} circlePosition;
void hidScanInput(void);
u32 hidKeysDown(void);
u32 hidKeysHeld(void);
u32 hidKeysUp(void);
u32 hidKeysDownRepeat(void);
void hidTouchRead(touchPosition *tp);
void hidCircleRead(circlePosition *cp);
void hidSetRepeatParameters(u32 delay, u32 interval);

// ------------------------------------------------------------------- gfx
typedef enum { GFX_TOP = 0, GFX_BOTTOM = 1 } gfxScreen_t;
typedef enum { GFX_LEFT = 0, GFX_RIGHT = 1 } gfx3dSide_t;
static inline void gfxInitDefault(void) {}
static inline void gfxSet3D(bool on) { (void)on; }
static inline void gfxExit(void) {}
u8 *gfxGetFramebuffer(gfxScreen_t screen, gfx3dSide_t side, u16 *w, u16 *h);

// ------------------------------------------------------------------ ndsp
typedef enum { NDSP_OUTPUT_MONO = 0, NDSP_OUTPUT_STEREO = 1, NDSP_OUTPUT_SURROUND = 2 } ndspOutputMode;
typedef enum { NDSP_INTERP_POLYPHASE = 0, NDSP_INTERP_LINEAR = 1, NDSP_INTERP_NONE = 2 } ndspInterpType;
enum { NDSP_FORMAT_STEREO_PCM16 = 0x0A };
enum { NDSP_WBUF_FREE = 0, NDSP_WBUF_QUEUED = 1, NDSP_WBUF_PLAYING = 2, NDSP_WBUF_DONE = 3 };
typedef struct ndspWaveBuf ndspWaveBuf;
struct ndspWaveBuf {
    union {
        s8 *data_pcm8;
        s16 *data_pcm16;
        u8 *data_adpcm;
        void *data_vaddr;
    };
    u32 nsamples;
    void *adpcm_data;
    u32 offset;
    bool looping;
    volatile u8 status;
    u16 sequence_id;
    ndspWaveBuf *next;
};
typedef void (*ndspCallback)(void *data);
Result ndspInit(void);
void ndspExit(void);
void ndspSetOutputMode(ndspOutputMode mode);
void ndspSetCallback(ndspCallback cb, void *data);
void ndspChnReset(int id);
void ndspChnSetInterp(int id, ndspInterpType type);
void ndspChnSetRate(int id, float rate);
void ndspChnSetFormat(int id, u16 format);
void ndspChnSetMix(int id, float mix[12]);
void ndspChnWaveBufAdd(int id, ndspWaveBuf *buf);
u32 ndspChnGetSamplePos(int id);

// ------------------------------------------------------- Android extras
// Where the app's read-only files (the 3DS romfs) were unpacked.
const char *vm_romfs_path(const char *name);
// True once after the app goes into the background: save now.
bool vm_android_save_requested(void);
// Copy new mixdowns to the phone's Music folder, in the background; what came
// of it is a message to show, once (false: none).
void vm_android_share_mixes(void);
bool vm_android_mixes_message(char *out, size_t n);

// ----------------------------------------------------------------- swkbd
// The 3DS's keyboard applet names songs. Not yet on Android: the name the
// app suggests is taken as typed (an Android text field comes later).
typedef enum { SWKBD_TYPE_NORMAL = 0 } SwkbdType;
typedef enum { SWKBD_NOTEMPTY_NOTBLANK = 3 } SwkbdValidInput;
typedef enum { SWKBD_BUTTON_LEFT = 0, SWKBD_BUTTON_CONFIRM = 2, SWKBD_BUTTON_NONE = -1 } SwkbdButton;
typedef struct {
    const char *initial;
} SwkbdState;
static inline void swkbdInit(SwkbdState *kb, SwkbdType type, int buttons, int max_len) {
    (void)type;
    (void)buttons;
    (void)max_len;
    kb->initial = "";
}
static inline void swkbdSetHintText(SwkbdState *kb, const char *hint) {
    (void)kb;
    (void)hint;
}
static inline void swkbdSetInitialText(SwkbdState *kb, const char *text) { kb->initial = text; }
static inline void swkbdSetValidation(SwkbdState *kb, SwkbdValidInput v, u32 filter, u32 max_digits) {
    (void)kb;
    (void)v;
    (void)filter;
    (void)max_digits;
}
SwkbdButton swkbdInputText(SwkbdState *kb, char *buf, size_t size);
