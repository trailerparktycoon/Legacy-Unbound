/* Runtime for the recompiled game code (tools/scripts/gen_recomp.py,
 * docs/recomp.md). Every generated function includes this. Game addresses
 * are 32-bit; RC_P turns one into a host pointer. */
#ifndef GDL_RC_H
#define GDL_RC_H

#include <math.h>
#include <stdint.h>
#include <string.h>

#ifdef _MSC_VER
#define RC_INLINE static __forceinline
#else
#define RC_INLINE static inline __attribute__((always_inline))
#endif

/* The machine state between functions. Inside a function the registers,
 * flags and x87 stack live in locals (RC_LOCALS); they meet this struct
 * only at calls and returns. */
typedef struct RcCpu {
    uint32_t eax, ecx, edx, ebx, esp, ebp, esi, edi;
    uint32_t ret_eip;   /* where the last ret went */
    uint32_t fdepth;    /* 1 if the last function returned a float in st0 */
    double st0;
    uint32_t fcw;       /* x87 control word */
} RcCpu;
extern RcCpu rc_cpu;
#define R rc_cpu

typedef struct RcFunc {
    uint32_t va, size;
    void (*fn)(void);
    uint32_t patch;     /* a jmp to the C fits over the original's start */
} RcFunc;
extern const RcFunc rc_funcs[];
extern const uint32_t rc_func_count;
extern uint8_t rc_active[];
extern uint32_t rc_redir[];

/* Cut functions (the XDK and the C runtime) the C calls, by import name;
 * rc_imp_addr is filled at start-up with where each one went. */
typedef struct RcImport {
    uint32_t va;
    const char *name;
} RcImport;
extern const RcImport rc_imports[];
extern const uint32_t rc_import_count;
extern uint32_t rc_imp_addr[];
extern uint32_t rc_imp_calls[];
/* A call or tail jump to import k. On Win32 through its host binding;
 * on 64-bit hosts through a wrapper that reads the game's stack. */
#if defined(RC_MEM_BASE) && !defined(RC_IMPORT)
void rc_imp_call(uint32_t k);
void rc_imp_tail(uint32_t k);
#define RC_IMPORT(k) (rc_imp_calls[k]++, rc_imp_call(k))
#define RC_IMPORT_TAIL(k) (rc_imp_calls[k]++, rc_imp_tail(k))
#endif
#ifndef RC_IMPORT
#define RC_IMPORT(k) (rc_imp_calls[k]++, rc_native(rc_imp_addr[k]))
#define RC_IMPORT_TAIL(k) (rc_imp_calls[k]++, rc_tail(rc_imp_addr[k]))
#endif
extern const uint32_t rc_image_hi;   /* end of the game's sections */
/* Bytes each import pops (0xFFFF: unknown), for hosts that call imports
 * through wrappers (rc_x64.c). */
extern const uint16_t rc_imp_pop[];

/* Kept code the C calls that isn't C (not lifted), by name. */
extern const RcImport rc_kept[];
extern const uint32_t rc_kept_count;

/* What a host that loads the image itself needs to start the game. */
typedef struct RcBoot {
    uint32_t kthunk;        /* the XBE's kernel thunk table */
    uint32_t fpinit;        /* __cinit's floating-point init pointer, or 0 */
    uint32_t xi_a, xi_z;    /* C initialisers */
    uint32_t xc_a, xc_z;    /* C++ constructors */
    uint32_t main;
    uint32_t xbe_time, xbe_image;  /* the XBE's time stamp and image size */
} RcBoot;
extern const RcBoot rc_boot;

/* The D3D state shadows RC_REDIR(k, off) names, in symbols_fix.txt order. */
typedef struct RcRedirect {
    uint32_t va, size;
    const char *name;
} RcRedirect;
extern const RcRedirect rc_redirects[];
extern const uint32_t rc_redirect_count;

/* Direct calls into kept code, as pairs (call site, original target). The
 * host may repoint a site (the widescreen wrappers, src/platform/boot/
 * wide.c); rc_site_to[k] is then the new target, 0 otherwise. */
extern const uint32_t rc_sites[];
extern const uint32_t rc_site_count;
extern uint32_t rc_site_to[];

/* Game memory. On 32-bit Windows the game's addresses are host addresses;
 * elsewhere RC_MEM_BASE names the base of a 4 GB reservation. */
#ifdef RC_MEM_BASE
extern uint8_t *RC_MEM_BASE;
#define RC_P(a) (RC_MEM_BASE + (uint32_t)(a))
#else
#define RC_P(a) ((uint8_t *)(uintptr_t)(uint32_t)(a))
#endif

