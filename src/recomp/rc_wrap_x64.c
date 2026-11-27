/* Hand-written import wrappers for the 64-bit recompiled build
 * (docs/recomp.md): the C runtime the boot path took from the host, the
 * boot glue's stdio and clock, and the XDK calls gen_rc_wraps.py can't
 * write because a struct argument holds pointers, an argument is a
 * callback, or the arguments vary. Each reads its arguments from the
 * game's stack (RC_ARG), as the original was called, and pops as it did:
 * stdcall (_Name@N) pops N, cdecl (_Name) nothing. */
#include "rc_x64.h"

#include "xdk/d3d8.h"
#include "xdk/dsound.h"
#include "xdk/xapi.h"

#include <SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gdl_boot_exit(int code, const char *why);
uint64_t gdl_boot_us(void);
FILE *gdl_fopen(const char *xbox_path, const char *mode);

#define STDCALL_POP(n) (R.esp += (n))
#define GSTR(g) ((const char *)rc_g2h(g))

/* ---- C runtime: heap ---- */

static void w_malloc(void) { R.eax = rc_heap_alloc(RC_ARG(0)); }
static void w_calloc(void) { R.eax = rc_heap_calloc(RC_ARG(0), RC_ARG(1)); }
static void w_realloc(void) { R.eax = rc_heap_realloc(RC_ARG(0), RC_ARG(1)); }
static void w_free(void) { rc_heap_free(RC_ARG(0)); }

static void w_strdup(void)
{
    const char *s = GSTR(RC_ARG(0));
    uint32_t n = s ? (uint32_t)strlen(s) + 1 : 0, g = s ? rc_heap_alloc(n) : 0;
    if (g)
        memcpy(rc_g2h(g), s, n);
    R.eax = g;
}

/* ---- C runtime: the rest the boot path took from the host ---- */

static void w_exit(void)
{
    gdl_boot_exit((int)RC_ARG(0), "exit");
}

static void w_atexit(void)
{
    R.eax = 0;  /* the run ends by gdl_boot_exit, which runs none */
}

static void w_floor(void)
{
    R.st0 = floor(RDF64(R.esp));
    R.fdepth = 1;
}

static void w_ceil(void)
{
    R.st0 = ceil(RDF64(R.esp));
    R.fdepth = 1;
}

static void w_modf(void)
{
    double ip, f = modf(RDF64(R.esp), &ip);
    uint32_t out = RD32(R.esp + 8);
    if (out)
        WRF64(out, ip);
    R.st0 = f;
    R.fdepth = 1;
}

/* The boot path stubs this (returns 0); so does this one. */
static void w_getptd(void)
{
    static int logged;
    if (!logged++)
        gdl_boot_log("stub __getptd (returns 0)");
    R.eax = 0;
}

/* printf-style formatting from the game's stack: each conversion's
 * argument read by its type, strings turned into host pointers, then the
 * host's vsnprintf with the arguments as 64-bit slots (the x64 varargs
 * ABI passes every argument, doubles included, in one). */
#define FMT_ARGS 16
static int guest_format(char *out, size_t size, uint32_t fmt_g, uint32_t args_at, int wide)
{
    uint64_t a[FMT_ARGS] = {0};
    int n = 0;
    uint32_t at = args_at;
    if (!wide) {
        const char *f = GSTR(fmt_g);
        const char *p;
        if (!f)
            return 0;
        for (p = f; *p && n < FMT_ARGS; p++) {
            int ll = 0;
            if (*p != '%')
                continue;
            p++;
            if (*p == '%')
                continue;
            while (*p && strchr("-+ #0123456789.*", *p)) {
                if (*p == '*' && n < FMT_ARGS) {
                    a[n++] = RD32(at);
                    at += 4;
                }
                p++;
            }
            while (*p && strchr("hlLIqjzt", *p)) {
                if (*p == 'l' && p[1] == 'l')
                    ll = 1;
                if (*p == 'I' && p[1] == '6' && p[2] == '4') {
                    ll = 1;
                    p += 2;
                }
                p++;
            }
            if (!*p)
                break;
            if (strchr("eEfgGaA", *p)) {
                double d = RDF64(at);
                memcpy(&a[n++], &d, 8);
                at += 8;
            } else if (*p == 's') {
                a[n++] = (uint64_t)(uintptr_t)rc_g2h(RD32(at));
                at += 4;
            } else if (ll) {
                a[n++] = RD64(at);
                at += 8;
            } else if (*p == 'p') {
                a[n++] = RD32(at);
                at += 4;
            } else {
                a[n++] = RD32(at);
                at += 4;
            }
        }
        return snprintf(out, size, f, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10],
                        a[11], a[12], a[13], a[14], a[15]);
    }
    return 0;
}

