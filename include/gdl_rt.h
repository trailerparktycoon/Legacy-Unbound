/* GDL_RENDER_THREAD: the GL work on a thread of its own (src/platform/gl/rt.c,
 * docs/render-thread.md). */
#ifndef GDL_RT_H
#define GDL_RT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*GdlRtFn)(void *arg);

/* GDL_RENDER_THREAD=1 asked for it (and nothing rules it out). */
int gdl_rt_wanted(void);
/* The render thread holds the GL context. */
int gdl_rt_engaged(void);
/* The calling thread is the render thread. */
int gdl_rt_here(void);
/* Engaged, and called from another thread: GL work must be posted. */
int gdl_rt_posting(void);

/* From the main thread at a frame end: the render thread takes the context
 * (started the first time). */
void gdl_rt_engage(void *sdl_window, void *gl_context);
/* Waits for the queue to empty and takes the context back to this thread.
 * Code outside the GL backend calls it before using GL itself. */
void gdl_rt_release(void);
/* At the end, before the GL context and the window go: drains the queue
 * (from the producer; from another thread what is left is dropped), takes
 * the context back and joins the render thread and its helpers. GL then
 * runs on the calling thread, and the render thread doesn't start again. */
void gdl_rt_stop(void);
/* Waits until the render thread has run everything posted. */
void gdl_rt_sync(void);

/* fn(copy of arg's n bytes) on the render thread, later, in order. */
void gdl_rt_post(GdlRtFn fn, const void *arg, uint32_t n);
/* The same, and the render thread told now, not once a batch fills or
 * the frame ends: for GDL_INTERPOLATE's held frame, which goes to the
 * screen half way through the frame (platform.c). */
void gdl_rt_post_now(GdlRtFn fn, const void *arg, uint32_t n);
/* The same in two steps, for a command built in place: n payload bytes,
 * then commit with the size alloc gave. */
void *gdl_rt_alloc(uint32_t n, uint32_t *size);
void gdl_rt_commit(void *payload, uint32_t size, GdlRtFn fn);
/* fn(arg) on the render thread, waiting for it; directly when not posting. */
void gdl_rt_call(GdlRtFn fn, void *arg);
/* A frame's end (arg at most 64 bytes): waits until the frame before has
 * run, then posts this one. */
void gdl_rt_frame(GdlRtFn fn, const void *arg, uint32_t n);
/* All the main thread's waits for the render thread so far, in us
 * (GDL_NETSTATE_BENCH counts them as waits, not work). */
uint64_t gdl_rt_wait_us(void);
/* Of those, the ones for the frame before (gdl_rt_frame). */
uint64_t gdl_rt_frame_wait_us(void);
/* On the render thread: its work so far in us, this command's included. The
 * thread's CPU time where the host has it (the Switch), as a command may
 * wait inside GL for a picture to draw in (16.6 ms a frame in A1); else its
 * time in commands. */
uint64_t gdl_rt_busy_us(void);
/* The Switch: the core neither the game's thread nor the render thread is
 * on, for interpolation's helper; -1 when there is none (or elsewhere). */
int gdl_interp_helper_core(void);
/* GDL_RT_STATS: the command not to time one by one (the draws). */
void gdl_rt_stats_skip(GdlRtFn fn);
/* Every 300 frames: the waits. */
void gdl_rt_report(void);

#ifdef __cplusplus
}
#endif

#endif
