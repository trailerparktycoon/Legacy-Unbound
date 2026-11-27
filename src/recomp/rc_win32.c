/* 32-bit Windows half of the recompiled code's runtime: the boot path mixes
 * the C with the original x86 (docs/recomp.md).
 *
 * - Native to C: each active function's first five bytes become a jmp to a
 *   small thunk, which names the C function and jumps to rc_enter. That
 *   saves the registers into rc_cpu, moves to a host stack of its own (the
 *   game's stack is the C's data) and calls the C. The C's ret leaves the
 *   return address in rc_cpu.ret_eip, where rc_enter jumps back to.
 * - C to native: rc_native loads rc_cpu into the registers, switches to the
 *   game's stack and calls. A float result on the x87 stack is popped into
 *   rc_cpu.st0.
 * The x87 helpers run the real instructions, so results match the
 * original's (to double precision). */
#include "rc.h"

#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

/* Data redirects from gen_boot.py's import object (boot.c has the type). */
typedef struct { void *lane; uint32_t va, size; } RcLaneRedirect;
extern const struct { uint32_t count; RcLaneRedirect r[1]; } gdl_redirects;
extern char gdl_redirect_none[1];
extern const uint32_t gdl_import_count;
extern void *const gdl_import_fns[];
extern const char *const gdl_import_names[];
void gdl_boot_log(const char *fmt, ...);

uint32_t rc_redir[256];
/* The C's fs: thread block. Its SEH chain is the C's own: nothing kept
 * raises an exception the chain would see. */
static uint32_t rc_tib[16];
uint32_t rc_fs;
static uint32_t rc_target, rc_bridge_target, rc_host_sp;

__declspec(naked) static void rc_enter(void)
{
    __asm {
        mov rc_cpu.eax, eax
        mov rc_cpu.ecx, ecx
        mov rc_cpu.edx, edx
        mov rc_cpu.ebx, ebx
        mov rc_cpu.ebp, ebp
        mov rc_cpu.esi, esi
        mov rc_cpu.edi, edi
        mov rc_cpu.esp, esp
        mov esp, rc_host_sp
        call dword ptr [rc_target]
        mov esp, rc_cpu.esp
        cmp rc_cpu.fdepth, 0
        je no_float
        fld qword ptr rc_cpu.st0
    no_float:
        mov eax, rc_cpu.eax
        mov ecx, rc_cpu.ecx
        mov edx, rc_cpu.edx
        mov ebx, rc_cpu.ebx
        mov ebp, rc_cpu.ebp
        mov esi, rc_cpu.esi
        mov edi, rc_cpu.edi
        jmp dword ptr [rc_cpu.ret_eip]
    }
}