static void w_printf(void)
{
    char buf[4096];
    int n = guest_format(buf, sizeof buf, RC_ARG(0), R.esp + 4, 0);
    /* Buffered like the host printf the boot path binds, so the two logs
     * line up (neither flushes it at the stop). */
    fputs(buf, stdout);
    R.eax = (uint32_t)n;
}

static void w_sprintf(void)
{
    char buf[4096];
    int n = guest_format(buf, sizeof buf, RC_ARG(1), R.esp + 8, 0);
    uint32_t out = RC_ARG(0);
    if (out)
        memcpy(rc_g2h(out), buf, strlen(buf) + 1);
    R.eax = (uint32_t)n;
}

/* wsprintfW: the lane's formatter, with the same slots trick. */
static void w_wsprintfW(void)
{
    LPWSTR out = RC_G2H(LPWSTR, RC_ARG(0));
    LPCWSTR f = RC_G2H(LPCWSTR, RC_ARG(1));
    uint64_t a[FMT_ARGS] = {0};
    uint32_t at = R.esp + 8;
    int n = 0;
    const WCHAR *p;
    for (p = f; p && *p && n < FMT_ARGS; p++) {
        int narrow = 0;
        if (*p != '%')
            continue;
        p++;
        if (*p == '%')
            continue;
        while (*p == '-' || *p == '0')
            p++;
        while (*p >= '0' && *p <= '9')
            p++;
        if (*p == 'h' || *p == 'l')
            narrow = *p++ == 'h';
        if (!*p)
            break;
        (void)narrow;
        a[n++] = *p == 's' ? (uint64_t)(uintptr_t)rc_g2h(RD32(at)) : RD32(at);
        at += 4;
    }
    R.eax = (uint32_t)wsprintfW(out, f, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11],
                                a[12], a[13], a[14], a[15]);
}

/* ---- stdio, as the boot glue has it ----
 * The game reads FILE fields (sceRead tests _flag for EOF), so its FILE is
 * a 32-byte Xbox C runtime one in its heap; the host stream is on the
 * side. _cnt stays 0, so getc-style macros call _filbuf. */
#define XF_EOF 0x10
#define XF_ERR 0x20
#define MAX_FILES 64
static struct { uint32_t g; FILE *host; } files[MAX_FILES];

static FILE *host_file(uint32_t g)
{
    int i;
    for (i = 0; i < MAX_FILES; i++)
        if (g && files[i].g == g)
            return files[i].host;
    rc_hole("stdio call on a FILE fopen didn't give out", g);
    return NULL;
}

static void xf_sync(uint32_t g, FILE *h)
{
    WR32(g + 12, (feof(h) ? XF_EOF : 0) | (ferror(h) ? XF_ERR : 0));
}

static void w_fopen(void)
{
    const char *name = GSTR(RC_ARG(0)), *mode = GSTR(RC_ARG(1));
    FILE *h = gdl_fopen(name, mode);
    uint32_t g = 0;
    int i;
    gdl_boot_log("fopen %s (%s): %s", name, mode, h ? "ok" : "missing");
    if (h) {
        for (i = 0; i < MAX_FILES && files[i].g; i++)
            ;
        if (i == MAX_FILES)
            rc_hole("too many open files", 0);
        g = rc_heap_calloc(1, 32);
        files[i].g = g;
        files[i].host = h;
    }
    R.eax = g;
}

static void w_fclose(void)
{
    uint32_t g = RC_ARG(0);
    int i;
    for (i = 0; i < MAX_FILES; i++) {
        if (g && files[i].g == g) {
            R.eax = (uint32_t)fclose(files[i].host);
            files[i].g = 0;
            files[i].host = NULL;
            rc_heap_free(g);
            return;
        }
    }
    rc_hole("fclose of a FILE fopen didn't give out", g);
}

