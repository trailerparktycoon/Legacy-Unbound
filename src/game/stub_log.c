/* The generated stubs' one entry (tools/scripts/switch_stubs.py): a
 * function the Switch build has no C for was called.
 *
 * Each stub logs once: its name, original Xbox address and the address it
 * was called from, on stderr (the log file or nxlink, nx_init.c), and on a
 * line of its own in missing.txt next to the log (sdmc:/switch/gdl/ on the
 * Switch, the settings folder elsewhere: gdl_run.h). Then the game stops with exit code 70, unless GDL_STUBS=continue
 * (env.txt on the Switch), when the stub returns 0 and the game carries
 * on, to collect more names in one run at the risk of a crash later.
 *
 * A stub that returns 0 can leave the game spinning: init_psx2 loops until
 * a call returns non-zero, which hung the first Switch run with nothing
 * logged after the first call. So continue mode counts calls per stub and
 * caller, and when one passes GDL_STUB_SPIN_LIMIT it logs
 * "stub X spinning at <caller>" (and a missing.txt line) and stops with
 * exit code 70 too. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __SWITCH__
#include <switch.h>
#define GDL_MISSING_FILE "sdmc:/switch/gdl/missing.txt"

/* The NRO's base: the start of the code region this function is in. The
 * first stub hit writes it as "base 0x..." in missing.txt (and the log), so
 * a caller maps to the ELF even when nothing else gives the base (hardware
 * run 26: no crash report, and no BL site matched). Lines of two fields;
 * readers of the "va name caller" lines skip them. */
static uintptr_t module_base(void)
{
    MemoryInfo mi;
    u32 pi;

    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&module_base)))
        return (uintptr_t)mi.addr;
    return 0;
}
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "gdl_run.h"
#define GDL_MISSING_FILE gdl_run_path("missing.txt")

/* The 64-bit Windows game build (docs/pc64.md): gdl.exe's load address,
 * so a caller maps to the PDB the same way. */
static uintptr_t module_base(void)
{
    return (uintptr_t)GetModuleHandleA(NULL);
}
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#define GDL_MISSING_FILE "missing.txt"

/* arm64 macOS (docs/macos.md): gdl's load address (its Mach-O header),
 * so a caller maps with atos -l the same way. */
static uintptr_t module_base(void)
{
    return (uintptr_t)_dyld_get_image_header(0);
}
#elif defined(__linux__)
#define GDL_MISSING_FILE "missing.txt"
/* 64-bit Linux (docs/linux.md): the PIE's load address (GNU ld's
 * __executable_start), so a caller maps with addr2line -e gdl as gdl+0x<offset>. */
extern char __executable_start;
static uintptr_t module_base(void)
{
    return (uintptr_t)&__executable_start;
}
#else
#include "gdl_run.h"
#define GDL_MISSING_FILE gdl_run_path("missing.txt")
static uintptr_t module_base(void)
{
    return 0;
}
#endif

#define GDL_STUB_SPIN_LIMIT 100000
#define GDL_STUB_SPIN_SLOTS 1024 /* a power of two; when full, no more are counted */

static struct {
    const int *seen; /* the stub: its own flag, so one per stub */
    const void *caller;
    unsigned long hits;
} spin[GDL_STUB_SPIN_SLOTS];

/* This call's count for the stub and caller, or 0 if the table is full. */
static unsigned long spin_count(const int *seen, const void *caller)
{
    uintptr_t h = ((uintptr_t)seen >> 2) * 31u ^ ((uintptr_t)caller >> 2);
    for (unsigned i = 0; i < GDL_STUB_SPIN_SLOTS; i++) {
        unsigned k = (unsigned)(h + i) & (GDL_STUB_SPIN_SLOTS - 1);
        if (!spin[k].seen) {
            spin[k].seen = seen;
            spin[k].caller = caller;
        }
        if (spin[k].seen == seen && spin[k].caller == caller)
            return ++spin[k].hits;
    }
    return 0;
}

/* The last stub calls (every call, not just the first per stub), for the
 * progress watchdog's report (watchdog.c). Written by whichever thread
 * calls a stub; read only when the watchdog fires. */
#define GDL_STUB_RECENT 8
static struct {
    const char *name;
    const void *caller;
} recent[GDL_STUB_RECENT];
static unsigned recent_next;
static uint32_t recent_total; /* the same size on every platform (canonical images) */

int gdl_stub_recent(int k, const char **name, const void **caller)
{
    unsigned n = recent_total < GDL_STUB_RECENT ? (unsigned)recent_total : GDL_STUB_RECENT;
    unsigned i;

    if (k < 0 || (unsigned)k >= n)
        return 0;
    i = (recent_next + GDL_STUB_RECENT - 1 - (unsigned)k) % GDL_STUB_RECENT; /* k = 0: the newest */
    *name = recent[i].name;
    *caller = recent[i].caller;
    return 1;
}

unsigned long gdl_stub_calls(void)
{
    return recent_total;
}

long gdl_stub_hit(const char *name, uint32_t va, const void *caller, int *seen)
{
    const char *mode = getenv("GDL_STUBS");
    int cont = mode && strcmp(mode, "continue") == 0;

    recent[recent_next].name = name;
    recent[recent_next].caller = caller;
    recent_next = (recent_next + 1) % GDL_STUB_RECENT;
    recent_total++;
    if (!*seen) {
        static int base_written;
        FILE *f = fopen(GDL_MISSING_FILE, "a");
        uintptr_t base = module_base();
        *seen = 1;
        fprintf(stderr, "gdl: missing function %s (0x%08X), called from %p (+0x%llx)%s\n", name,
                (unsigned)va, caller, (unsigned long long)((uintptr_t)caller - base),
                cont ? "; continuing (GDL_STUBS=continue)" : ", stopping");
        fflush(stderr);
        if (f) {
            if (!base_written && base) {
                fprintf(f, "base 0x%llx\n", (unsigned long long)base);
                base_written = 1;
            }
            fprintf(f, "0x%08X %s %p\n", (unsigned)va, name, caller);
            fclose(f);
        }
    }
    if (!cont)
        exit(70);
    if (spin_count(seen, caller) > GDL_STUB_SPIN_LIMIT) {
        FILE *f = fopen(GDL_MISSING_FILE, "a");
        fprintf(stderr, "gdl: stub %s spinning at %p (over %d calls from there), stopping\n",
                name, caller, GDL_STUB_SPIN_LIMIT);
        fflush(stderr);
        if (f) {
            fprintf(f, "0x%08X %s %p spinning\n", (unsigned)va, name, caller);
            fclose(f);
        }
        exit(70);
    }
    return 0;
}
