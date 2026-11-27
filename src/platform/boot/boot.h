/* gdlhost.dll internals: the boot path that runs the game's own x86 code
 * (docs/boot.md). Host code only; never included by game or XDK headers. */
#ifndef GDL_BOOT_H
#define GDL_BOOT_H

#include <stdint.h>

/* Written by tools/scripts/gen_boot.py into gdlboot.exe; field order is the
 * generator's. Addresses are the game's own (the image is at its XBE base). */
typedef struct GdlBootInfo {
    uint32_t magic;          /* GDL_BOOT_MAGIC */
    uint32_t version;        /* GDL_BOOT_VERSION */
    void **slots;            /* one per import, filled from gdl_import_fns */
    uint32_t nslots;
    uint32_t kernel_thunks;  /* the XBE's kernel thunk table */
    uint32_t fpinit;         /* __cinit's floating-point init pointer, or 0 */
    uint32_t xi_a, xi_z;     /* C initialisers */
    uint32_t xc_a, xc_z;     /* C++ constructors */
    void (__cdecl *main)(int, int, int);
    uint32_t image_lo, image_hi;
    const uint32_t *redirect_sites;  /* pairs: site VA, redirect index */
    uint32_t nredirect_sites;
} GdlBootInfo;

#define GDL_BOOT_MAGIC 0x474C4442u
#define GDL_BOOT_VERSION 2u

/* Logging to stderr, prefixed "boot: ". */
void gdl_boot_log(const char *fmt, ...);

/* The fixed clock: microseconds of game time. Every read moves it on by
 * 1 us so polling loops end; each frame moves it to the next 1/60 s. */
uint64_t gdl_boot_us(void);

/* Called by the frame boundary (D3DDevice_Swap): counts the frame, runs
 * the frame hooks and stops the run after GDL_FRAMES frames. */
void gdl_boot_frame(void);
uint32_t gdl_boot_frames(void);

/* Timer callbacks (timeSetEvent) run from gdl_boot_frame. */
typedef void (__stdcall *GdlTimeProc)(uint32_t id, uint32_t msg, uint32_t user,
                                      uint32_t dw1, uint32_t dw2);
uint32_t gdl_boot_add_timer(uint32_t delay_ms, GdlTimeProc proc, uint32_t user, uint32_t flags);

/* Level warp, player watch and health lock (autorun.c, docs/autorun.md),
 * run at each frame end with the frame's number. */
void gdl_autorun_frame(uint32_t frame);

/* Widescreen (wide.c): points the game's view tests at the wider picture
 * the gfx lane draws. Installed before the game starts when GDL_ASPECT can
 * widen it; does nothing while the picture is 4:3. */
void gdl_wide_install(void);

/* Prints the stub and frame summary and exits the process. */
void gdl_boot_exit(int code, const char *why);

#endif /* GDL_BOOT_H */
