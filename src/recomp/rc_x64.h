/* The 64-bit host half of the recompiled code's runtime (rc_x64.c,
 * docs/recomp.md): the game's memory in a 4 GB window, its heap, and the
 * wrappers that call the XDK lanes for it. RC_MEM_BASE is rc_mem. */
#ifndef GDL_RC_X64_H
#define GDL_RC_X64_H

#include "rc.h"

#include <stddef.h>

/* The window's layout, in game addresses. The image sits at its XBE base. */
#define RC_KDATA 0x00F00000u      /* kernel data exports the image reads */
#define RC_STACK_LO 0x01000000u   /* the game thread's stack */
#define RC_STACK_HI 0x01800000u
#define RC_HEAP_LO 0x02000000u    /* the game's heap and the lanes' objects */
#define RC_HEAP_HI 0xE0000000u
#define RC_HANDLE_LO 0xF0000000u  /* host objects the game only passes back */
#define RC_HANDLE_HI 0xFFF00000u
#define RC_HOSTFN 0xFFFE0000u     /* + 4 * n: host functions (rc_x64_host_fn) */
#define RC_KTRAP 0xFFFF0000u      /* + 4 * ordinal: kernel functions */
#define RC_RET_HOST 0xFFFFFFF0u   /* return address of a call from the host */

/* An import's wrapper: arguments on the game's stack at R.esp (fastcall:
 * ecx, edx), result in R.eax (R.edx, or R.st0 with R.fdepth = 1), and
 * R.esp moved past what the original popped. */
typedef struct RcWrap {
    const char *name;   /* the import's decorated name */
    void (*fn)(void);
} RcWrap;
extern const RcWrap rc_wraps[];         /* generated, gen_rc_wraps.py */
extern const RcWrap rc_wraps_manual[];  /* rc_wrap_x64.c */
extern const RcWrap rc_hand[];          /* rc_hand_x64.c: kept code by name */
/* Marks a hand-written wrapper's name for gen_rc_wraps.py, which then
 * leaves that function out. */
#define RC_MANUAL(name) name

/* Game address <-> host pointer. 0 is NULL; addresses from RC_HANDLE_LO up
 * stand for host objects outside the window (rc_h2g gives one out the
 * first time it sees such a pointer); 0xFFFFFFFF is INVALID_HANDLE_VALUE. */
void *rc_g2h(uint32_t g);
uint32_t rc_h2g(const void *p);
#define RC_G2H(T, g) ((T)rc_g2h(g))

/* The game's heap, inside the window. */
uint32_t rc_heap_alloc(uint32_t size);
uint32_t rc_heap_calloc(uint32_t count, uint32_t size);
uint32_t rc_heap_realloc(uint32_t g, uint32_t size);
void rc_heap_free(uint32_t g);
uint32_t rc_heap_size(uint32_t g);

/* Runs the C for game address va with n 32-bit stack arguments, as a call
 * from x86 would, and returns eax. Registers other than eax and edx, and
 * the caller's view of the stack, come back as they were. */
uint32_t rc_call_guest(uint32_t va, int n, const uint32_t *args);

/* A wrapper argument: the k-th 32-bit word on the game's stack. */
#define RC_ARG(k) RD32(R.esp + 4u * (k))

/* Stops the run: the C reached something it can't run on this host. */
void rc_hole(const char *what, uint32_t va);

/* Loads the player's default.xbe into the window, sets up the stack, the
 * heap and the kernel data, and binds the imports. 0 on success. */
int rc_x64_init(const char *xbe_path);
/* The C runtime start-up the XBE's entry ran: fp init, then the C
 * initialisers and C++ constructors, then main. */
void rc_x64_run(void);

/* A game address for a host function: a call to it (rc_native) runs fn
 * with the arguments on the game's stack at R.esp, no return address
 * pushed, as an import's wrapper. 0 when the range is full. */
uint32_t rc_x64_host_fn(void (*fn)(void));
/* Points the C's direct call at game address site, which goes to from,
 * at to instead (rc_site_to), as the Win32 boot path patches the x86.
 * 0 on success, -1 if the C has no such call. */
int rc_x64_repoint(uint32_t site, uint32_t from, uint32_t to);

/* Timer callbacks (rc_wrap_x64.c): ticks the live clock's timer thread
 * queued, run on the game thread at the next import call. */
extern volatile int rc_timer_queued;
void rc_timer_poll(void);
void rc_timer_stats(void);

/* Widescreen (rc_wide_x64.c): the view tests see the wider picture, as
 * the Win32 boot path's gdl_wide_install. */
void rc_wide_install(void);

/* Host ticks spent in the game's GetTickCount polls (its frame wait), with
 * GDL_RC_PROFILE; 0 without. */
uint64_t rc_x64_wait_ticks(void);

/* RC_TRACK_FN builds: counts the function running now (GDL_RC_SAMPLE). */
void rc_x64_sample_fn(void);

/* Kept up by the host: KeTickCount in the window. */
void rc_x64_set_tick(uint32_t ms);

void gdl_boot_log(const char *fmt, ...);

/* The host OS (rc_os_win.c, rc_os_nx.c): the window, with its usable
 * size in *size (4 GB and a little over where address space can be
 * reserved; on the Switch a smaller block, all of it memory); commit part
 * of it read-write (1 on success); the heap's lock; and ending the
 * process at once. */
uint8_t *rc_os_window(uint64_t *size);
int rc_os_commit(void *p, size_t size);
void rc_os_lock(void);
void rc_os_unlock(void);
void rc_os_exit(int code);
/* Ends the calling thread (the game's, at the stop on the Switch). */
void rc_os_thread_end(void);
/* A fast monotonic counter and its ticks per second (profiling). */
uint64_t rc_os_ticks(void);
uint64_t rc_os_tick_freq(void);

#endif /* GDL_RC_X64_H */
