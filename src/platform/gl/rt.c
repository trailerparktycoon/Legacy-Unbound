/* GDL_RENDER_THREAD=1: the GL work on a thread of its own (docs/render-thread.md).
 *
 * The game and the D3D layer run on the main thread as before. Where the GL
 * backend (gl_d3d.c) would call GL, it posts a command here instead: a
 * function and a copy of everything it needs. The render thread holds the GL
 * context and runs the commands in order. Nothing it runs reads the game's
 * memory: submits and uploads carry copies (gl_d3d.c); a resource's release
 * waits for the queue to empty (gdl_rt_sync).
 *
 * The render thread holds the context only while engaged: from a frame end
 * on (gdl_rt_engage). Code that uses GL itself outside the backend first
 * calls gdl_rt_release, which waits for the queue to empty and gives the
 * context back to the main thread; the next frame end engages it again.
 *
 * One frame in flight: gdl_rt_frame posts a frame's end (present and swap)
 * and first waits until the frame before has been shown.
 *
 * At the end (gdl_rt_stop) the queue drains, the context comes back and the
 * thread is joined, before exit runs any exit handler: main.c's __wrap_exit
 * (the Switch, Linux, Android), the frame limit's and a closed window's
 * stops (entry.c, platform.c) and gdl_platform_shutdown. The exit handler
 * here is too late to be the first: exit runs handlers newest first, and
 * mesa registers its own on first use, on the render thread after it started.
 * Mesa's format table goes in one (format_array_format_table_destroy, freed
 * and left pointed at), and an upload still queued or running then crashed
 * in _mesa_TexImage2D at the Switch's exit. On the Switch a thread also
 * mustn't outlive the NRO.
 *
 * GDL_RT_EXIT_CHECK=1 checks that on any platform: an exit handler
 * registered as mesa's is, at the render thread's first command, and a
 * command run after it aborts. */
#include "gdl_rt.h"

#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __SWITCH__
#include <switch.h>
#endif

/* The queue: a byte ring of messages, each a header and its payload. One
 * producer (the main thread) and one consumer (the render thread); head and
 * tail are atomics, so a post takes no lock. The consumer is woken only when
 * it sleeps on an empty ring, and a waiting producer only when it says it
 * waits (R.waiting). */
#define RING_BYTES (64u << 20)
#define ALIGN 16u

typedef struct Msg {
    GdlRtFn fn;
    uint32_t size;  /* the whole message, header included, ALIGN-rounded */
    uint32_t wrap;  /* 1: skip to the ring's start */
    void *wait;     /* a call: the caller waits for this to be cleared */
    uint32_t magic, pad;
} Msg;
#define MAGIC 0x52544D47u

#define HDR (((uint32_t)sizeof(Msg) + ALIGN - 1) & ~(ALIGN - 1))

static struct {
    int want, engaged, started, stopped;
    SDL_Thread *thread;
    SDL_threadID tid, ptid; /* the render thread's, the producer's */
    int current; /* the render thread's own: it holds the context */
    SDL_Window *win;
    SDL_GLContext ctx;
    SDL_mutex *mu;
    SDL_cond *cv;        /* the consumer sleeps on it */
    SDL_cond *done_cv;   /* the producer waits on it */
    SDL_atomic_t head, tail, sleeping, waiting, busy, quit;
    uint8_t *ring;
    SDL_atomic_t frames_done;
    /* The producer's own: its head, what it last published, the tail as
     * last read. A post publishes only every PUBLISH bytes (and before any
     * wait), so it costs no atomic operation most of the time. */
    uint32_t ph, pub, tcache;
    int frames_posted;
    uint64_t t_wait_frame, t_wait_space, t_sync, n_sync, t_call; /* the main thread's waits (ticks) */
    uint64_t t_busy; /* the render thread's time in commands (ticks) */
    uint64_t t_command; /* when its command began */
    int exit_check;             /* GDL_RT_EXIT_CHECK=1 */
    volatile int exit_began;    /* its exit handler ran */
} R;

