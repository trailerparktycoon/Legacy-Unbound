/* What the Switch side gives the SDL platform layer (platform.c), so the
 * rest of the port never sees libnx. Each part is its own file:
 * nx_applet.c (HOME, sleep and docking), nx_rumble.c (HD rumble) and
 * nx_crash.c (the crash report). docs/switch.md has the behaviour. */
#ifndef GDL_NX_PLATFORM_H
#define GDL_NX_PLATFORM_H

#ifdef __cplusplus
extern "C" {
#endif

/* Applet events since the last gdl_nx_applet_take, as bits. libnx calls
 * the hooks from appletMainLoop, which SDL's event pump runs, so they
 * arrive on the main thread inside SDL_PollEvent. */
#define GDL_NX_FOCUS 1u  /* focus changed: read gdl_nx_focused */
#define GDL_NX_RESUME 2u /* woke from sleep */
#define GDL_NX_MODE 4u   /* docked or undocked: read gdl_nx_docked */

/* The NRO's folder on the SD card, "sdmc:/switch/gdl", and a path in it
 * ("/gdl.log"). */
extern const char gdl_nx_dir[];
const char *gdl_nx_path(const char *leaf);

void gdl_nx_applet_init(void);
void gdl_nx_applet_exit(void);
unsigned gdl_nx_applet_take(void);
int gdl_nx_focused(void);
int gdl_nx_docked(void);
/* 1280x720 handheld, 1920x1080 docked. */
void gdl_nx_screen_size(int *w, int *h);
/* After a wake from sleep: a log that went to nxlink goes on in gdl.log
 * on the SD card instead (nx_init.c). */
void gdl_nx_log_after_wake(void);

/* The CPU clock (nx_cpu.c), once the game is back in front: raised again
 * if the system lowered it. 0 if a call failed (logged). */
int gdl_nx_cpu_check(void);

/* The heap (nx_heap.c): what start-up skipped because an earlier NRO in
 * this process left it locked, and at exit what this run leaves locked,
 * in heap-exit.txt (and the log too when log_to_stdout). */
void gdl_nx_heap_log_start(void);
void gdl_nx_heap_check_exit(int log_to_stdout);

/* Both motors of the pad behind an SDL joystick instance (on the Switch
 * the instance id is the npad index), 0-65535 as XInput has them. 0 if
 * it was sent, -1 if there is no such pad. */
int gdl_nx_rumble(int joystick, unsigned low, unsigned high);
/* Once a frame: resends a running motor's value twice a second. */
void gdl_nx_rumble_frame(void);
/* Stops every motor (suspend, shutdown) without forgetting the values. */
void gdl_nx_rumble_stop(void);
void gdl_nx_rumble_resume(void);
/* The two bands' amplitudes (0-1) as sent to one actuator: scaled down
 * together when their sum would saturate it. */
void gdl_nx_rumble_mix(float *low, float *high);

/* The display's vblanks onto the clock (nx_vsync.c, gdl_clock_note_vblank)
 * from a thread of its own. Start returns 1 once it runs; stop (also run
 * at exit) ends it; after docking or undocking it moves to the screen now
 * in use. */
int gdl_nx_vsync_start(void);
void gdl_nx_vsync_stop(void);
void gdl_nx_vsync_mode_changed(void);
/* After a swap: whether more than one picture is waiting to be shown (the
 * window's own word for it), and the window's swap interval. */
int gdl_nx_two_waiting(int *interval);

#ifdef __cplusplus
}
#endif

#endif /* GDL_NX_PLATFORM_H */
