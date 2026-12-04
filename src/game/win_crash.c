/* The Switch's run files and crash report for the 64-bit Windows game build
 * (docs/pc64.md), so a gdl.nro failure reproduced on the PC leaves the same
 * trail: gdl.log, exit-state.txt, missing.txt, fatal.txt and crash-*.txt,
 * here in the settings folder with gdl.ini (gdl_run.h; gdl-user in the
 * working folder for headless runs). The newest 5 crash reports are kept.
 *
 * - GDL_LOG=<file> sends stdout and stderr there, as nx_init.c sends them
 *   to sdmc:/switch/gdl/gdl.log; the last run's becomes previous-run.log
 *   in the settings folder. Without it the log stays on the console.
 * - exit-state.txt is removed at start and written "clean" at a normal
 *   exit (gdl_run_exit_state: "no game data" when the disc couldn't be
 *   used); a crash leaves it missing, the watchdog writes "watchdog".
 * - An unhandled exception on any thread writes crash-<UTC time>.txt and the
 *   log with the code, the faulting address, the registers and the call
 *   chain, each address as an offset from gdl.exe's base and, from the PDB,
 *   as a function and line, and the build's version (tools/symbolize.py
 *   finds that version's PDB when the player's copy has none). Then the
 *   process ends with the exception code.
 *   No Windows error dialog comes up.
 * - Below 4 GB nothing is left free once the platform is up (entry.c;
 *   GDL_LOW4G=0 turns it off): on the
 *   Switch the game's heap and image are above 4 GB, so a pointer cut to 32
 *   bits faults. Here gdl.exe and its heap would often sit below 4 GB and
 *   such a pointer would still work. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#include <io.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "gdl_run.h"
#include "gdl_update.h"

#define GDL_CRASH_FRAMES 32

static void put_addr(FILE *f, const char *label, DWORD64 a)
{
    HANDLE proc = GetCurrentProcess();
    DWORD64 base = SymGetModuleBase64(proc, a);
    char buf[sizeof(SYMBOL_INFO) + 256];
    SYMBOL_INFO *sym = (SYMBOL_INFO *)buf;
    DWORD64 disp = 0;
    IMAGEHLP_LINE64 line;
    DWORD ldisp = 0;
    char mod[MAX_PATH] = "?";

    if (base) {
        char path[MAX_PATH];
        if (GetModuleFileNameA((HMODULE)(uintptr_t)base, path, sizeof(path))) {
            const char *s = strrchr(path, '\\');
            snprintf(mod, sizeof(mod), "%s", s ? s + 1 : path);
        }
    }
    fprintf(f, "%s %016llx %s+0x%llx", label, (unsigned long long)a, mod,
            (unsigned long long)(base ? a - base : a));
    memset(buf, 0, sizeof(buf));
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    if (SymFromAddr(proc, a, &disp, sym))
        fprintf(f, " %s+0x%llx", sym->Name, (unsigned long long)disp);
    memset(&line, 0, sizeof(line));
    line.SizeOfStruct = sizeof(line);
    if (SymGetLineFromAddr64(proc, a, &ldisp, &line))
        fprintf(f, " (%s:%lu)", line.FileName, (unsigned long)line.LineNumber);
    fprintf(f, "\n");
}

static const char *code_name(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "access violation";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer divide by zero";
    case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
    case EXCEPTION_BREAKPOINT: return "breakpoint";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "misaligned access";
    case EXCEPTION_PRIV_INSTRUCTION: return "privileged instruction";
    case EXCEPTION_IN_PAGE_ERROR: return "in-page error";
    default: return "exception";
    }
}

static void report(FILE *f, EXCEPTION_POINTERS *ep)
{
    EXCEPTION_RECORD *er = ep->ExceptionRecord;
    CONTEXT ctx = *ep->ContextRecord;
    STACKFRAME64 sf;
    int i;

    fprintf(f, "gdl: crash: %s (0x%08lX) on thread %lu\n", code_name(er->ExceptionCode),
            (unsigned long)er->ExceptionCode, (unsigned long)GetCurrentThreadId());
    if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2) {
        ULONG_PTR kind = er->ExceptionInformation[0];
        fprintf(f, "gdl: crash: %s %016llx%s\n", kind == 0 ? "read of" : kind == 1 ? "write to"
                : "execute at", (unsigned long long)er->ExceptionInformation[1],
                er->ExceptionInformation[1] < 0x100000000ull ? " (below 4 GB: a pointer cut "
                "to 32 bits, or NULL plus an offset)" : "");
    }
    /* tools/symbolize.py picks the version's symbols by this line. */
    fprintf(f, "gdl: crash: version %s\n", gdl_version());
    fprintf(f, "gdl: crash: gdl.exe base %016llx\n",
            (unsigned long long)(uintptr_t)GetModuleHandleA(NULL));
    put_addr(f, "gdl: crash: pc ", ctx.Rip);
    fprintf(f, "gdl: crash: rax %016llx rbx %016llx rcx %016llx rdx %016llx\n", ctx.Rax, ctx.Rbx,
            ctx.Rcx, ctx.Rdx);
    fprintf(f, "gdl: crash: rsi %016llx rdi %016llx rbp %016llx rsp %016llx\n", ctx.Rsi, ctx.Rdi,
            ctx.Rbp, ctx.Rsp);
    fprintf(f, "gdl: crash: r8  %016llx r9  %016llx r10 %016llx r11 %016llx\n", ctx.R8, ctx.R9,
            ctx.R10, ctx.R11);
    fprintf(f, "gdl: crash: r12 %016llx r13 %016llx r14 %016llx r15 %016llx\n", ctx.R12, ctx.R13,
            ctx.R14, ctx.R15);
    fprintf(f, "gdl: crash: backtrace:\n");
    memset(&sf, 0, sizeof(sf));
    sf.AddrPC.Offset = ctx.Rip;
    sf.AddrPC.Mode = AddrModeFlat;
    sf.AddrFrame.Offset = ctx.Rbp;
    sf.AddrFrame.Mode = AddrModeFlat;
    sf.AddrStack.Offset = ctx.Rsp;
    sf.AddrStack.Mode = AddrModeFlat;
    for (i = 0; i < GDL_CRASH_FRAMES; i++) {
        char label[32];
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, GetCurrentProcess(), GetCurrentThread(), &sf,
                         &ctx, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)
            || !sf.AddrPC.Offset)
            break;
        snprintf(label, sizeof(label), "gdl: crash:   #%-2d", i);
        put_addr(f, label, sf.AddrPC.Offset);
    }
    fflush(f);
}