/* GDL_RT_STATS=1: the render thread's time by command, every 300 frames,
 * as offsets from gdl_rt_post (look them up in the ELF's symbols). */
#define FN_SLOTS 24
static struct {
    int on;
    GdlRtFn fn[FN_SLOTS];
    uint64_t ticks[FN_SLOTS], n[FN_SLOTS];
    uint64_t t_sleep;
} FS = {-1};

/* The calling thread's CPU time in us (the Switch; 0 elsewhere): what a
 * command did, not counting waits inside GL for a buffer or the GPU. */
static uint64_t cpu_us(void)
{
#ifdef __SWITCH__
    u64 t = 0;
    if (R_FAILED(svcGetInfo(&t, InfoType_ThreadTickCount, CUR_THREAD_HANDLE, TickCountInfo_Total)))
        return 0;
    return armTicksToNs(t) / 1000;
#else
    return 0;
#endif
}

static uint64_t fs_cpu[FN_SLOTS];
static GdlRtFn fs_skip; /* the draws' command (gdl_rt_stats_skip) */

void gdl_rt_stats_skip(GdlRtFn fn)
{
    fs_skip = fn;
}
static uint64_t fs_cpu_all;

static void fs_add(GdlRtFn fn, uint64_t ticks, uint64_t cpu)
{
    int i;
    for (i = 0; i < FN_SLOTS; i++) {
        if (FS.fn[i] == fn || !FS.fn[i]) {
            FS.fn[i] = fn;
            FS.ticks[i] += ticks;
            fs_cpu[i] += cpu;
            FS.n[i]++;
            return;
        }
    }
}

static uint32_t head(void)
{
    return (uint32_t)SDL_AtomicGet(&R.head);
}

static uint32_t tail(void)
{
    return (uint32_t)SDL_AtomicGet(&R.tail);
}

int gdl_rt_wanted(void)
{
    static int w = -1;
    if (w < 0) {
        const char *e = gdl_setting_or_default("GDL_RENDER_THREAD"); /* on by default on the Switch */
        w = e && e[0] == '1';
    }
    return w && !R.stopped; /* not again once stopped (gdl_rt_stop) */
}

int gdl_rt_engaged(void)
{
    return R.engaged;
}

int gdl_rt_here(void)
{
    return R.started && SDL_ThreadID() == R.tid;
}

/* The producer posts only while engaged and not on the render thread. */
int gdl_rt_posting(void)
{
    return R.engaged && SDL_ThreadID() != R.tid;
}

#define PUBLISH (32u << 10)

static void wake_consumer(void);

/* The producer: what it has written, to the render thread. */
static void publish(void)
{
    if (R.ph != R.pub) {
        SDL_MemoryBarrierRelease(); /* the messages first: GCC's SDL_AtomicSet (the Switch) is only an acquire */
        SDL_AtomicSet(&R.head, (int)R.ph);
        R.pub = R.ph;
        wake_consumer();
    }
}

/* The producer: waits on done_cv until pred() holds. */
static void wait_for(int (*pred)(void *), void *arg, uint64_t *ticks)
{
    uint64_t t0;
    if (R.started && SDL_ThreadID() != R.tid)
        publish();
    if (pred(arg))
        return;
    t0 = SDL_GetPerformanceCounter();
    SDL_LockMutex(R.mu);
    SDL_AtomicAdd(&R.waiting, 1);
    while (!pred(arg))
        SDL_CondWait(R.done_cv, R.mu);
    SDL_AtomicAdd(&R.waiting, -1);
    SDL_UnlockMutex(R.mu);
    if (ticks)
        *ticks += SDL_GetPerformanceCounter() - t0;
}

static void wake_producer(void)
{
    if (SDL_AtomicGet(&R.waiting)) {
        SDL_LockMutex(R.mu);
        SDL_CondBroadcast(R.done_cv);
        SDL_UnlockMutex(R.mu);
    }
}