/* Loads and stores at game addresses, on base m (the window's start). */
RC_INLINE uint32_t rc_rd8(uint8_t *m, uint32_t a) { return m[a]; }
RC_INLINE uint32_t rc_rd16(uint8_t *m, uint32_t a) { uint16_t v; memcpy(&v, m + a, 2); return v; }
RC_INLINE uint32_t rc_rd32(uint8_t *m, uint32_t a) { uint32_t v; memcpy(&v, m + a, 4); return v; }
RC_INLINE uint64_t rc_rd64(uint8_t *m, uint32_t a) { uint64_t v; memcpy(&v, m + a, 8); return v; }
RC_INLINE float rc_rdf32(uint8_t *m, uint32_t a) { float v; memcpy(&v, m + a, 4); return v; }
RC_INLINE double rc_rdf64(uint8_t *m, uint32_t a) { double v; memcpy(&v, m + a, 8); return v; }
RC_INLINE void rc_wr8(uint8_t *m, uint32_t a, uint32_t v) { m[a] = (uint8_t)v; }
RC_INLINE void rc_wr16(uint8_t *m, uint32_t a, uint32_t v) { uint16_t t = (uint16_t)v; memcpy(m + a, &t, 2); }
RC_INLINE void rc_wr32(uint8_t *m, uint32_t a, uint32_t v) { memcpy(m + a, &v, 4); }
RC_INLINE void rc_wr64(uint8_t *m, uint32_t a, uint64_t v) { memcpy(m + a, &v, 8); }
RC_INLINE void rc_wrf32(uint8_t *m, uint32_t a, float v) { memcpy(m + a, &v, 4); }
RC_INLINE void rc_wrf64(uint8_t *m, uint32_t a, double v) { memcpy(m + a, &v, 8); }

/* The base. Generated functions (RC_GENERATED) keep the window's start in
 * a local, rc_m (RC_LOCALS): read from the global after every store, as
 * a store through a byte pointer could have changed it, it would cost a
 * load per access. */
#if defined(RC_MEM_BASE) && defined(RC_GENERATED)
#define RC_BASE rc_m
#define RC_BASE_LOCAL uint8_t *const rc_m = RC_MEM_BASE;
#elif defined(RC_MEM_BASE)
#define RC_BASE RC_MEM_BASE
#define RC_BASE_LOCAL
#else
#define RC_BASE ((uint8_t *)0)
#define RC_BASE_LOCAL
#endif
#define RD8(a) rc_rd8(RC_BASE, (uint32_t)(a))
#define RD16(a) rc_rd16(RC_BASE, (uint32_t)(a))
#define RD32(a) rc_rd32(RC_BASE, (uint32_t)(a))
#define RD64(a) rc_rd64(RC_BASE, (uint32_t)(a))
#define RDF32(a) rc_rdf32(RC_BASE, (uint32_t)(a))
#define RDF64(a) rc_rdf64(RC_BASE, (uint32_t)(a))
#define WR8(a, v) rc_wr8(RC_BASE, (uint32_t)(a), (v))
#define WR16(a, v) rc_wr16(RC_BASE, (uint32_t)(a), (v))
#define WR32(a, v) rc_wr32(RC_BASE, (uint32_t)(a), (v))
#define WR64(a, v) rc_wr64(RC_BASE, (uint32_t)(a), (v))
#define WRF32(a, v) rc_wrf32(RC_BASE, (uint32_t)(a), (v))
#define WRF64(a, v) rc_wrf64(RC_BASE, (uint32_t)(a), (v))

#define RC_LOCALS                                                              \
    RC_BASE_LOCAL                                                              \
    uint32_t eax = R.eax, ecx = R.ecx, edx = R.edx, ebx = R.ebx, esp = R.esp, \
             ebp = R.ebp, esi = R.esi, edi = R.edi;                            \
    uint32_t cf = 0, pf = 0, zf = 0, sf = 0, of = 0, df = 0, fcc = 0;          \
    double f0 = 0, f1 = 0, f2 = 0, f3 = 0, f4 = 0, f5 = 0, f6 = 0, f7 = 0
#define RC_SPILL                                                               \
    (R.eax = eax, R.ecx = ecx, R.edx = edx, R.ebx = ebx, R.esp = esp,          \
     R.ebp = ebp, R.esi = esi, R.edi = edi)
#define RC_RELOAD                                                              \
    (eax = R.eax, ecx = R.ecx, edx = R.edx, ebx = R.ebx, esp = R.esp,          \
     ebp = R.ebp, esi = R.esi, edi = R.edi)

/* RC_COUNT_CALLS: count each function's entries (rc_calls, by rc_funcs
 * index), to find the ones whose calls cost most. Off by default. */