static LONG WINAPI on_crash(EXCEPTION_POINTERS *ep)
{
    static volatile LONG busy;
    char path[1200];
    time_t t = time(NULL);
    struct tm tm;
    FILE *f;

    if (InterlockedExchange(&busy, 1)) /* a second thread: let the first finish */
        Sleep(INFINITE);
    gmtime_s(&tm, &t);
    /* The folder was found at start (win_game_start), so nothing here
     * allocates or asks Windows for it. */
    snprintf(path, sizeof(path), "%s/crash-%04d%02d%02d-%02d%02d%02d.txt", gdl_run_dir(),
             tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    fflush(stdout);
    report(stderr, ep);
    f = fopen(path, "w");
    if (f) {
        report(f, ep);
        fclose(f);
        fprintf(stderr, "gdl: crash: report %s\n", path);
    }
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), ep->ExceptionRecord->ExceptionCode);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void exit_clean(void)
{
    FILE *f = fopen(gdl_run_path("exit-state.txt"), "w");

    if (f) {
        fprintf(f, "%s\n", gdl_run_exit_state);
        fclose(f);
    }
}

/* Every free range below 4 GB, reserved with no access. */
static void reserve_low(void)
{
    const char *e = getenv("GDL_LOW4G");
    uintptr_t a = 0x10000, held = 0;
    int n = 0;
    MEMORY_BASIC_INFORMATION mi;

    if (e && strcmp(e, "0") == 0) {
        printf("gdl: low 4 GB left free (GDL_LOW4G=0)\n");
        return;
    }
    while (a < 0x100000000ull && VirtualQuery((void *)a, &mi, sizeof(mi))) {
        uintptr_t end = (uintptr_t)mi.BaseAddress + mi.RegionSize;
        if (end > 0x100000000ull)
            end = 0x100000000ull;
        if (mi.State == MEM_FREE) {
            /* Reservations go on 64 KB boundaries. */
            uintptr_t s = ((uintptr_t)mi.BaseAddress + 0xFFFF) & ~(uintptr_t)0xFFFF;
            if (end > s && VirtualAlloc((void *)s, end - s, MEM_RESERVE, PAGE_NOACCESS)) {
                held += end - s;
                n++;
            }
        }
        a = (uintptr_t)mi.BaseAddress + mi.RegionSize;
    }
    printf("gdl: reserved %llu MB below 4 GB in %d ranges, as the Switch has nothing there "
           "(GDL_LOW4G=0 to leave it)\n", (unsigned long long)(held >> 20), n);
}