static void wake_consumer(void)
{
    if (SDL_AtomicGet(&R.sleeping)) {
        SDL_LockMutex(R.mu);
        SDL_CondSignal(R.cv);
        SDL_UnlockMutex(R.mu);
    }
}

static void exit_began(void)
{
    R.exit_began = 1;
}

static int helper_core = -1;

int gdl_interp_helper_core(void)
{
    return helper_core;
}

static int render_main(void *arg)
{
    (void)arg;
#ifdef __SWITCH__
    /* A core of its own: the main thread's is its default. */
    {
        int core = svcGetCurrentProcessorNumber();
        int want = core == 2 ? 1 : 2;
        svcSetThreadCoreMask(CUR_THREAD_HANDLE, want, 1u << want);
        if (core >= 0 && core <= 2)
            helper_core = 3 - core - want;
    }
#endif
    /* Its own id, before anything asks gdl_rt_here: SDL_GetThreadID on the
     * creator's side can be 0 until the thread has started. */
    SDL_LockMutex(R.mu);
    R.tid = SDL_ThreadID();
    SDL_CondBroadcast(R.done_cv);
    SDL_UnlockMutex(R.mu);
    for (;;) {
        Msg *m;
        uint32_t at, t = tail();
        /* Stopped (gdl_rt_stop): by the producer once the queue is empty;
         * from another thread, what is left is dropped, with the GL about
         * to go. */
        if (SDL_AtomicGet(&R.quit)) {
            if (R.current)
                SDL_GL_MakeCurrent(R.win, NULL);
            R.current = 0;
            break;
        }
        if (head() == t) {
            uint64_t s0 = SDL_GetPerformanceCounter();
            SDL_AtomicSet(&R.sleeping, 1);
            SDL_LockMutex(R.mu);
            while (head() == t && !SDL_AtomicGet(&R.quit))
                SDL_CondWait(R.cv, R.mu);
            SDL_UnlockMutex(R.mu);
            SDL_AtomicSet(&R.sleeping, 0);
            FS.t_sleep += SDL_GetPerformanceCounter() - s0;
            continue;
        }
        at = t % RING_BYTES;
        m = (Msg *)(R.ring + at);
        if (m->wrap) {
            SDL_AtomicSet(&R.tail, (int)(t + (RING_BYTES - at)));
            wake_producer();
            continue;
        }
        if (m->magic != MAGIC) {
            fprintf(stderr, "gdl: render thread: a bad message at %u (head %u)\n", at, head());
            fflush(stderr);
            abort();
        }
        if (R.exit_check == 1) {
            R.exit_check = 2;
            atexit(exit_began); /* where mesa's are: after this thread's own */
        } else if (R.exit_check && R.exit_began) {
            fprintf(stderr, "gdl: render thread: a command ran after the exit handlers began\n");
            fflush(stderr);
            abort();
        }
        SDL_AtomicSet(&R.busy, 1);
        {
            uint64_t t0 = SDL_GetPerformanceCounter(), dt, c0 = 0, c1;
            /* CPU time per command but the draws (a call each is too many). */
            int timed = FS.on > 0 && m->fn != fs_skip;
            if (timed)
                c0 = cpu_us();
            R.t_command = t0;
            m->fn(R.ring + at + HDR);
            dt = SDL_GetPerformanceCounter() - t0;
            R.t_busy += dt;
            if (FS.on > 0) {
                c1 = timed ? cpu_us() : 0;
                fs_add(m->fn, dt, timed ? c1 - c0 : 0);
                if (timed) {
                    static uint64_t last;
                    if (last)
                        fs_cpu_all += c1 - last;
                    last = c1;
                }
            }
        }
        SDL_MemoryBarrierRelease(); /* what the command did, before the word that it is done */
        if (m->wait)
            SDL_AtomicSet((SDL_atomic_t *)m->wait, 0);
        SDL_AtomicSet(&R.busy, 0);
        SDL_AtomicSet(&R.tail, (int)(t + m->size));
        wake_producer();
    }
    return 0;
}