#ifdef RC_COUNT_CALLS
extern uint32_t rc_calls[];
#define RC_COUNT(i) (rc_calls[i]++)
#else
#define RC_COUNT(i) ((void)0)
#endif

/* RC_TRACK_FN: which function runs now (rc_cur_fn: an rc_funcs index, or
 * RC_FN_IMPORT + import number), kept at each entry and after each call,
 * for a sampling profiler on hosts that can't read another thread's
 * program counter (the Switch). Off by default. */
#define RC_FN_IMPORT 0x80000000u
#ifdef RC_TRACK_FN
extern volatile uint32_t rc_cur_fn;
#define RC_FN(i) (rc_cur_fn = (i))
#else
#define RC_FN(i) ((void)0)
#endif

/* Calls. A lifted callee gets the original return address pushed and pops
 * it with its own ret; anything else goes to the host (rc_native). */
void rc_native(uint32_t target);
void rc_icall(uint32_t target, uint32_t ret);
void rc_tail(uint32_t target);
#define RC_CALL(i, va, fn, ret)                                                \
    do {                                                                       \
        if (rc_active[i]) {                                                    \
            R.esp -= 4;                                                        \
            WR32(R.esp, ret);                                                  \
            fn();                                                              \
        } else {                                                               \
            rc_native(va);                                                     \
        }                                                                      \
    } while (0)

void rc_bad_switch(uint32_t va, uint32_t index);
void rc_trap(uint32_t va);

/* Flags and bits. */
extern const uint8_t rc_parity[256];
#define RC_PAR(r) ((uint32_t)rc_parity[(r) & 0xFFu])
#define RC_BSWAP(v) (((v) >> 24) | (((v) >> 8) & 0xFF00u) | (((v) << 8) & 0xFF0000u) | ((v) << 24))
#define RC_REDIR(k, off) (rc_redir[k] + (off))
/* Game address of a stand-in thread block for fs: references (the SEH
 * chain head at fs:[0]). */
extern uint32_t rc_fs;

/* x87. The stack is in locals f0..f7 by depth; fcc holds C0/C2/C3 of the
 * last compare, as fnstsw puts them in ah. */
RC_INLINE uint32_t RC_FCMP(double a, double b)
{
    if (a > b) return 0;
    if (a < b) return 0x100;
    if (a == b) return 0x4000;
    return 0x4500;
}
#define RC_PI 3.141592653589793
#define RC_LN2 0.6931471805599453
#define RC_L2E 1.4426950408889634
#define RC_LG2 0.3010299956639812
#define RC_L2T 3.3219280948873622

double rc_round(double x, uint32_t fcw);
uint32_t rc_fist32(double x, uint32_t fcw);
uint32_t rc_fist16(double x, uint32_t fcw);
uint64_t rc_fist64(double x, uint32_t fcw);
uint64_t rc_ftol(double x);
double rc_ld80(uint32_t a);
void rc_st80(uint32_t a, double x);
void rc_set_fcw(uint32_t fcw);
#define rc_frndint rc_round
double rc_fsin(double x);
double rc_fcos(double x);
double rc_fptan(double x);
double rc_fpatan(double y, double x);
double rc_fyl2x(double y, double x);
double rc_f2xm1(double x);
double rc_fscale(double x, double y);
double rc_fprem(double x, double y, uint32_t *fcc);
double rc_fprem1(double x, double y, uint32_t *fcc);

/* C runtime helpers that take x87 arguments (__ftol2, __CIsin, ...). */
#define RC_FTOL(va, x)                                                         \
    do {                                                                       \
        uint64_t v_ = rc_ftol(x);                                              \
        eax = (uint32_t)v_;                                                    \
        edx = (uint32_t)(v_ >> 32);                                            \
    } while (0)
enum { RC_CI_ID_SIN, RC_CI_ID_COS, RC_CI_ID_ACOS, RC_CI_ID_FMOD };
double rc_ci1(uint32_t va, int id, double x);
double rc_ci2(uint32_t va, int id, double x, double y);
#define RC_CI_SIN(va, x) ((x) = rc_ci1(va, RC_CI_ID_SIN, x))
#define RC_CI_COS(va, x) ((x) = rc_ci1(va, RC_CI_ID_COS, x))
#define RC_CI_ACOS(va, x) ((x) = rc_ci1(va, RC_CI_ID_ACOS, x))
#define RC_CI_FMOD(va, x, y) ((x) = rc_ci2(va, RC_CI_ID_FMOD, x, y))

/* Function lookup by game address; NULL if not lifted or not active. */
const RcFunc *rc_find(uint32_t va);

#endif /* GDL_RC_H */