static void w_fread(void)
{
    uint32_t g = RC_ARG(3);
    FILE *h = host_file(g);
    size_t r = fread(rc_g2h(RC_ARG(0)), RC_ARG(1), RC_ARG(2), h);
    xf_sync(g, h);
    R.eax = (uint32_t)r;
}

static void w_fwrite(void)
{
    uint32_t g = RC_ARG(3);
    FILE *h = host_file(g);
    size_t r = fwrite(rc_g2h(RC_ARG(0)), RC_ARG(1), RC_ARG(2), h);
    xf_sync(g, h);
    R.eax = (uint32_t)r;
}

static void w_fseek(void)
{
    uint32_t g = RC_ARG(0);
    FILE *h = host_file(g);
    int r = fseek(h, (long)(int32_t)RC_ARG(1), (int)RC_ARG(2));
    xf_sync(g, h);
    R.eax = (uint32_t)r;
}

static void w_ftell(void)
{
    R.eax = (uint32_t)ftell(host_file(RC_ARG(0)));
}

static void w_fgetc(void)
{
    uint32_t g = RC_ARG(0);
    FILE *h = host_file(g);
    int c = fgetc(h);
    xf_sync(g, h);
    R.eax = (uint32_t)c;
}

static void w_feof(void)
{
    R.eax = (uint32_t)feof(host_file(RC_ARG(0)));
}

static void w_fgets(void)
{
    uint32_t g = RC_ARG(2), buf = RC_ARG(0);
    FILE *h = host_file(g);
    char *r = fgets(rc_g2h(buf), (int)RC_ARG(1), h);
    xf_sync(g, h);
    R.eax = r ? buf : 0;
}

/* The Xbox C runtime's time_t is 32 bits; a fixed start date, then game
 * time, as the boot glue has it. */
static void w_time(void)
{
    uint32_t now = (uint32_t)(1004572800 + gdl_boot_us() / 1000000u), t = RC_ARG(0);
    if (t)
        WR32(t, now);
    R.eax = now;
}

/* ---- XDK calls with pointers inside their structs ---- */

/* D3DPRESENT_PARAMETERS as the game lays it out: 17 DWORDs. */
static void w_Direct3D_CreateDevice(void)
{
    uint32_t gpp = RC_ARG(4), gout = RC_ARG(5), i;
    D3DPRESENT_PARAMETERS pp;
    D3DDevice *dev = NULL;
    HRESULT hr;
    memset(&pp, 0, sizeof pp);
    if (gpp) {
        pp.BackBufferWidth = RD32(gpp);
        pp.BackBufferHeight = RD32(gpp + 4);
        pp.BackBufferFormat = RD32(gpp + 8);
        pp.BackBufferCount = RD32(gpp + 12);
        pp.MultiSampleType = RD32(gpp + 16);
        pp.SwapEffect = RD32(gpp + 20);
        pp.hDeviceWindow = rc_g2h(RD32(gpp + 24));
        pp.Windowed = (BOOL)RD32(gpp + 28);
        pp.EnableAutoDepthStencil = (BOOL)RD32(gpp + 32);
        pp.AutoDepthStencilFormat = RD32(gpp + 36);
        pp.Flags = RD32(gpp + 40);
        pp.FullScreen_RefreshRateInHz = RD32(gpp + 44);
        pp.FullScreen_PresentationInterval = RD32(gpp + 48);
        for (i = 0; i < 3; i++)
            pp.BufferSurfaces[i] = rc_g2h(RD32(gpp + 52 + 4 * i));
        pp.DepthStencilSurface = rc_g2h(RD32(gpp + 64));
    }
    hr = Direct3D_CreateDevice(RC_ARG(0), RC_ARG(1), rc_g2h(RC_ARG(2)), RC_ARG(3), gpp ? &pp : NULL,
                               gout ? &dev : NULL);
    if (gout)
        WR32(gout, rc_h2g(dev));
    R.eax = (uint32_t)hr;
    STDCALL_POP(24);
}

