/* The CPU clock for gdl.nro, as gdlrc.nro sets it (src/recomp/rc_os_nx.c):
 * 1785 MHz, the rate the system's own boost mode uses, while the game runs,
 * and the clock it found at exit. At the stock 1020 MHz busy scenes miss
 * the 33.3 ms frame. cpu_boost = 0 under [switch] in gdl.ini (or
 * GDL_NX_CPU_BOOST=0) leaves the clock alone; GDL_NX_CPU_MHZ picks another
 * rate (up to 1785; 0 is off too). */
#include "nx_platform.h"

#include "gdl_platform.h"

#include <switch.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
