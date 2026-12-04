/* GDL_PROFILE=1 (64-bit Windows builds): a sampling profile of the game's
 * main thread in play (docs/render-thread.md, "Where the main core goes").
 *
 * A thread wakes about every millisecond, suspends the main thread, takes
 * its call stack with RtlVirtualUnwind (which allocates nothing, so the
 * suspended thread's locks don't matter) and lets it go. Only samples
 * while the game is in play (main_state 9) are kept. At exit each address
 * is put to its function with dbghelp, and the functions with the most
 * samples are printed: inclusive (on the stack at all) and exclusive (at
 * the top). GDL_PROFILE=<N> prints N of each (default 40). */
#ifdef _WIN64
#include <windows.h>
#include <dbghelp.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int lbl_00BCDF8C; /* the game's main_state: 9 in play */

#define DEPTH 48
#define MAXS 400000

typedef struct Sample {
    uint8_t n;
    DWORD64 pc[DEPTH];
} Sample;

static Sample *samples;
static volatile LONG nsamples;
static volatile LONG stop;
static unsigned taken, skipped;
static HANDLE main_thread, prof_thread;
static int show = 40;

static DWORD WINAPI sampler(LPVOID arg)
{
    (void)arg;
    timeBeginPeriod(1);
    while (!stop) {
        CONTEXT c;
        Sample *s;
        int k = 0;

        Sleep(1);
        if (nsamples >= MAXS)
            break;
        if (lbl_00BCDF8C != 9) {
            skipped++;
            continue;
        }
        if (SuspendThread(main_thread) == (DWORD)-1)
            break;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        if (GetThreadContext(main_thread, &c)) {
            s = &samples[nsamples];
            while (k < DEPTH && c.Rip) {
                DWORD64 base = 0;
                PRUNTIME_FUNCTION f;
                s->pc[k++] = c.Rip;
                f = RtlLookupFunctionEntry(c.Rip, &base, NULL);
                if (!f) {
                    /* A leaf: the return address is at the stack pointer. */
                    c.Rip = *(DWORD64 *)c.Rsp;
                    c.Rsp += 8;
                } else {
                    void *hd = NULL;
                    DWORD64 est = 0;
                    RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &hd, &est, NULL);
                }
            }
            s->n = (uint8_t)k;
            nsamples++;
            taken++;
        }
        ResumeThread(main_thread);
    }
    timeEndPeriod(1);
    return 0;
}

typedef struct Fn {
    DWORD64 addr;
    unsigned incl, excl;
    char name[96];
} Fn;

static Fn *fns;
static size_t nfns, capfns;

static size_t fn_of(DWORD64 pc)
{
    char buf[sizeof(SYMBOL_INFO) + 256];
    SYMBOL_INFO *sym = (SYMBOL_INFO *)buf;
    DWORD64 disp = 0, a = pc;
    size_t i;

    memset(buf, 0, sizeof(buf));
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    if (SymFromAddr(GetCurrentProcess(), pc, &disp, sym))
        a = sym->Address;
    for (i = 0; i < nfns; i++)
        if (fns[i].addr == a)
            return i;
    if (nfns == capfns) {
        capfns = capfns ? capfns * 2 : 1024;
        fns = (Fn *)realloc(fns, capfns * sizeof(Fn));
    }
    memset(&fns[nfns], 0, sizeof(Fn));
    fns[nfns].addr = a;
    if (a != pc || disp == 0)
        snprintf(fns[nfns].name, sizeof(fns[nfns].name), "%s", sym->Name);
    else
        snprintf(fns[nfns].name, sizeof(fns[nfns].name), "?%llx", (unsigned long long)pc);
    return nfns++;
}

/* Addresses to functions, memoised by address. */
typedef struct Memo {
    DWORD64 pc;
    size_t fn;
} Memo;

static Memo *memo;
static size_t memo_cap;

static size_t lookup(DWORD64 pc)
{
    size_t h = (size_t)((pc * 0x9E3779B97F4A7C15ull) >> 40) & (memo_cap - 1);
    while (memo[h].pc && memo[h].pc != pc)
        h = (h + 1) & (memo_cap - 1);
    if (!memo[h].pc) {
        memo[h].pc = pc;
        memo[h].fn = fn_of(pc);
    }
    return memo[h].fn;
}

static int by_incl(const void *a, const void *b)
{
    return (int)((const Fn *)b)->incl - (int)((const Fn *)a)->incl;
}

static int by_excl(const void *a, const void *b)
{
    return (int)((const Fn *)b)->excl - (int)((const Fn *)a)->excl;
}

static void report(void)
{
    LONG n, i;
    int k, j;
    size_t *seen;

    stop = 1;
    if (prof_thread)
        WaitForSingleObject(prof_thread, 2000);
    n = nsamples;
    if (!n)
        return;
    memo_cap = 1 << 16;
    memo = (Memo *)calloc(memo_cap, sizeof(Memo));
    seen = (size_t *)malloc(DEPTH * sizeof(size_t));
    for (i = 0; i < n; i++) {
        Sample *s = &samples[i];
        int m = 0;
        for (k = 0; k < s->n; k++) {
            size_t f = lookup(s->pc[k]);
            int dup = 0;
            if (k == 0)
                fns[f].excl++;
            for (j = 0; j < m; j++)
                dup |= seen[j] == f;
            if (!dup) {
                seen[m++] = f;
                fns[f].incl++;
            }
        }
    }
    printf("gdl: profile: %ld samples of the main thread in play (%u skipped outside play)\n", (long)n, skipped);
    qsort(fns, nfns, sizeof(Fn), by_incl);
    printf("gdl: profile: inclusive\n");
    for (k = 0; k < show && (size_t)k < nfns; k++)
        printf("gdl: profile:   %5.1f%%  %s\n", 100.0 * fns[k].incl / n, fns[k].name);
    qsort(fns, nfns, sizeof(Fn), by_excl);
    printf("gdl: profile: exclusive\n");
    for (k = 0; k < show && (size_t)k < nfns; k++)
        printf("gdl: profile:   %5.1f%%  %s\n", 100.0 * fns[k].excl / n, fns[k].name);
    fflush(stdout);
}

void gdl_win_profile_start(void)
{
    const char *e = getenv("GDL_PROFILE");
    if (!e || !*e || *e == '0')
        return;
    if (atoi(e) > 1)
        show = atoi(e);
    samples = (Sample *)VirtualAlloc(NULL, (size_t)MAXS * sizeof(Sample), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!samples)
        return;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &main_thread,
                    THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
    prof_thread = CreateThread(NULL, 0, sampler, NULL, 0, NULL);
    if (prof_thread)
        SetThreadPriority(prof_thread, THREAD_PRIORITY_TIME_CRITICAL);
    atexit(report);
    printf("gdl: profile: sampling the main thread in play (GDL_PROFILE)\n");
}
#endif