static void w_D3DTexture_LockRect(void)
{
    uint32_t glr = RC_ARG(2);
    D3DLOCKED_RECT lr = {0, NULL};
    HRESULT hr = D3DTexture_LockRect(RC_G2H(D3DTexture *, RC_ARG(0)), RC_ARG(1), glr ? &lr : NULL,
                                     RC_G2H(const RECT *, RC_ARG(3)), RC_ARG(4));
    if (glr) {
        WR32(glr, (uint32_t)lr.Pitch);
        WR32(glr + 4, rc_h2g(lr.pBits));
    }
    R.eax = (uint32_t)hr;
    STDCALL_POP(20);
}

/* DSBUFFERDESC: dwSize, dwFlags, dwBufferBytes, lpwfxFormat, lpMixBins,
 * dwInputMixBin; DSMIXBINS: count, pairs. */
typedef struct { DSBUFFERDESC d; DSMIXBINS bins; } HostDesc;

static const DSMIXBINS *host_bins(uint32_t g, DSMIXBINS *out)
{
    if (!g)
        return NULL;
    out->dwMixBinCount = RD32(g);
    out->lpMixBinVolumePairs = RC_G2H(LPCDSMIXBINVOLUMEPAIR, RD32(g + 4));
    return out;
}

static const DSBUFFERDESC *host_desc(uint32_t g, HostDesc *h)
{
    if (!g)
        return NULL;
    h->d.dwSize = RD32(g);
    h->d.dwFlags = RD32(g + 4);
    h->d.dwBufferBytes = RD32(g + 8);
    h->d.lpwfxFormat = RC_G2H(LPWAVEFORMATEX, RD32(g + 12));
    h->d.lpMixBins = host_bins(RD32(g + 16), &h->bins);
    h->d.dwInputMixBin = RD32(g + 20);
    return &h->d;
}

static void w_DirectSoundCreateBuffer(void)
{
    HostDesc h;
    uint32_t gout = RC_ARG(1);
    LPDIRECTSOUNDBUFFER b = NULL;
    HRESULT hr = DirectSoundCreateBuffer(host_desc(RC_ARG(0), &h), gout ? &b : NULL);
    if (gout)
        WR32(gout, rc_h2g(b));
    R.eax = (uint32_t)hr;
    STDCALL_POP(8);
}

static void w_IDirectSound_CreateSoundBuffer(void)
{
    HostDesc h;
    uint32_t gout = RC_ARG(2);
    LPDIRECTSOUNDBUFFER b = NULL;
    HRESULT hr = IDirectSound_CreateSoundBuffer(RC_G2H(LPDIRECTSOUND, RC_ARG(0)), host_desc(RC_ARG(1), &h),
                                                gout ? &b : NULL, RC_G2H(LPUNKNOWN, RC_ARG(3)));
    if (gout)
        WR32(gout, rc_h2g(b));
    R.eax = (uint32_t)hr;
    STDCALL_POP(16);
}

static void w_IDirectSoundBuffer_SetMixBinVolumes(void)
{
    DSMIXBINS bins;
    R.eax = (uint32_t)IDirectSoundBuffer_SetMixBinVolumes(RC_G2H(LPDIRECTSOUNDBUFFER, RC_ARG(0)),
                                                          host_bins(RC_ARG(1), &bins));
    STDCALL_POP(8);
}

static void w_IDirectSoundBuffer_SetMixBins(void)
{
    DSMIXBINS bins;
    R.eax = (uint32_t)IDirectSoundBuffer_SetMixBins(RC_G2H(LPDIRECTSOUNDBUFFER, RC_ARG(0)),
                                                    host_bins(RC_ARG(1), &bins));
    STDCALL_POP(8);
}

/* XDEVICE_PREALLOC_TYPE: device type pointer, count. */
static void w_XInitDevices(void)
{
    uint32_t n = RC_ARG(0), g = RC_ARG(1), i;
    XDEVICE_PREALLOC_TYPE t[8];
    if (n > 8)
        n = 8;
    for (i = 0; i < n; i++) {
        t[i].DeviceType = RC_G2H(PXPP_DEVICE_TYPE, RD32(g + 8 * i));
        t[i].dwPreallocCount = RD32(g + 8 * i + 4);
    }
    XInitDevices(n, g ? t : NULL);
    STDCALL_POP(8);
}

