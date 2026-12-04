/* The game's fatal-error screen, for the native builds.
 *
 * FatalErrorC and FatalErrorf (code/mb/ml_error.c) hand their text to
 * bulletproof_printf, which on the console drew it on a bare screen, and
 * then call pbErrorDie, which never returns. The decomp's
 * bulletproof_printf is the PS2 one and isn't built (pb_error.c, #if 0),
 * so on hardware run 15 the game reached FatalErrorC, the generated stub
 * swallowed the text and the console sat on a black screen.
 *
 * This one logs the text and the call chain (frame pointers: the build
 * has -fno-omit-frame-pointer) on stderr and in fatal.txt next to the log
 * (sdmc:/switch/gdl/ on the Switch), then stops with exit code 71, so a run
 * ends with the reason instead of a hang. On the Switch each address is
 * also given as an offset from the NRO's start, for addr2line on gdl.elf.
 * EmergencyMessageBox, fakeps2's file-error loop, does the same with 72. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef __SWITCH__
#include <switch.h>
#define GDL_FATAL_FILE "sdmc:/switch/gdl/fatal.txt"

/* The NRO's base: the start of the code region this function is in, as
 * nx_crash.c finds it. (A weak __start__ resolved to 0 in the NRO, so run
 * 20's offsets came out as raw addresses.) */
static uintptr_t module_base(void)
{
    MemoryInfo mi;
    u32 pi;

    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&module_base)))
        return (uintptr_t)mi.addr;
    return 0;
}
#define GDL_MODULE_BASE module_base()
#elif defined(_WIN32)
/* The 64-bit Windows game build (docs/pc64.md): offsets from gdl.exe's
 * load address, for the PDB. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "gdl_run.h"
#define GDL_FATAL_FILE gdl_run_path("fatal.txt")
#define GDL_MODULE_BASE ((uintptr_t)GetModuleHandleA(NULL))
#elif defined(__APPLE__)
/* The macOS game build (docs/macos.md): offsets from the executable's
 * Mach-O header, as mac_crash.c gives them (atos -l 0x100000000). */
#include <mach-o/ldsyms.h>
#define GDL_FATAL_FILE "fatal.txt"
#define GDL_MODULE_BASE ((uintptr_t)&_mh_execute_header)
#elif defined(__linux__)
/* The Linux game build (docs/linux.md): offsets from gdl's load address
 * (a PIE), for addr2line on the unstripped gdl. */
extern char __executable_start[];
#define GDL_FATAL_FILE "fatal.txt"
#define GDL_MODULE_BASE ((uintptr_t)__executable_start)
#else
#include "gdl_run.h"
#define GDL_FATAL_FILE gdl_run_path("fatal.txt")
#define GDL_MODULE_BASE ((uintptr_t)0)
#endif

#define GDL_FATAL_FRAMES 8

/* The build's version for tools/symbolize.py: entry.c sets it from
 * gdl_version() (src/update/update_version.c) at start. This file can't
 * call that itself: gdl_game_link links it without gdl_update, and weak
 * references to an undefined symbol don't link on macOS. Defined in
 * fatal_version.c, so entry.c's reference never pulls this object in. */
extern const char *gdl_fatal_version;
#define GDL_FATAL_VERSION() (gdl_fatal_version ? gdl_fatal_version : "unknown")

#ifdef _MSC_VER
/* MSVC keeps no frame pointers on x64, so the chain comes from the unwind
 * data instead, starting at the same frame: fatal's caller's caller. */
#define GDL_FRAME_ADDRESS NULL
#define GDL_NOINLINE __declspec(noinline)

GDL_NOINLINE static void put_frames(FILE *f, void *const *fp)
{
    void *ret[GDL_FATAL_FRAMES];
    int i, n = RtlCaptureStackBackTrace(2, GDL_FATAL_FRAMES, ret, NULL);

    (void)fp;
    for (i = 0; i < n; i++)
        fprintf(f, "gdl: fatal:   #%d %p (+0x%llx)\n", i, ret[i],
                (unsigned long long)((uintptr_t)ret[i] - GDL_MODULE_BASE));
}
#else
#define GDL_FRAME_ADDRESS __builtin_frame_address(0)
#define GDL_NOINLINE

GDL_NOINLINE static void put_frames(FILE *f, void *const *fp)
{
    int i;

    for (i = 0; i < GDL_FATAL_FRAMES && fp; i++) {
        uintptr_t ret = (uintptr_t)fp[1];

        if (!ret)
            break;
        fprintf(f, "gdl: fatal:   #%d %p (+0x%llx)\n", i, (void *)ret,
                (unsigned long long)(ret - GDL_MODULE_BASE));
        if ((void *const *)fp[0] <= fp) /* the chain only goes up the stack */
            break;
        fp = (void *const *)fp[0];
    }
}
#endif

GDL_NOINLINE static void fatal(const char *what, const char *msg, void *const *fp, int code)
{
    FILE *f = fopen(GDL_FATAL_FILE, "w");

    fprintf(stderr, "gdl: fatal: %s: %s\n", what, msg ? msg : "(null)");
    fprintf(stderr, "gdl: fatal: version %s\n", GDL_FATAL_VERSION());
    put_frames(stderr, fp);
    fflush(stderr);
    if (f) {
        fprintf(f, "%s: %s\n", what, msg ? msg : "(null)");
        fprintf(f, "version %s\n", GDL_FATAL_VERSION());
        put_frames(f, fp);
        fclose(f);
    }
    exit(code);
}

void bulletproof_printf(const char *msg)
{
    fatal("the game stopped with an error", msg, (void *const *)GDL_FRAME_ADDRESS, 71);
}

/* fakeps2's file calls (sceOpen and the rest, code/fakeps2/fakelib.c) call
 * this in an endless loop when a file won't open: on the console it put up
 * a message box. Here it logs the message and the call chain and stops
 * with exit code 72 (hardware run 19 spun in it). gdl_fopen logs which
 * file failed just before. */
void EmergencyMessageBox(char *msg)
{
    fatal("EmergencyMessageBox", msg, (void *const *)GDL_FRAME_ADDRESS, 72);
}
