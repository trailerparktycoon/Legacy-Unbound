/* The CPU clock for gdl.nro: 1785 MHz, the rate the system's own boost
 * mode uses, while the game runs, and the clock it found at exit. At the stock 1020 MHz busy scenes miss
 * the 33.3 ms frame. cpu_boost = 0 under [switch] in gdl.ini (or
 * GDL_NX_CPU_BOOST=0) leaves the clock alone; GDL_NX_CPU_MHZ picks another
 * rate (up to 1785; 0 is off too). The system puts its own clock back at
 * HOME, so platform.c has it checked whenever the game comes back. */
#include "nx_platform.h"

#include "gdl_platform.h"

#include <switch.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ClkrstSession cpu_clock;
static u32 cpu_was, cpu_want; /* Hz: found at the start, and the game's */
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

/* Sets the game's clock again if the system has lowered it; a higher one
 * (a player's own overclock) stays. cpu_was stays too: the exit gives back
 * the clock from before the game. 0 if a call failed, which only costs
 * speed. */
int gdl_nx_cpu_check(void)
{
    u32 found = 0, now = 0;
    Result rc;

    if (!cpu_set)
        return 1; /* the boost is off, or never worked */
    rc = clkrstGetClockRate(&cpu_clock, &found);
    if (R_SUCCEEDED(rc) && found >= cpu_want)
        return 1;
    if (R_SUCCEEDED(rc))
        rc = clkrstSetClockRate(&cpu_clock, cpu_want);
    if (R_FAILED(rc)) {
        printf("gdl: the CPU clock can't be set again (0x%X); found %u MHz\n", (unsigned)rc,
               found / 1000000u);
        return 0;
    }
    clkrstGetClockRate(&cpu_clock, &now);
    printf("gdl: CPU clock %u MHz again (found %u)\n", now / 1000000u, found / 1000000u);
    return 1;
}

void gdl_nx_cpu_boost(void)
{
    const char *v = getenv("GDL_NX_CPU_MHZ"), *on = gdl_setting("GDL_NX_CPU_BOOST");
    u32 mhz, now = 0;

    if (v && *v)
        mhz = (u32)strtoul(v, NULL, 10);
    else
        mhz = on && strcmp(on, "0") == 0 ? 0 : 1785;
    if (!mhz) {
        printf("gdl: CPU boost off; the clock stays as it is\n");
        return;
    }
    if (mhz > 1785)
        mhz = 1785;
    if (R_FAILED(clkrstInitialize())) {
        printf("gdl: no clkrst; the CPU stays at its clock\n");
        return;
    }
    if (R_FAILED(clkrstOpenSession(&cpu_clock, PcvModuleId_CpuBus, 3))) {
        clkrstExit();
        printf("gdl: can't open the CPU clock; it stays as it is\n");
        return;
    }
    clkrstGetClockRate(&cpu_clock, &cpu_was);
    if (R_SUCCEEDED(clkrstSetClockRate(&cpu_clock, mhz * 1000000u))) {
        cpu_set = 1;
        cpu_want = mhz * 1000000u;
        atexit(cpu_restore);
    }
    clkrstGetClockRate(&cpu_clock, &now);
    printf("gdl: CPU clock %u MHz (was %u)\n", now / 1000000u, cpu_was / 1000000u);
    fflush(stdout);
    if (!cpu_set) {
        clkrstCloseSession(&cpu_clock);
        clkrstExit();
    }
}
