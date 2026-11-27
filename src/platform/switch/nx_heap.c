/* The heap for gdl.nro, and a check of it at start and at exit.
 *
 * Under hbloader an NRO's exit returns to the loader in the same process,
 * and the next NRO started from the Homebrew Menu gets the same heap
 * memory again. Anything the first run left with the kernel or a system
 * service keeps its pages: a transfer memory never closed (sockets, audio,
 * the GPU's nvidia service each make one from heap memory), a thread
 * stack never unmapped. Those pages stay unwritable (or shared with a
 * device) in the process. The second gdl.nro's malloc then faulted the
 * first time it wrote one (seen on the test Switch, 2026-11-26: a second launch in
 * the same Homebrew Menu session crashed in malloc, a fresh session
 * worked).
 *
 * libnx's own __libnx_initheap is weak. This one takes the same memory
 * (hbloader's heap, else svcSetHeapSize as libnx does) and hands newlib
 * the longest run of it that is plain read-write memory, skipping what an
 * earlier NRO left locked, so the game still starts. Start-up logs what
 * was skipped. At exit, after the port has released what it set up, the
 * heap is checked again and any page still locked is written to
 * sdmc:/switch/gdl/heap-exit.txt (and logged when the log is the SD
 * card's), which names what this run leaks to the next. docs/switch.md,
 * "Starting again from the Homebrew Menu". */
#include <switch.h>

#include "nx_platform.h"

#include <stdio.h>
#include <string.h>

#define MAX_RANGES 16

typedef struct {
    u64 addr, size;
    u32 type, attr, perm, ipc, dev;
} Range;

static u64 heap_lo, heap_hi;   /* what the loader (or the kernel) gave */
static u64 used_lo, used_hi;   /* what newlib got */
static Range start_bad[MAX_RANGES];
static int start_nbad, start_more;

/* Pages the process can't safely write: not read-write, or still held
 * by a transfer memory, a device mapping or an uncached mapping. */
static int bad(const MemoryInfo *mi)
{
    return (mi->perm & Perm_Rw) != Perm_Rw ||
           (mi->attr & (MemAttr_IsBorrowed | MemAttr_IsDeviceMapped | MemAttr_IsUncached)) != 0;
}

/* The not-plain ranges in [lo, hi), up to max of them; returns how many
 * there were in all. *best_lo and *best_hi get the longest clean run. */
static int scan(u64 lo, u64 hi, Range *out, int max, u64 *best_lo, u64 *best_hi)
{
    u64 a = lo, run = lo;
    int n = 0;

    *best_lo = *best_hi = lo;
    while (a < hi) {
        MemoryInfo mi;
        u32 pi;
        u64 end;

        if (R_FAILED(svcQueryMemory(&mi, &pi, a)) || mi.size == 0)
            break;
        end = mi.addr + mi.size;
        if (end > hi || end <= a)
            end = hi;
        if (bad(&mi)) {
            if (n < max) {
                out[n].addr = a;
                out[n].size = end - a;
                out[n].type = mi.type;
                out[n].attr = mi.attr;
                out[n].perm = mi.perm;
                out[n].ipc = mi.ipc_refcount;
                out[n].dev = mi.device_refcount;
            }
            n++;
            if (a - run > *best_hi - *best_lo) {
                *best_lo = run;
                *best_hi = a;
            }
            run = end;
        }
        a = end;
    }
    if (hi - run > *best_hi - *best_lo) {
        *best_lo = run;
        *best_hi = hi;
    }
    return n;
}

