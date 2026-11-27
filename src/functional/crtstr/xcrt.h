/* Functional C for the Xbox C runtime's string, ctype, search and integer
 * conversion routines (docs/functional-c-experiment.md).
 *
 * These behave like the routines in the player's default.xbe, including
 * where that differs from a host C library: strncmp and wcscmp return
 * -1, 0 or 1, _stricmp's ASCII path returns a sign but its locale path a
 * difference, qsort and bsearch follow the original's algorithm (so equal
 * elements end up in the same order and the same element is found), and
 * the float to integer conversion gives 0x8000000000000000 for NaN and out
 * of range values. The code is portable C: fixed-width types, no pointer
 * size assumptions, no compiler intrinsics.
 *
 * Names are xcrt_<C name>. src/functional/crtstr/bind_win32.c binds them
 * to the boot path's imports when GDL_FUNCTIONAL_C is ON.
 */
#ifndef GDL_XCRT_H
#define GDL_XCRT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Locale state the original reads from its own globals. The host points
 * these at the game's variables (on the boot path, their Xbox addresses);
 * a host without the original sets them to xcrt_locale_c's defaults. */
typedef struct XcrtLocale {
    const int32_t *mb_cur_max;          /* __mb_cur_max */
    const uint16_t *const *pctype;      /* _pctype: the ctype table, indexed by c */
    const uint32_t *lc_ctype_handle;    /* __lc_handle[LC_CTYPE]; 0 is the C locale */
    int (*isctype)(int c, int mask);    /* _isctype, used when mb_cur_max > 1 */
} XcrtLocale;

extern XcrtLocale xcrt_locale;
/* The C locale: mb_cur_max 1, handle 0, and an ASCII ctype table. */
void xcrt_locale_c(void);

/* _pctype bits the routines test. */
#define XCRT_UPPER 0x01
#define XCRT_LOWER 0x02

typedef uint16_t xcrt_wchar;            /* the Xbox's 2-byte wchar_t */
typedef int (*xcrt_cmp)(const void *a, const void *b);

char *xcrt_strncat(char *dst, const char *src, uint32_t n);
char *xcrt_strncpy(char *dst, const char *src, uint32_t n);
int xcrt_strncmp(const char *a, const char *b, uint32_t n);
char *xcrt_strchr(const char *s, int c);
char *xcrt_strrchr(const char *s, int c);
char *xcrt_strstr(const char *hay, const char *needle);
void *xcrt_memchr(const void *s, int c, uint32_t n);
int xcrt_stricmp(const char *a, const char *b);

int xcrt_toupper(int c);
int xcrt_tolower(int c);

xcrt_wchar *xcrt_wcsncpy(xcrt_wchar *dst, const xcrt_wchar *src, uint32_t n);
xcrt_wchar *xcrt_wcsstr(const xcrt_wchar *hay, const xcrt_wchar *needle);
uint32_t xcrt_wcslen(const xcrt_wchar *s);
int xcrt_wcscmp(const xcrt_wchar *a, const xcrt_wchar *b);

void *xcrt_bsearch(const void *key, const void *base, uint32_t num, uint32_t width, xcrt_cmp cmp);
void xcrt_qsort(void *base, uint32_t num, uint32_t width, xcrt_cmp cmp);
/* The insertion pass qsort uses for runs of 8 or fewer; lo and hi are the
 * first and last elements. The original passes hi in eax. */
void xcrt_shortsort(char *lo, char *hi, uint32_t width, xcrt_cmp cmp);

/* __ftol2: truncate toward zero; NaN and values outside int64 give
 * INT64_MIN, as x87 fistp's "integer indefinite" does. */
int64_t xcrt_ftol2(double x);
/* __aulldiv: unsigned 64-bit division. b == 0 faults on the original
 * (divide error); the C leaves it to the host's division. */
uint64_t xcrt_aulldiv(uint64_t a, uint64_t b);

#ifdef __cplusplus
}
#endif

#endif
