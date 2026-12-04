/* The port's own crash report. libnx calls __libnx_exception_handler on
 * its own stack when a thread faults (data or instruction abort,
 * misaligned PC or SP, a bad SVC, an undefined instruction). The report
 * goes to sdmc:/switch/gdl/crash-<UTC time>.txt and the log:
 *
 * - the reason, ESR, FAR and PSTATE;
 * - PC, LR, SP, FP and x0-x28;
 * - a backtrace from the frame-pointer chain (the port's code builds with
 *   -fno-omit-frame-pointer on the Switch; SDL and libnx may break the
 *   chain early);
 * - the module base and size and the NRO's build id, so each address
 *   maps back to the ELF: `aarch64-none-elf-addr2line -e gdl_smoke.elf
 *   <offset>` for the "+0x..." offsets;
 * - the build's version, by which tools/symbolize.py finds its gdl.elf.
 *
 * Returning hands the fault on to the system (svcBreak), so Atmosphère
 * still writes its own report in sdmc:/atmosphere/crash_reports/ and
 * exit-state.txt stays missing (nx_init.c). Linked by name (CMakeLists.txt):
 * libnx only refers to the handler weakly. */
#include <switch.h>

#include "nx_platform.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define MAX_FRAMES 32

/* src/update/update_version.c, in the game's NRO; weak, as the smoke NRO
 * and the platform tests link this file without it. */
extern const char *gdl_version(void) __attribute__((weak));

alignas(16) u8 __nx_exception_stack[0x10000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);

static char report[16384];
static size_t used;
static u64 module_base, module_size;

static void put(const char *fmt, ...)
{
    va_list ap;
    int n;

    if (used >= sizeof(report))
        return;
    va_start(ap, fmt);
    n = vsnprintf(report + used, sizeof(report) - used, fmt, ap);
    va_end(ap);
    if (n > 0)
        used += (size_t)n < sizeof(report) - used ? (size_t)n : sizeof(report) - used - 1;
}

static const char *reason(u32 desc)
{
    switch (desc) {
    case ThreadExceptionDesc_InstructionAbort:
        return "instruction abort";
    case ThreadExceptionDesc_MisalignedPC:
        return "misaligned PC";
    case ThreadExceptionDesc_MisalignedSP:
        return "misaligned SP";
    case ThreadExceptionDesc_SError:
        return "SError";
    case ThreadExceptionDesc_BadSVC:
        return "bad SVC";
    case ThreadExceptionDesc_Trap:
        return "trap (undefined instruction or system register)";
    case ThreadExceptionDesc_Other:
        return "data abort or other exception";
    default:
        return "unknown";
    }
}

/* The port's own code region: libnx loads the NRO's text at its base. */
static void find_module(void)
{
    MemoryInfo mi;
    u32 pi;

    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&find_module))) {
        module_base = mi.addr;
        module_size = mi.size;
    }
}

static void put_addr(const char *name, u64 a)
{
    if (a >= module_base && a - module_base < module_size)
        put("%-4s %016llX  (+0x%llX)\n", name, (unsigned long long)a,
            (unsigned long long)(a - module_base));
    else
        put("%-4s %016llX\n", name, (unsigned long long)a);
}

static int readable(u64 a, size_t n)
{
    MemoryInfo mi;
    u32 pi;

    if (R_FAILED(svcQueryMemory(&mi, &pi, a)))
        return 0;
    return (mi.perm & Perm_R) && mi.type != MemType_Unmapped && a + n <= mi.addr + mi.size;
}

/* Each AArch64 frame record is {previous FP, return address}. The first
 * record's return address is LR again unless the faulting function is a
 * leaf without a record of its own, so repeats are dropped. */
static void backtrace(const ThreadExceptionDump *ctx)
{
    u64 fp = ctx->fp.x, last = ctx->lr.x;
    char name[16];
    int n = 2;

    put("\nbacktrace (frame pointers):\n");
    put_addr("#0", ctx->pc.x);
    put_addr("#1", ctx->lr.x);
    while (n < MAX_FRAMES && fp && !(fp & 15) && readable(fp, 16)) {
        const u64 *rec = (const u64 *)(uintptr_t)fp;
        /* The outermost record (libnx's start-up) holds no code address. */
        if (!rec[1] || !readable(rec[1], 4))
            break;
        if (rec[1] != last) {
            snprintf(name, sizeof(name), "#%d", n++);
            put_addr(name, rec[1]);
            last = rec[1];
        }
        /* The stack grows down, so each caller's record is higher. */
        if (rec[0] <= fp)
            break;
        fp = rec[0];
    }
}

static void build_id(void)
{
    /* The NRO header follows the first 0x10 bytes; the build id is at
     * 0x40, copied by elf2nro from the ELF's GNU build-id note. */
    const u8 *nro = (const u8 *)(uintptr_t)module_base;

    put("build id ");
    if (module_base && readable(module_base, 0x60) && memcmp(nro + 0x10, "NRO0", 4) == 0)
        for (int i = 0; i < 0x14; i++)
            put("%02x", nro[0x40 + i]);
    else
        put("unknown");
    put("\n");
}

void __libnx_exception_handler(ThreadExceptionDump *ctx)
{
    char path[96];
    time_t now = time(NULL);
    struct tm tm;
    FILE *f;

    used = 0;
    find_module();
    put("gdl crash report\n");
    put("reason: %s (0x%X)\n", reason(ctx->error_desc), (unsigned)ctx->error_desc);
    put("esr %08X  far %016llX  pstate %08X\n", (unsigned)ctx->esr, (unsigned long long)ctx->far.x,
        (unsigned)ctx->pstate);
    put("module base %016llX size %llX\n", (unsigned long long)module_base,
        (unsigned long long)module_size);
    build_id();
    put("version %s\n", gdl_version ? gdl_version() : "unknown");
    put("\n");
    put_addr("pc", ctx->pc.x);
    put_addr("lr", ctx->lr.x);
    put_addr("sp", ctx->sp.x);
    put_addr("fp", ctx->fp.x);
    for (int i = 0; i < 29; i++) {
        put("x%-2d  %016llX", i, (unsigned long long)ctx->cpu_gprs[i].x);
        put(i % 2 ? "\n" : "    ");
    }
    put("\n");
    backtrace(ctx);

    if (now != (time_t)-1 && gmtime_r(&now, &tm))
        snprintf(path, sizeof(path), "%s/crash-%04d%02d%02d-%02d%02d%02d.txt", gdl_nx_dir,
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    else
        snprintf(path, sizeof(path), "%s/crash-tick%llu.txt", gdl_nx_dir,
                 (unsigned long long)armGetSystemTick());
    mkdir("sdmc:/switch", 0777);
    mkdir(gdl_nx_dir, 0777);
    f = fopen(path, "w");
    if (f) {
        fwrite(report, 1, used, f);
        fclose(f);
    }
    printf("gdl: crash: %s, pc +0x%llX; report %s\n", reason(ctx->error_desc),
           (unsigned long long)(ctx->pc.x - module_base), f ? path : "not written");
    fwrite(report, 1, used, stdout);
    fflush(stdout);
}