typedef struct Need {
    uint32_t bytes;
} Need;

static int has_room(void *p)
{
    R.tcache = tail();
    return RING_BYTES - (R.ph - R.tcache) >= ((Need *)p)->bytes;
}

static void room(uint32_t bytes)
{
    Need q;
    if (RING_BYTES - (R.ph - R.tcache) >= bytes)
        return;
    q.bytes = bytes;
    wait_for(has_room, &q, &R.t_wait_space);
}

/* Room for a message of n payload bytes; returns the payload. The caller
 * fills it and calls commit. */
static uint8_t *reserve(uint32_t n, uint32_t *size)
{
    uint32_t need = HDR + ((n + ALIGN - 1) & ~(ALIGN - 1)), at;

    if (need > RING_BYTES / 2) {
        fprintf(stderr, "gdl: render thread: a %u-byte command doesn't fit\n", (unsigned)need);
        abort();
    }
    *size = need;
    at = R.ph % RING_BYTES;
    if (at + need > RING_BYTES) {
        /* Not enough before the end: a wrap marker, then from the start. */
        room(RING_BYTES - at + need);
        ((Msg *)(R.ring + at))->wrap = 1;
        R.ph += RING_BYTES - at;
        at = 0;
    } else {
        room(need);
    }
    return R.ring + at + HDR;
}

static void commit(uint8_t *payload, uint32_t size, GdlRtFn fn, void *wait)
{
    Msg *m = (Msg *)(payload - HDR);
    m->fn = fn;
    m->size = size;
    m->wrap = 0;
    m->wait = wait;
    m->magic = MAGIC;
    R.ph += size;
    if (R.ph - R.pub >= PUBLISH)
        publish();
}

void *gdl_rt_alloc(uint32_t n, uint32_t *size)
{
    return reserve(n, size);
}

void gdl_rt_commit(void *payload, uint32_t size, GdlRtFn fn)
{
    commit((uint8_t *)payload, size, fn, NULL);
}

void gdl_rt_post(GdlRtFn fn, const void *arg, uint32_t n)
{
    uint32_t size;
    uint8_t *p = reserve(n, &size);
    if (n)
        memcpy(p, arg, n);
    commit(p, size, fn, NULL);
}

void gdl_rt_post_now(GdlRtFn fn, const void *arg, uint32_t n)
{
    gdl_rt_post(fn, arg, n);
    publish();
}

static int drained(void *p)
{
    (void)p;
    return R.ph == tail() && !SDL_AtomicGet(&R.busy);
}

void gdl_rt_sync(void)
{
    if (!gdl_rt_posting())
        return;
    wait_for(drained, NULL, &R.t_sync);
    R.n_sync++;
}

typedef struct CallArg {
    GdlRtFn fn;
    void *arg;
} CallArg;

static void run_call(void *p)
{
    CallArg *c = (CallArg *)p;
    c->fn(c->arg);
}

static int cleared(void *p)
{
    return SDL_AtomicGet((SDL_atomic_t *)p) == 0;
}

void gdl_rt_call(GdlRtFn fn, void *arg)
{
    SDL_atomic_t wait;
    CallArg c;
    uint32_t size;
    uint8_t *p;

    if (!gdl_rt_posting()) {
        fn(arg);
        return;
    }
    SDL_AtomicSet(&wait, 1);
    c.fn = fn;
    c.arg = arg;
    p = reserve(sizeof(c), &size);
    memcpy(p, &c, sizeof(c));
    commit(p, size, run_call, (void *)&wait);
    wait_for(cleared, &wait, &R.t_call);
}

static void make_current(void *p)
{
    (void)p;
    if (SDL_GL_MakeCurrent(R.win, R.ctx) != 0)
        fprintf(stderr, "gdl: render thread: no context: %s\n", SDL_GetError());
    else
        R.current = 1;
}

static void let_go(void *p)
{
    (void)p;
    SDL_GL_MakeCurrent(R.win, NULL);
    R.current = 0;
}

