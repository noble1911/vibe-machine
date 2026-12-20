// sys.c -- libctru's clock, locks, events and threads on pthreads.

#include <3ds.h>

#include <errno.h>
#include <stdio.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

u64 svcGetSystemTick(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    // ns -> ARM11 ticks without overflow: (s * clock) + ns * clock / 1e9
    return (u64)ts.tv_sec * SYSCLOCK_ARM11 + (u64)ts.tv_nsec * SYSCLOCK_ARM11 / 1000000000ULL;
}

void svcSleepThread(s64 ns) {
    if (ns <= 0) {
        sched_yield();
        return;
    }
    struct timespec ts = {(time_t)(ns / 1000000000LL), (long)(ns % 1000000000LL)};
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
    }
}

void LightLock_Init(LightLock *l) { pthread_mutex_init(&l->m, NULL); }
void LightLock_Lock(LightLock *l) { pthread_mutex_lock(&l->m); }
void LightLock_Unlock(LightLock *l) { pthread_mutex_unlock(&l->m); }

void LightEvent_Init(LightEvent *e, ResetType type) {
    pthread_mutex_init(&e->m, NULL);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&e->c, &a);
    pthread_condattr_destroy(&a);
    e->signaled = 0;
    e->type = type;
}

void LightEvent_Signal(LightEvent *e) {
    pthread_mutex_lock(&e->m);
    if (e->type == RESET_PULSE) {
        pthread_cond_broadcast(&e->c);
    } else {
        e->signaled = 1;
        if (e->type == RESET_STICKY) pthread_cond_broadcast(&e->c);
        else pthread_cond_signal(&e->c);
    }
    pthread_mutex_unlock(&e->m);
}

void LightEvent_Wait(LightEvent *e) {
    pthread_mutex_lock(&e->m);
    while (!e->signaled) pthread_cond_wait(&e->c, &e->m);
    if (e->type == RESET_ONESHOT) e->signaled = 0;
    pthread_mutex_unlock(&e->m);
}

int LightEvent_WaitTimeout(LightEvent *e, s64 ns) {
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_sec += (time_t)(ns / 1000000000LL);
    until.tv_nsec += (long)(ns % 1000000000LL);
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&e->m);
    int rc = 0;
    while (!e->signaled && rc != ETIMEDOUT) rc = pthread_cond_timedwait(&e->c, &e->m, &until);
    const int got = e->signaled;
    if (got && e->type == RESET_ONESHOT) e->signaled = 0;
    pthread_mutex_unlock(&e->m);
    return got ? 0 : 1;
}

// ---------------------------------------------------------------- threads

#define MAIN_PRIO 0x30

struct VmThread {
    pthread_t t;
    ThreadFunc entry;
    void *arg;
    bool urgent;
};

static __thread int s_tls_marker;

static void *thread_main(void *p) {
    struct VmThread *th = p;
    // A thread the 3DS would run above the UI: Android's audio priority
    // (THREAD_PRIORITY_URGENT_AUDIO). Allowed for apps; ignored if not.
    {  // a name for the system's thread dumps (anr_report.c)
        static int s_n;
        char name[16];
        snprintf(name, sizeof(name), "vm-thread%d", __atomic_add_fetch(&s_n, 1, __ATOMIC_RELAXED));
        pthread_setname_np(pthread_self(), name);
    }
#ifndef __MSYS__  // no gettid or Android audio priority on the Windows test host
    if (th->urgent) setpriority(PRIO_PROCESS, (id_t)gettid(), -19);
#endif
    th->entry(th->arg);
    return NULL;
}

Thread threadCreate(ThreadFunc entry, void *arg, size_t stack_size, int prio, int core_id, bool detached) {
    (void)core_id;
    struct VmThread *th = calloc(1, sizeof(*th));
    if (!th) return NULL;
    th->entry = entry;
    th->arg = arg;
    th->urgent = prio < MAIN_PRIO;
    pthread_attr_t a;
    pthread_attr_init(&a);
    if (stack_size < 256 * 1024) stack_size = 256 * 1024;
    pthread_attr_setstacksize(&a, stack_size);
    if (detached) pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    const int rc = pthread_create(&th->t, &a, thread_main, th);
    pthread_attr_destroy(&a);
    if (rc != 0) {
        free(th);
        return NULL;
    }
    return th;
}

Result threadJoin(Thread t, u64 timeout_ns) {
    (void)timeout_ns;  // (only ever called to wait for good)
    if (!t) return -1;
    pthread_join(t->t, NULL);
    return 0;
}

void threadFree(Thread t) { free(t); }

void *getThreadLocalStorage(void) { return &s_tls_marker; }

Result svcGetThreadPriority(s32 *prio, Handle h) {
    (void)h;
    *prio = MAIN_PRIO;
    return 0;
}

Result svcCreateThread(Handle *h, ThreadFunc entry, u32 arg, u32 *stack_top, s32 prio, s32 core) {
    (void)entry;
    (void)arg;
    (void)stack_top;
    (void)prio;
    (void)core;
    *h = 1;  // a probe: it would only exit; nothing to run
    return 0;
}
void svcExitThread(void) { pthread_exit(NULL); }
Result svcWaitSynchronization(Handle h, s64 ns) {
    (void)h;
    (void)ns;
    return 0;
}
Result svcCloseHandle(Handle h) {
    (void)h;
    return 0;
}

static u32 s_cpu_limit = 65;
Result APT_SetAppCpuTimeLimit(u32 percent) {
    s_cpu_limit = percent;
    return 0;
}
Result APT_GetAppCpuTimeLimit(u32 *percent) {
    *percent = s_cpu_limit;
    return 0;
}

float osGet3DSliderState(void) { return 0.0f; }

u8 *gfxGetFramebuffer(gfxScreen_t screen, gfx3dSide_t side, u16 *w, u16 *h) {
    (void)screen;
    (void)side;
    if (w) *w = 0;
    if (h) *h = 0;
    return NULL;
}

SwkbdButton swkbdInputText(SwkbdState *kb, char *buf, size_t size) {
    snprintf(buf, size, "%s", kb->initial ? kb->initial : "");
    return buf[0] ? SWKBD_BUTTON_CONFIRM : SWKBD_BUTTON_LEFT;
}

// AMY's examples (never played here) call its platform's delay_ms.
void delay_ms(uint32_t ms) { svcSleepThread((s64)ms * 1000000LL); }