void __libnx_initheap(void)
{
    extern char *fake_heap_start;
    extern char *fake_heap_end;
    void *addr = NULL;
    size_t size = 0;

    /* As libnx's: the loader's heap, else as much as the process may have
     * less 2 MB (or __nx_heap_size). */
    if (envHasHeapOverride()) {
        addr = envGetHeapOverrideAddr();
        size = envGetHeapOverrideSize();
    } else {
        extern size_t __nx_heap_size; /* libnx's, 0 unless a program sets it */
        size_t want = __nx_heap_size;
        if (want == 0) {
            u64 avail = 0, used = 0;
            svcGetInfo(&avail, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
            svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
            if (avail > used + 0x200000)
                want = (avail - used - 0x200000) & ~(size_t)0x1FFFFF;
            if (want == 0)
                want = 0x2000000 * 16;
        }
        if (R_FAILED(svcSetHeapSize(&addr, want)))
            diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_HeapAllocFailed));
        size = want;
    }
    heap_lo = used_lo = (u64)(uintptr_t)addr;
    heap_hi = used_hi = heap_lo + size;
    /* Nothing of this NRO's is running yet, so any page not plain here was
     * left by an earlier one. */
    start_nbad = scan(heap_lo, heap_hi, start_bad, MAX_RANGES, &used_lo, &used_hi);
    if (start_nbad > MAX_RANGES) {
        start_more = start_nbad - MAX_RANGES;
        start_nbad = MAX_RANGES;
    }
    /* Never less than 64 MB: then the libnx default, and the old crash,
     * is no worse than what is left. */
    if (start_nbad && used_hi - used_lo < 0x4000000) {
        used_lo = heap_lo;
        used_hi = heap_hi;
    }
    fake_heap_start = (char *)(uintptr_t)used_lo;
    fake_heap_end = (char *)(uintptr_t)used_hi;
}

static void put_range(FILE *f, const char *tag, const Range *r)
{
    fprintf(f, "gdl: heap: %s %016llX-%016llX (%llu KB) type 0x%X attr 0x%X perm 0x%X ipc %u dev %u\n", tag,
            (unsigned long long)r->addr, (unsigned long long)(r->addr + r->size),
            (unsigned long long)(r->size >> 10), (unsigned)r->type, (unsigned)r->attr, (unsigned)r->perm,
            (unsigned)r->ipc, (unsigned)r->dev);
}

/* Start-up (nx_init.c, once the log is open). */
void gdl_nx_heap_log_start(void)
{
    if (!heap_lo)
        return; /* libnx's own __libnx_initheap ran: not linked by name */
    if (!start_nbad) {
        printf("gdl: heap: %llu MB at %016llX, all clean (%s)\n", (unsigned long long)((heap_hi - heap_lo) >> 20),
               (unsigned long long)heap_lo, envHasHeapOverride() ? "loader's heap" : "own heap");
        return;
    }
    printf("gdl: heap: %d range(s) of the loader's heap were still locked by an earlier NRO (a second launch "
           "in the same Homebrew Menu session):\n", start_nbad + start_more);
    for (int i = 0; i < start_nbad; i++)
        put_range(stdout, "left locked", &start_bad[i]);
    if (start_more)
        printf("gdl: heap: ... and %d more\n", start_more);
    printf("gdl: heap: using %llu of %llu MB, %016llX-%016llX\n", (unsigned long long)((used_hi - used_lo) >> 20),
           (unsigned long long)((heap_hi - heap_lo) >> 20), (unsigned long long)used_lo,
           (unsigned long long)used_hi);
    fflush(stdout);
}

/* The very end (nx_init.c's userAppExit, after the port's own clean-up):
 * what this run leaves locked for the next NRO in the same process. The
 * ranges the start skipped are listed again if still locked. */
void gdl_nx_heap_check_exit(int log_to_stdout)
{
    Range r[MAX_RANGES];
    u64 lo, hi;
    int n, shown;
    FILE *f;

    if (!heap_lo)
        return;
    n = scan(heap_lo, heap_hi, r, MAX_RANGES, &lo, &hi);
    shown = n < MAX_RANGES ? n : MAX_RANGES;
    f = fopen(gdl_nx_path("/heap-exit.txt"), "w");
    if (f) {
        fprintf(f, "gdl: heap at exit: %d locked range(s) in %016llX-%016llX\n", n, (unsigned long long)heap_lo,
                (unsigned long long)heap_hi);
        for (int i = 0; i < shown; i++)
            put_range(f, "still locked", &r[i]);
        fclose(f);
    }
    if (log_to_stdout) {
        printf("gdl: heap at exit: %d locked range(s)%s\n", n, n ? " (sdmc heap-exit.txt lists them)" : "");
        for (int i = 0; i < shown; i++)
            put_range(stdout, "still locked", &r[i]);
        fflush(stdout);
    }
}
