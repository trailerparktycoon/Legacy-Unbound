/* String and memory routines of the Xbox C runtime, as functional C.
 *
 * The originals read four bytes at a time with the 0x7EFEFEFF carry trick
 * once a pointer is aligned. That reads up to three bytes past the end of
 * a string, never past its aligned word, and finds the same byte as a
 * plain loop, so these are plain loops. Comments name what the originals
 * do that a host C library may not.
 */
#include "xcrt.h"

char *xcrt_strncat(char *dst, const char *src, uint32_t n)
{
    char *d = dst;
    if (n == 0)
        return dst;
    while (*d)
        d++;
    while (n) {
        char c = *src++;
        *d++ = c;
        if (c == 0)
            return dst;
        n--;
    }
    *d = 0;
    return dst;
}

char *xcrt_strncpy(char *dst, const char *src, uint32_t n)
{
    char *d = dst;
    while (n && (*d++ = *src++) != 0)
        n--;
    if (n) {
        /* The NUL went in with the copy; zero the rest of the n bytes. */
        n--;
        while (n--)
            *d++ = 0;
    }
    return dst;
}

/* -1, 0 or 1, not the byte difference: the original compares the last
 * bytes repe cmpsb looked at and returns their order. */
int xcrt_strncmp(const char *a, const char *b, uint32_t n)
{
    const uint8_t *p = (const uint8_t *)a, *q = (const uint8_t *)b;
    uint32_t len = 0;
    if (n == 0)
        return 0;
    /* repne scasb: bytes of a up to and including its NUL, at most n. */
    while (len < n && p[len++] != 0)
        ;
    while (len--) {
        if (*p != *q)
            return *p < *q ? -1 : 1;
        p++;
        q++;
    }
    return 0;
}

char *xcrt_strchr(const char *s, int c)
{
    const uint8_t ch = (uint8_t)c;
    const uint8_t *p = (const uint8_t *)s;
    for (;; p++) {
        if (*p == ch)
            return (char *)p;
        if (*p == 0)
            return NULL;
    }
}

char *xcrt_strrchr(const char *s, int c)
{
    const uint8_t ch = (uint8_t)c;
    const uint8_t *p = (const uint8_t *)s, *found = NULL;
    /* The original scans back from the NUL, so c == 0 finds the NUL. */
    for (;; p++) {
        if (*p == ch)
            found = p;
        if (*p == 0)
            return (char *)found;
    }
}

char *xcrt_strstr(const char *hay, const char *needle)
{
    const uint8_t *h = (const uint8_t *)hay, *n = (const uint8_t *)needle;
    if (n[0] == 0)
        return (char *)hay;
    if (n[1] == 0)
        return xcrt_strchr(hay, n[0]);     /* the original jumps into strchr */
    for (; *h; h++) {
        uint32_t i = 0;
        while (n[i] && h[i] == n[i])
            i++;
        if (n[i] == 0)
            return (char *)h;
    }
    return NULL;
}

void *xcrt_memchr(const void *s, int c, uint32_t n)
{
    const uint8_t ch = (uint8_t)c;
    const uint8_t *p = (const uint8_t *)s;
    for (; n; n--, p++)
        if (*p == ch)
            return (void *)p;
    return NULL;
}

/* Two paths, as in the original: in the C locale (handle 0) an ASCII
 * fold that returns -1, 0 or 1; otherwise _tolower on each byte and the
 * difference of the first pair that differs. */
int xcrt_stricmp(const char *a, const char *b)
{
    const uint8_t *p = (const uint8_t *)a, *q = (const uint8_t *)b;
    if (*xcrt_locale.lc_ctype_handle == 0) {
        for (;; p++, q++) {
            uint8_t x = *p, y = *q;
            if (x == y) {
                if (x == 0)
                    return 0;
                continue;
            }
            if (x >= 'A' && x <= 'Z')
                x += 0x20;
            if (y >= 'A' && y <= 'Z')
                y += 0x20;
            if (x != y)
                return x < y ? -1 : 1;
            /* Equal once folded; the loop ends on the next NUL. */
        }
    } else {
        int f, l;
        do {
            f = xcrt_tolower(*p++);
            l = xcrt_tolower(*q++);
        } while (f && f == l);
        return f - l;
    }
}