static void at_exit(void)
{
    gdl_rt_stop();
}

static int started(void *p)
{
    (void)p;
    return R.tid != 0;
}

void gdl_rt_engage(void *sdl_window, void *gl_context)
{
    SDL_Window *win = (SDL_Window *)sdl_window;
    SDL_GLContext ctx = (SDL_GLContext)gl_context;

    if (R.engaged || !gdl_rt_wanted() || !win || !ctx)
        return;
    if (!R.started) {
        const char *e = getenv("GDL_RT_EXIT_CHECK");
        R.exit_check = e && e[0] == '1';
        R.ring = (uint8_t *)malloc(RING_BYTES);
        R.mu = SDL_CreateMutex();
        R.cv = SDL_CreateCond();
        R.done_cv = SDL_CreateCond();
        if (!R.ring || !R.mu || !R.cv || !R.done_cv) {
            fprintf(stderr, "gdl: render thread: no memory; drawing stays on the main thread\n");
            return;
        }
        R.started = 1;
        R.thread = SDL_CreateThread(render_main, "gdl render", NULL);
        if (!R.thread) {
            fprintf(stderr, "gdl: render thread: %s\n", SDL_GetError());
            R.started = 0;
            return;
        }
        wait_for(started, NULL, NULL);
        atexit(at_exit);
        printf("gdl: render thread on\n");
        fflush(stdout);
    }
    R.win = win;
    R.ctx = ctx;
    R.ptid = SDL_ThreadID();
    SDL_GL_MakeCurrent(win, NULL);
    R.engaged = 1;
    gdl_rt_call(make_current, NULL);
}

void gdl_glb_flush(void); /* gl_d3d.c: the render thread's batch first */

void gdl_rt_release(void)
{
    if (!gdl_rt_posting())
        return;
    gdl_glb_flush();
    gdl_rt_call(let_go, NULL);
    R.engaged = 0;
    SDL_AtomicSet(&R.frames_done, R.frames_posted);
    SDL_GL_MakeCurrent(R.win, R.ctx);
}

void gdl_glb_stop(void);    /* gl_d3d.c: the HD pack's read-ahead helper */
void gdl_interp_stop(void); /* d3d_interp.c: interpolation's helper */

void gdl_rt_stop(void)
{
    int mine;

    if (!R.started || gdl_rt_here())
        return;
    /* The producer drains the queue and takes the context back, as at any
     * release. Another thread (an exit while the game's thread still runs)
     * can't post: the render thread drops the rest and lets go. The game's
     * thread stays engaged then, so it goes on posting (and waits once the
     * ring is full) rather than calling GL with no context. */
    mine = SDL_ThreadID() == R.ptid;
    if (mine)
        gdl_rt_release();
    R.stopped = 1;
    SDL_LockMutex(R.mu);
    SDL_AtomicSet(&R.quit, 1);
    SDL_CondSignal(R.cv);
    SDL_UnlockMutex(R.mu);
    SDL_WaitThread(R.thread, NULL);
    R.thread = NULL;
    R.started = 0;
    R.tid = 0;
    if (mine)
        R.engaged = 0;
    gdl_glb_stop();
    gdl_interp_stop();
    printf("gdl: render thread off\n");
    fflush(stdout);
}

typedef struct FrameArg {
    GdlRtFn fn;
    uint8_t arg[64];
} FrameArg;

static void run_frame(void *p)
{
    FrameArg *f = (FrameArg *)p;
    f->fn(f->arg);
    SDL_AtomicAdd(&R.frames_done, 1);
}

static int frame_before_done(void *p)
{
    (void)p;
    return SDL_AtomicGet(&R.frames_done) >= R.frames_posted;
}

void gdl_rt_frame(GdlRtFn fn, const void *arg, uint32_t n)
{
    FrameArg f;

    wait_for(frame_before_done, NULL, &R.t_wait_frame);
    R.frames_posted++;
    f.fn = fn;
    if (n > sizeof(f.arg))
        abort();
    memcpy(f.arg, arg, n);
    gdl_rt_post(run_frame, &f, sizeof(f));
    publish(); /* the frame goes to the screen now */
}