__declspec(naked) void rc_native(uint32_t target)
{
    __asm {
        push ebp
        push ebx
        push esi
        push edi
        mov eax, [esp + 20]
        mov rc_bridge_target, eax
        push rc_host_sp
        mov rc_host_sp, esp
        mov eax, rc_cpu.eax
        mov ecx, rc_cpu.ecx
        mov edx, rc_cpu.edx
        mov ebx, rc_cpu.ebx
        mov ebp, rc_cpu.ebp
        mov esi, rc_cpu.esi
        mov edi, rc_cpu.edi
        mov esp, rc_cpu.esp
        call dword ptr [rc_bridge_target]
        mov rc_cpu.eax, eax
        mov rc_cpu.ecx, ecx
        mov rc_cpu.edx, edx
        mov rc_cpu.ebx, ebx
        mov rc_cpu.ebp, ebp
        mov rc_cpu.esi, esi
        mov rc_cpu.edi, edi
        mov rc_cpu.esp, esp
        mov esp, rc_host_sp
        pop rc_host_sp
        mov rc_cpu.fdepth, 0
        fnstsw ax
        test ax, 0x3800
        jz no_float
        fstp qword ptr rc_cpu.st0
        mov rc_cpu.fdepth, 1
    no_float:
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

/* The original __CIsin and friends: x in st0 (y in st1 for two), result
 * in st0. Game code they call re-enters above this frame. */
__declspec(naked) static double rc_ci_native1(uint32_t va, double x)
{
    __asm {
        push rc_host_sp
        mov rc_host_sp, esp
        fld qword ptr [esp + 12]
        call dword ptr [esp + 8]
        pop rc_host_sp
        ret
    }
}

__declspec(naked) static double rc_ci_native2(uint32_t va, double x, double y)
{
    __asm {
        push rc_host_sp
        mov rc_host_sp, esp
        fld qword ptr [esp + 12]
        fld qword ptr [esp + 20]
        call dword ptr [esp + 8]
        pop rc_host_sp
        ret
    }
}

double rc_ci1(uint32_t va, int id, double x)
{
    (void)id;
    return rc_ci_native1(va, x);
}

double rc_ci2(uint32_t va, int id, double x, double y)
{
    (void)id;
    return rc_ci_native2(va, x, y);
}

double rc_fsin(double x) { __asm { fld x } __asm { fsin } __asm { fstp x } return x; }
double rc_fcos(double x) { __asm { fld x } __asm { fcos } __asm { fstp x } return x; }
double rc_fptan(double x) { __asm { fld x } __asm { fptan } __asm { fstp st(0) } __asm { fstp x } return x; }
double rc_f2xm1(double x) { __asm { fld x } __asm { f2xm1 } __asm { fstp x } return x; }

double rc_fpatan(double y, double x)
{
    __asm { fld y }
    __asm { fld x }
    __asm { fpatan }
    __asm { fstp x }
    return x;
}

double rc_fyl2x(double y, double x)
{
    __asm { fld y }
    __asm { fld x }
    __asm { fyl2x }
    __asm { fstp x }
    return x;
}

double rc_fscale(double x, double y)
{
    __asm { fld y }
    __asm { fld x }
    __asm { fscale }
    __asm { fstp x }
    __asm { fstp st(0) }
    return x;
}

static double fprem_any(double x, double y, uint32_t *fcc, int ieee)
{
    uint16_t sw;
    __asm { fld y }
    __asm { fld x }
    if (ieee) {
        __asm { fprem1 }
    } else {
        __asm { fprem }
    }
    __asm { fnstsw sw }
    __asm { fstp x }
    __asm { fstp st(0) }
    *fcc = sw & 0x4700u;
    return x;
}

double rc_fprem(double x, double y, uint32_t *fcc) { return fprem_any(x, y, fcc, 0); }
double rc_fprem1(double x, double y, uint32_t *fcc) { return fprem_any(x, y, fcc, 1); }

void rc_set_fcw(uint32_t fcw)
{
    uint16_t cw = (uint16_t)fcw;
    __asm { fldcw cw }
}

/* GDL_RECOMP=1 turns the C on; GDL_RECOMP_ONLY=lo-hi[,lo-hi] and
 * GDL_RECOMP_SKIP=lo-hi[,...] (hex game addresses) pick functions, to
 * bisect a difference. */
static int in_ranges(const char *list, uint32_t va)
{
    const char *p = list;
    while (p && *p) {
        char *end;
        uint32_t lo = strtoul(p, &end, 16), hi = lo;
        if (*end == '-')
            hi = strtoul(end + 1, &end, 16);
        if (va >= lo && va <= hi)
            return 1;
        p = strchr(end, ',');
        if (p)
            p++;
    }
    return 0;
}

/* At the stop: the imports the C called, with counts (GDL_RECOMP_IMPORTS=1).
 * On a 64-bit host each of these needs a wrapper (docs/recomp.md). */
void gdl_recomp_dump(void)
{
    const char *on = getenv("GDL_RECOMP_IMPORTS");
    uint32_t i, used = 0;
    if (!on || *on != '1')
        return;
    for (i = 0; i < rc_import_count; i++) {
        if (rc_imp_calls[i]) {
            used++;
            gdl_boot_log("recomp: import %s %u calls", rc_imports[i].name, rc_imp_calls[i]);
        }
    }
    gdl_boot_log("recomp: %u of %u imports called", used, rc_import_count);
}

void gdl_recomp_install(void)
{
    const char *on = getenv("GDL_RECOMP"), *only = getenv("GDL_RECOMP_ONLY");
    const char *skip = getenv("GDL_RECOMP_SKIP");
    uint32_t i, active = 0, patched = 0;
    uint8_t *stack, *thunks;
    uint16_t cw;
    if (!on || !*on || *on == '0')
        return;
    for (i = 0; i < rc_import_count; i++) {
        uint32_t k;
        rc_imp_addr[i] = rc_imports[i].va;
        for (k = 0; k < gdl_import_count; k++) {
            if (strcmp(gdl_import_names[k], rc_imports[i].name) == 0) {
                rc_imp_addr[i] = (uint32_t)(uintptr_t)gdl_import_fns[k];
                break;
            }
        }
        if (k == gdl_import_count)
            gdl_boot_log("recomp: no import %s; calling %08X", rc_imports[i].name, rc_imports[i].va);
    }
    for (i = 0; i < rc_site_count; i++) {
        const uint8_t *p = (const uint8_t *)(uintptr_t)rc_sites[2 * i];
        int32_t rel;
        uint32_t now;
        if (p[0] != 0xE8)
            continue;
        memcpy(&rel, p + 1, 4);
        now = rc_sites[2 * i] + 5 + (uint32_t)rel;
        if (now != rc_sites[2 * i + 1]) {
            rc_site_to[i] = now;
            gdl_boot_log("recomp: call at %08X goes to %08X", rc_sites[2 * i], now);
        }
    }
    for (i = 0; i < gdl_redirects.count && i < 256; i++) {
        const RcLaneRedirect *r = &gdl_redirects.r[i];
        rc_redir[i] = r->lane == (void *)gdl_redirect_none ? r->va : (uint32_t)(uintptr_t)r->lane;
    }
    rc_fs = (uint32_t)(uintptr_t)rc_tib;
    stack = VirtualAlloc(NULL, 16u << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    rc_host_sp = (uint32_t)(uintptr_t)(stack + (16u << 20) - 64);
    __asm { fnstcw cw }
    rc_cpu.fcw = cw;
    thunks = VirtualAlloc(NULL, 16 * rc_func_count + 16, MEM_COMMIT | MEM_RESERVE,
                          PAGE_EXECUTE_READWRITE);
    for (i = 0; i < rc_func_count; i++) {
        const RcFunc *f = &rc_funcs[i];
        uint8_t *t = thunks + 16 * i, *site = (uint8_t *)(uintptr_t)f->va;
        DWORD old;
        if ((only && *only && !in_ranges(only, f->va)) || (skip && *skip && in_ranges(skip, f->va)))
            continue;
        rc_active[i] = 1;
        active++;
        if (!f->patch)
            continue;
        /* mov dword [rc_target], fn; jmp rc_enter */
        t[0] = 0xC7;
        t[1] = 0x05;
        *(uint32_t *)(t + 2) = (uint32_t)(uintptr_t)&rc_target;
        *(uint32_t *)(t + 6) = (uint32_t)(uintptr_t)f->fn;
        t[10] = 0xE9;
        *(int32_t *)(t + 11) = (int32_t)((uintptr_t)rc_enter - (uintptr_t)(t + 15));
        VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
        site[0] = 0xE9;
        *(int32_t *)(site + 1) = (int32_t)((uintptr_t)t - (uintptr_t)(site + 5));
        VirtualProtect(site, 5, old, &old);
        patched++;
    }
    FlushInstructionCache(GetCurrentProcess(), NULL, 0);
    gdl_boot_log("recomp: %u of %u functions run as C, %u entered from x86", active, rc_func_count,
                 patched);
}
