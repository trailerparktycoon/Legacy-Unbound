/* The boot path's binding for the functional x87 math (32-bit Windows).
 *
 * _sin, _cos, _acos and _fmod take doubles on the stack (cdecl); the
 * __CI forms take their argument in ST(0) (__CIfmod: x in ST(1), y in
 * ST(0)). All return an 80-bit result in ST(0). XcrtX87's first ten bytes
 * are the x87's memory format for that (64-bit significand, then the
 * sign/exponent word), so the thunks move values with fld/fstp tbyte.
 */
#include "x87math.h"

static void __cdecl sin_d(const double *x, XcrtX87 *out) { *out = xcrt_sin_x87(xcrt_x87_from_double(*x)); }
static void __cdecl cos_d(const double *x, XcrtX87 *out) { *out = xcrt_cos_x87(xcrt_x87_from_double(*x)); }
static void __cdecl acos_d(const double *x, XcrtX87 *out) { *out = xcrt_acos_x87(*x); }
static void __cdecl sin_x(const XcrtX87 *x, XcrtX87 *out) { XcrtX87 v = *x; *out = xcrt_sin_x87(v); }
static void __cdecl cos_x(const XcrtX87 *x, XcrtX87 *out) { XcrtX87 v = *x; *out = xcrt_cos_x87(v); }
static void __cdecl fmod_d(const double *xy, XcrtX87 *out) { *out = xcrt_fmod_x87(xy[0], xy[1]); }
/* __CIacos rounds ST(0) to a double for its argument check and its
 * arithmetic rounds to 53 bits, so a double argument loses nothing for
 * values that came from double or float arithmetic. */
static void __cdecl acos_x(const double *x, XcrtX87 *out) { *out = xcrt_acos_x87(*x); }

#if defined(_MSC_VER) && defined(_M_IX86)
/* f(&arg on the caller's stack, &out), then out to ST(0). */
#define THUNK_D(name, fn)                                       \
    __declspec(naked) void name(void)                           \
    {                                                           \
        __asm sub esp, 16                                       \
        __asm mov eax, esp                                      \
        __asm push eax                                          \
        __asm lea eax, [esp + 24]                               \
        __asm push eax                                          \
        __asm call fn                                           \
        __asm add esp, 8                                        \
        __asm fld tbyte ptr [esp]                               \
        __asm add esp, 16                                       \
        __asm ret                                               \
    }

THUNK_D(gdl_sin, sin_d)
THUNK_D(gdl_cos, cos_d)
THUNK_D(gdl_acos, acos_d)
THUNK_D(gdl_fmod, fmod_d)           /* x then y on the stack: a double[2] */

/* ST(0) in, ST(0) out. */
__declspec(naked) void gdl__CIsin(void)
{
    __asm {
        sub esp, 16
        fstp tbyte ptr [esp]
        mov eax, esp
        push eax
        push eax
        call sin_x
        add esp, 8
        fld tbyte ptr [esp]
        add esp, 16
        ret
    }
}

__declspec(naked) void gdl__CIcos(void)
{
    __asm {
        sub esp, 16
        fstp tbyte ptr [esp]
        mov eax, esp
        push eax
        push eax
        call cos_x
        add esp, 8
        fld tbyte ptr [esp]
        add esp, 16
        ret
    }
}

__declspec(naked) void gdl__CIacos(void)
{
    __asm {
        sub esp, 16
        fstp qword ptr [esp]
        mov eax, esp
        push eax
        push eax
        call acos_x
        add esp, 8
        fld tbyte ptr [esp]
        add esp, 16
        ret
    }
}

/* x in ST(1), y in ST(0); both popped, the result pushed. */
__declspec(naked) void gdl__CIfmod(void)
{
    __asm {
        sub esp, 16
        fstp qword ptr [esp + 8]
        fstp qword ptr [esp]
        mov eax, esp
        push eax
        push eax
        call fmod_d
        add esp, 8
        fld tbyte ptr [esp]
        add esp, 16
        ret
    }
}
#endif