uint64_t gdl_rt_wait_us(void)
{
    uint64_t t = R.t_wait_frame + R.t_wait_space + R.t_sync + R.t_call;
    return (uint64_t)((double)t * 1e6 / (double)SDL_GetPerformanceFrequency());
}

uint64_t gdl_rt_frame_wait_us(void)
{
    return (uint64_t)((double)R.t_wait_frame * 1e6 / (double)SDL_GetPerformanceFrequency());
}

uint64_t gdl_rt_busy_us(void)
{
    uint64_t cpu = cpu_us(), t;

    if (cpu)
        return cpu;
    t = R.t_busy + (SDL_GetPerformanceCounter() - R.t_command);
    return (uint64_t)((double)t * 1e6 / (double)SDL_GetPerformanceFrequency());
}

void gdl_rt_report(void)
{
    static unsigned n;
    static uint64_t last_busy, last_wait, last_space, last_sync, last_nsync;
    double f = (double)SDL_GetPerformanceFrequency() / 1000.0;
    if (!R.started || ++n % 300)
        return;
    printf("gdl: render thread: per frame %.2f ms drawing there; the main thread waited %.2f for the frame "
           "before, %.2f for room, %.2f in %.2f drains\n",
           (R.t_busy - last_busy) / f / 300, (R.t_wait_frame - last_wait) / f / 300,
           (R.t_wait_space - last_space) / f / 300, (R.t_sync - last_sync) / f / 300,
           (double)(R.n_sync - last_nsync) / 300);
    if (FS.on < 0) {
        const char *e = getenv("GDL_RT_STATS");
        FS.on = e && e[0] == '1';
    } else if (FS.on) {
        int i;
        extern uint64_t gdl_frame_gaps[3]; /* gl_d3d.c */
        printf("gdl: render thread: frame ends %.2f ms apart (%.1f a second), %llu of %llu over 42 ms\n",
               gdl_frame_gaps[0] ? gdl_frame_gaps[1] / 1000.0 / (double)gdl_frame_gaps[0] : 0.0,
               gdl_frame_gaps[1] ? 1e6 * (double)gdl_frame_gaps[0] / (double)gdl_frame_gaps[1] : 0.0,
               (unsigned long long)gdl_frame_gaps[2], (unsigned long long)gdl_frame_gaps[0]);
        memset(gdl_frame_gaps, 0, sizeof(gdl_frame_gaps));
        printf("gdl: render thread: per frame %.2f ms asleep, %.2f ms CPU in all; by command (offset from "
               "gdl_rt_post: ms a frame, CPU ms a frame, calls a frame):",
               FS.t_sleep / f / 300, fs_cpu_all / 1000.0 / 300);
        for (i = 0; i < FN_SLOTS && FS.fn[i]; i++)
            printf(" %+lld:%.2f/%.2f/%.1f", (long long)((intptr_t)FS.fn[i] - (intptr_t)gdl_rt_post),
                   FS.ticks[i] / f / 300, fs_cpu[i] / 1000.0 / 300, (double)FS.n[i] / 300);
        printf("\n");
        memset(FS.ticks, 0, sizeof(FS.ticks));
        memset(fs_cpu, 0, sizeof(fs_cpu));
        memset(FS.n, 0, sizeof(FS.n));
        FS.t_sleep = 0;
        fs_cpu_all = 0;
    }
    {
        void gdl_glb_prof_report(void); /* gl_d3d.c */
        gdl_glb_prof_report();
        if (FS.on > 0) {
            void gdl_interp_report_period(void); /* d3d_interp.c */
            gdl_interp_report_period();
        }
    }
    fflush(stdout);
    last_busy = R.t_busy;
    last_wait = R.t_wait_frame;
    last_space = R.t_wait_space;
    last_sync = R.t_sync;
    last_nsync = R.n_sync;
}