/* XINPUT_FEEDBACK, packed to 2: dwStatus, hEvent, 58 reserved bytes, then
 * the rumble at 66. The lane writes dwStatus back. */
static void w_XInputSetState(void)
{
    uint32_t g = RC_ARG(1);
    XINPUT_FEEDBACK fb;
    memset(&fb, 0, sizeof fb);
    if (g) {
        fb.Header.dwStatus = RD32(g);
        fb.Header.hEvent = rc_g2h(RD32(g + 4));
        memcpy(fb.Header.Reserved, rc_g2h(g + 8), sizeof fb.Header.Reserved);
        memcpy(&fb.Rumble, rc_g2h(g + 66), sizeof fb.Rumble);
    }
    R.eax = XInputSetState(RC_G2H(HANDLE, RC_ARG(0)), g ? &fb : NULL);
    if (g)
        WR32(g, fb.Header.dwStatus);
    STDCALL_POP(8);
}

/* timeSetEvent: the callback is game code, so the lane gets a host
 * trampoline that runs it.
 *
 * The C's machine state (rc_cpu) is one global, so game code runs on the
 * game thread only. Under the fixed clock the lane calls the trampoline
 * there (gdl_timer_frame, at the frame end). Under the live clock an SDL
 * timer thread calls it, as the Xbox ran the callback on a timer thread
 * of its own; the trampoline then counts the tick, and the game thread
 * runs it at its next import call (rc_timer_poll), within microseconds
 * while the game runs, the ticks in order and none dropped. */
#define MAX_PROCS 16
static uint32_t procs[MAX_PROCS];
static SDL_threadID game_tid;
static SDL_atomic_t queued[MAX_PROCS];  /* ticks from other threads, not run yet */
static uint32_t queued_args[MAX_PROCS][5];  /* the last tick's arguments */
volatile int rc_timer_queued;           /* any of queued[] may be nonzero */
static uint32_t ran_here, ran_queued;

static void run_proc(int i, const uint32_t *args)
{
    uint32_t fcw = R.fcw;
    rc_call_guest(procs[i], 5, args);
    /* A thread switch kept the x87 control word on the Xbox. */
    if (R.fcw != fcw) {
        R.fcw = fcw;
        rc_set_fcw(fcw);
    }
}

static void tick(int i, const uint32_t *args)
{
    if (SDL_ThreadID() == game_tid) {
        ran_here++;
        run_proc(i, args);
        return;
    }
    memcpy(queued_args[i], args, sizeof queued_args[i]);
    SDL_AtomicIncRef(&queued[i]);
    rc_timer_queued = 1;
}

#define TRAMP(i)                                                                     \
    static void __stdcall tramp##i(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR a, DWORD_PTR b) \
    {                                                                                \
        uint32_t args[5] = {id, msg, (uint32_t)user, (uint32_t)a, (uint32_t)b};      \
        tick(i, args);                                                               \
    }
TRAMP(0) TRAMP(1) TRAMP(2) TRAMP(3) TRAMP(4) TRAMP(5) TRAMP(6) TRAMP(7)
TRAMP(8) TRAMP(9) TRAMP(10) TRAMP(11) TRAMP(12) TRAMP(13) TRAMP(14) TRAMP(15)
static const LPTIMECALLBACK tramps[MAX_PROCS] = {tramp0, tramp1, tramp2, tramp3, tramp4, tramp5,
                                                 tramp6, tramp7, tramp8, tramp9, tramp10, tramp11,
                                                 tramp12, tramp13, tramp14, tramp15};

void rc_timer_poll(void)
{
    static int running;
    int i;
    if (running || SDL_ThreadID() != game_tid)
        return;
    running = 1;
    rc_timer_queued = 0;
    SDL_MemoryBarrierAcquire();
    for (i = 0; i < MAX_PROCS; i++) {
        int n = SDL_AtomicSet(&queued[i], 0);
        for (; n > 0; n--) {
            ran_queued++;
            run_proc(i, queued_args[i]);
        }
    }
    running = 0;
}

void rc_timer_stats(void)
{
    gdl_boot_log("recomp: timer callbacks %u at frame ends, %u from the live clock", ran_here, ran_queued);
}