/* entry.c calls this before the game's data fill and heap, after the
 * platform layer (and the GL driver) is up. */
void gdl_win_reserve_low(void)
{
    reserve_low();
    fflush(stdout);
}

/* Before main, as nx_init.c's userAppInit is on the Switch, so the whole
 * run is in the log and under the crash filter. */
static void win_game_start(void)
{
    const char *log = getenv("GDL_LOG");

    gdl_run_dir();
    if (log && *log) {
        /* Started again at the start screen after a netplay session
         * (net_title.c): the same log goes on. */
        const char *again = getenv("GDL_RESTARTED");
        gdl_run_keep_log(log);
        if (freopen(log, again && *again ? "a" : "w", stdout)) {
            setvbuf(stdout, NULL, _IONBF, 0);
            _dup2(_fileno(stdout), _fileno(stderr));
            setvbuf(stderr, NULL, _IONBF, 0);
        }
        printf("gdl: log to %s\n", log);
    } else if (!GetStdHandle(STD_OUTPUT_HANDLE) && AttachConsole(ATTACH_PARENT_PROCESS)) {
        /* gdl.exe is a GUI program (no console window of its own, the root
         * CMakeLists.txt): started from a command prompt with no handles
         * of its own, it writes to that prompt's console. */
        if (freopen("CONOUT$", "w", stdout))
            setvbuf(stdout, NULL, _IONBF, 0);
        if (freopen("CONOUT$", "w", stderr))
            setvbuf(stderr, NULL, _IONBF, 0);
    }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
    if (!SymInitialize(GetCurrentProcess(), NULL, TRUE))
        printf("gdl: crash reports without symbols (SymInitialize failed)\n");
    SetUnhandledExceptionFilter(on_crash);
    remove(gdl_run_path("exit-state.txt"));
    gdl_run_prune();
    atexit(exit_clean);
    printf("gdl: 64-bit Windows game build (the Switch's C), gdl.exe at %p\n",
           (void *)GetModuleHandleA(NULL));
    fflush(stdout);
}

/* .CRT$XCT runs before .CRT$XCU, where the game's C++ units put their
 * static constructors, so those run under the crash filter too. */
#pragma section(".CRT$XCT", read)
__declspec(allocate(".CRT$XCT")) void (*const gdl_win_game_init)(void) = win_game_start;
/* Kept by name: nothing references it, and the linker drops what nothing
 * references (/OPT:REF). */
#pragma comment(linker, "/include:gdl_win_game_init")
