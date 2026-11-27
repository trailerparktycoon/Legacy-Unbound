/* The boot path's binding for the functional C runtime routines (32-bit
 * Windows only).
 *
 * With GDL_FUNCTIONAL_C ON, gen_boot.py cuts each function named in
 * functions.txt out of gdlboot.exe and fills its import slot with the
 * gdl_<name> defined here (the XDK README's rule for names the host C
 * runtime also has). Most are plain cdecl wrappers. __ftol2 and __aulldiv
 * have register interfaces no C function has, so they get naked thunks.
 *
 * The originals read three locale globals and call _isctype; the C reads
 * the same variables at their Xbox addresses, which gdlboot.exe keeps.
 */
#include "xcrt.h"

/* Xbox addresses, from the player's default.xbe (_toupper, _tolower and
 * _stricmp read them; symbols.txt has no names for them yet). */
#define XBOX_MB_CUR_MAX 0x0013222Cu     /* __mb_cur_max */
#define XBOX_PCTYPE 0x00132224u         /* _pctype */
#define XBOX_LC_CTYPE 0x001A82ACu       /* __lc_handle[LC_CTYPE] */
#define XBOX_ISCTYPE 0x000BCC67u        /* _isctype (cdecl) */

void gdl_xcrt_bind_xbox(void)
{
    xcrt_locale.mb_cur_max = (const int32_t *)(uintptr_t)XBOX_MB_CUR_MAX;
    xcrt_locale.pctype = (const uint16_t *const *)(uintptr_t)XBOX_PCTYPE;
    xcrt_locale.lc_ctype_handle = (const uint32_t *)(uintptr_t)XBOX_LC_CTYPE;
    xcrt_locale.isctype = (int (*)(int, int))(uintptr_t)XBOX_ISCTYPE;
}

/* Bound on first use, so the boot host needn't know about it. */
static void bind_once(void)
{
    if (!xcrt_locale.pctype)
        gdl_xcrt_bind_xbox();
}

char *__cdecl gdl_strncat(char *d, const char *s, uint32_t n) { return xcrt_strncat(d, s, n); }
char *__cdecl gdl_strncpy(char *d, const char *s, uint32_t n) { return xcrt_strncpy(d, s, n); }
int __cdecl gdl_strncmp(const char *a, const char *b, uint32_t n) { return xcrt_strncmp(a, b, n); }
char *__cdecl gdl_strchr(const char *s, int c) { return xcrt_strchr(s, c); }
char *__cdecl gdl_strrchr(const char *s, int c) { return xcrt_strrchr(s, c); }
char *__cdecl gdl_strstr(const char *h, const char *n) { return xcrt_strstr(h, n); }
void *__cdecl gdl_memchr(const void *s, int c, uint32_t n) { return xcrt_memchr(s, c, n); }
int __cdecl gdl_stricmp(const char *a, const char *b) { bind_once(); return xcrt_stricmp(a, b); }
int __cdecl gdl_toupper(int c) { bind_once(); return xcrt_toupper(c); }
int __cdecl gdl_tolower(int c) { bind_once(); return xcrt_tolower(c); }
xcrt_wchar *__cdecl gdl_wcsncpy(xcrt_wchar *d, const xcrt_wchar *s, uint32_t n) { return xcrt_wcsncpy(d, s, n); }
xcrt_wchar *__cdecl gdl_wcsstr(const xcrt_wchar *h, const xcrt_wchar *n) { return xcrt_wcsstr(h, n); }
uint32_t __cdecl gdl_wcslen(const xcrt_wchar *s) { return xcrt_wcslen(s); }
int __cdecl gdl_wcscmp(const xcrt_wchar *a, const xcrt_wchar *b) { return xcrt_wcscmp(a, b); }
void *__cdecl gdl_bsearch(const void *k, const void *b, uint32_t n, uint32_t w, xcrt_cmp c) { return xcrt_bsearch(k, b, n, w, c); }
void __cdecl gdl_qsort(void *b, uint32_t n, uint32_t w, xcrt_cmp c) { xcrt_qsort(b, n, w, c); }

#if defined(_MSC_VER) && defined(_M_IX86)
/* __ftol2: the value in ST(0), popped; the result in edx:eax. The C gets
 * it as a double, which loses nothing under the game's 53-bit precision
 * control word except for 64-bit integers loaded exactly by fild. */
__declspec(naked) void gdl__ftol2(void)
{
    __asm {
        sub esp, 8
        fstp qword ptr [esp]
        call xcrt_ftol2
        add esp, 8
        ret
    }
}

/* __aulldiv: two uint64 on the stack, popped by the callee (ret 16), the
 * quotient in edx:eax. Pushing [esp+16] four times copies the arguments
 * in order for a cdecl call. */
__declspec(naked) void gdl__aulldiv(void)
{
    __asm {
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        push dword ptr [esp + 16]
        call xcrt_aulldiv
        add esp, 16
        ret 16
    }
}
#endif
