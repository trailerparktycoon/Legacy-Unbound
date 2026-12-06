/* gdl_sleep_us: a sleep finer than SDL_Delay's whole milliseconds, for the
 * frame wait's sleep (src/platform/xdk/xapi/timer.c, GDL_FRAME_SLEEP), and
 * gdl_process_cpu_us, the process's CPU time for GDL_FRAME_STATS. */
#include "gdl_platform.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

/* A high-resolution waitable timer (Windows 10 1803 on) wakes within a
 * fraction of a millisecond. Before it, the system timer runs at 1 ms
 * (timeBeginPeriod, from winmm, found at run time) and Sleep rounds up to
 * the next of its ticks. */
static HANDLE timer;
static int timer_tried;

static void sleep_init(void)
{
    timer_tried = 1;
    timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) {
        HMODULE winmm = LoadLibraryA("winmm.dll");
        typedef UINT(WINAPI * period_fn)(UINT);
        period_fn begin = winmm ? (period_fn)(void *)GetProcAddress(winmm, "timeBeginPeriod") : NULL;
        if (begin)
            begin(1);
    }
}

void gdl_sleep_us(uint64_t us)
{
    if (!timer_tried)
        sleep_init();
    if (timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)(us * 10u); /* relative, in 100 ns */
        if (SetWaitableTimerEx(timer, &due, 0, NULL, NULL, NULL, 0)) {
            WaitForSingleObject(timer, INFINITE);
            return;
        }
    }
    Sleep((DWORD)(us / 1000u));
}

uint64_t gdl_process_cpu_us(void)
{
    FILETIME c, e, k, u;
    ULARGE_INTEGER a, b;

    if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u))
        return 0;
    a.LowPart = k.dwLowDateTime;
    a.HighPart = k.dwHighDateTime;
    b.LowPart = u.dwLowDateTime;
    b.HighPart = u.dwHighDateTime;
    return (a.QuadPart + b.QuadPart) / 10u;
}

#elif defined(__SWITCH__)
#include <switch.h>

void gdl_sleep_us(uint64_t us)
{
    svcSleepThread((s64)us * 1000);
}

uint64_t gdl_process_cpu_us(void)
{
    return 0;
}

#else
#include <errno.h>
#include <sys/resource.h>
#include <time.h>

void gdl_sleep_us(uint64_t us)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(us / 1000000u);
    ts.tv_nsec = (long)(us % 1000000u) * 1000;
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR)
        ;
}

uint64_t gdl_process_cpu_us(void)
{
    struct rusage ru;

    if (getrusage(RUSAGE_SELF, &ru) != 0)
        return 0;
    return (uint64_t)ru.ru_utime.tv_sec * 1000000u + (uint64_t)ru.ru_utime.tv_usec +
           (uint64_t)ru.ru_stime.tv_sec * 1000000u + (uint64_t)ru.ru_stime.tv_usec;
}
#endif
