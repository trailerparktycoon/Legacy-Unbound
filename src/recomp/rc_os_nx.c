/* Switch side of rc_x64.c (docs/recomp.md). Horizon can't reserve address
 * space and commit it later, so the window is one block of memory, smaller
 * than 4 GB: the game's image, stack and heap all sit in its low part
 * (the heap stops at its end), and the handle and trap ranges above are
 * never read through. The Xbox had 64 MB in all. */
#include "rc_x64.h"

#include "gdl_platform.h"

#include <switch.h>

#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#define WINDOW_SIZE (256u << 20)

static Mutex lock;

/* The CPU runs at 1785 MHz (the rate the system's own boost mode uses)
 * while gdlrc runs, and goes back at the end: at the stock 1020 MHz the
 * game can't keep its 29.4 fps. The setting cpu_boost = 0 in gdl.ini
 * ([switch]) or GDL_NX_CPU_BOOST=0 leaves the clock alone; GDL_NX_CPU_MHZ
 * picks another rate (up to 1785; 0 is off too). */
static ClkrstSession cpu_clock;
static u32 cpu_was;
static int cpu_set;

static void cpu_restore(void)
{
    if (cpu_set) {
        clkrstSetClockRate(&cpu_clock, cpu_was);
        clkrstCloseSession(&cpu_clock);
        clkrstExit();
        cpu_set = 0;
    }
}

static void cpu_boost(void)
{
    const char *v = getenv("GDL_NX_CPU_MHZ"), *on = gdl_setting("GDL_NX_CPU_BOOST");
    u32 mhz, now = 0;
    if (v && *v)
        mhz = (u32)strtoul(v, NULL, 10);
    else
        mhz = on && strcmp(on, "0") == 0 ? 0 : 1785;
    if (!mhz) {
        gdl_boot_log("recomp: CPU boost off; the clock stays as it is");
        return;
    }
    if (mhz > 1785)
        mhz = 1785;
    if (R_FAILED(clkrstInitialize())) {
        gdl_boot_log("recomp: no clkrst; the CPU stays at its clock");
        return;
    }
    if (R_FAILED(clkrstOpenSession(&cpu_clock, PcvModuleId_CpuBus, 3))) {
        clkrstExit();
        gdl_boot_log("recomp: can't open the CPU clock; it stays as it is");
        return;
    }
    clkrstGetClockRate(&cpu_clock, &cpu_was);
    if (R_SUCCEEDED(clkrstSetClockRate(&cpu_clock, mhz * 1000000u))) {
        cpu_set = 1;
        atexit(cpu_restore);
    }
    clkrstGetClockRate(&cpu_clock, &now);
    gdl_boot_log("recomp: CPU clock %u MHz (was %u)", now / 1000000u, cpu_was / 1000000u);
    if (!cpu_set) {
        clkrstCloseSession(&cpu_clock);
        clkrstExit();
    }
}

uint8_t *rc_os_window(uint64_t *size)
{
    cpu_boost();
    uint8_t *p;
    gdl_boot_log("recomp: allocating the %u MB window", WINDOW_SIZE >> 20);
    p = memalign(0x10000, WINDOW_SIZE + 0x10000);
    gdl_boot_log("recomp: window at %p; clearing it", (void *)p);
    if (!p)
        return NULL;
    memset(p, 0, WINDOW_SIZE + 0x10000);
    mutexInit(&lock);
    *size = WINDOW_SIZE;
    return p;
}

int rc_os_commit(void *p, size_t size)
{
    (void)p;
    (void)size;
    return 1;  /* all of it is memory already */
}

void rc_os_lock(void)
{
    mutexLock(&lock);
}

void rc_os_unlock(void)
{
    mutexUnlock(&lock);
}

void rc_os_exit(int code)
{
    exit(code);  /* userAppExit writes exit-state.txt and closes the log */
}

void rc_os_thread_end(void)
{
    threadExit();
}

uint64_t rc_os_ticks(void)
{
    return armGetSystemTick();
}

uint64_t rc_os_tick_freq(void)
{
    return armGetSystemTickFreq();
}
