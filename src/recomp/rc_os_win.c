/* Windows side of rc_x64.c: the window's address space and the heap's
 * lock. Kept apart so rc_x64.c can include the XDK headers. */
#include "rc_x64.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdlib.h>

static CRITICAL_SECTION lock;
static LONG lock_ready;

/* All 4 GB, and a little over for accesses that start just below the
 * top; memory is committed as it is used. */
uint8_t *rc_os_window(uint64_t *size)
{
    /* GDL_RC_WINDOW_MB: use only that much of it, as the Switch does. */
    const char *mb = getenv("GDL_RC_WINDOW_MB");
    *size = mb && atoi(mb) > 0 ? (uint64_t)atoi(mb) << 20 : (uint64_t)1 << 32;
    return VirtualAlloc(NULL, ((SIZE_T)1 << 32) + 0x10000, MEM_RESERVE, PAGE_NOACCESS);
}

int rc_os_commit(void *p, size_t size)
{
    return VirtualAlloc(p, size, MEM_COMMIT, PAGE_READWRITE) != NULL;
}

void rc_os_lock(void)
{
    if (!lock_ready) {
        InitializeCriticalSection(&lock);
        lock_ready = 1;
    }
    EnterCriticalSection(&lock);
}

void rc_os_unlock(void)
{
    LeaveCriticalSection(&lock);
}

void rc_os_exit(int code)
{
    TerminateProcess(GetCurrentProcess(), (UINT)code);
}

void rc_os_thread_end(void)
{
    ExitThread(0);
}

uint64_t rc_os_ticks(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (uint64_t)t.QuadPart;
}

uint64_t rc_os_tick_freq(void)
{
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return (uint64_t)f.QuadPart;
}