static void w_timeSetEvent(void)
{
    uint32_t proc = RC_ARG(2), i;
    LPTIMECALLBACK host = NULL;
    game_tid = SDL_ThreadID();
    for (i = 0; i < MAX_PROCS && proc; i++) {
        if (procs[i] == proc || !procs[i]) {
            procs[i] = proc;
            host = tramps[i];
            break;
        }
    }
    if (proc && !host)
        rc_hole("too many timer callbacks", proc);
    R.eax = timeSetEvent(RC_ARG(0), RC_ARG(1), host, RC_ARG(3), RC_ARG(4));
    STDCALL_POP(20);
}

/* timeKillEvent: ticks of that timer still queued don't run, as none
 * would after the kill on the Xbox. */
static void w_timeKillEvent(void)
{
    uint32_t id = RC_ARG(0), i;
    R.eax = timeKillEvent(id);
    for (i = 0; i < MAX_PROCS; i++)
        if (queued_args[i][0] == id)
            SDL_AtomicSet(&queued[i], 0);
    STDCALL_POP(4);
}

const RcWrap rc_wraps_manual[] = {
    {RC_MANUAL("_malloc"), w_malloc},
    {RC_MANUAL("_calloc"), w_calloc},
    {RC_MANUAL("_realloc"), w_realloc},
    {RC_MANUAL("_free"), w_free},
    {RC_MANUAL("_strdup"), w_strdup},
    {RC_MANUAL("??2@YAPAXI@Z"), w_malloc},   /* operator new */
    {RC_MANUAL("??_U@YAPAXI@Z"), w_malloc},  /* operator new[] */
    {RC_MANUAL("??3@YAXPAX@Z"), w_free},     /* operator delete */
    {RC_MANUAL("??_V@YAXPAX@Z"), w_free},    /* operator delete[] */
    {RC_MANUAL("_exit"), w_exit},
    {RC_MANUAL("_atexit"), w_atexit},
    {RC_MANUAL("_floor"), w_floor},
    {RC_MANUAL("_ceil"), w_ceil},
    {RC_MANUAL("_modf"), w_modf},
    {RC_MANUAL("__getptd"), w_getptd},
    {RC_MANUAL("_printf"), w_printf},
    {RC_MANUAL("_sprintf"), w_sprintf},
    {RC_MANUAL("_wsprintfW"), w_wsprintfW},
    {RC_MANUAL("_fopen"), w_fopen},
    {RC_MANUAL("_fclose"), w_fclose},
    {RC_MANUAL("_fread"), w_fread},
    {RC_MANUAL("_fwrite"), w_fwrite},
    {RC_MANUAL("_fseek"), w_fseek},
    {RC_MANUAL("_ftell"), w_ftell},
    {RC_MANUAL("_fgetc"), w_fgetc},
    {RC_MANUAL("__filbuf"), w_fgetc},
    {RC_MANUAL("_feof"), w_feof},
    {RC_MANUAL("_fgets"), w_fgets},
    {RC_MANUAL("_time"), w_time},
    {RC_MANUAL("_Direct3D_CreateDevice@24"), w_Direct3D_CreateDevice},
    {RC_MANUAL("_D3DTexture_LockRect@20"), w_D3DTexture_LockRect},
    {RC_MANUAL("_DirectSoundCreateBuffer@8"), w_DirectSoundCreateBuffer},
    {RC_MANUAL("_IDirectSound_CreateSoundBuffer@16"), w_IDirectSound_CreateSoundBuffer},
    {RC_MANUAL("_IDirectSoundBuffer_SetMixBinVolumes@8"), w_IDirectSoundBuffer_SetMixBinVolumes},
    {RC_MANUAL("_IDirectSoundBuffer_SetMixBins@8"), w_IDirectSoundBuffer_SetMixBins},
    {RC_MANUAL("_XInitDevices@8"), w_XInitDevices},
    {RC_MANUAL("_XInputSetState@8"), w_XInputSetState},
    {RC_MANUAL("_timeSetEvent@20"), w_timeSetEvent},
    {RC_MANUAL("_timeKillEvent@4"), w_timeKillEvent},
    {0, 0}};
