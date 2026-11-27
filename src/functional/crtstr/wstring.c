/* Wide string routines of the Xbox C runtime. wchar_t is 2 bytes there;
 * these take xcrt_wchar so a host with a 4-byte wchar_t (Linux, the
 * Switch) reads the game's strings correctly. */
#include "xcrt.h"

xcrt_wchar *xcrt_wcsncpy(xcrt_wchar *dst, const xcrt_wchar *src, uint32_t n)
{
    xcrt_wchar *d = dst;
    while (n && (*d++ = *src++) != 0)
        n--;
    if (n) {
        n--;
        while (n--)
            *d++ = 0;
    }
    return dst;
}

xcrt_wchar *xcrt_wcsstr(const xcrt_wchar *hay, const xcrt_wchar *needle)
{
    if (needle[0] == 0)
        return (xcrt_wchar *)hay;
    for (; *hay; hay++) {
        uint32_t i = 0;
        while (needle[i] && hay[i] == needle[i])
            i++;
        if (needle[i] == 0)
            return (xcrt_wchar *)hay;
    }
    return NULL;
}

uint32_t xcrt_wcslen(const xcrt_wchar *s)
{
    const xcrt_wchar *p = s;
    while (*p)
        p++;
    return (uint32_t)(p - s);
}

/* -1, 0 or 1. */
int xcrt_wcscmp(const xcrt_wchar *a, const xcrt_wchar *b)
{
    int d;
    while ((d = (int)*a - (int)*b) == 0 && *b) {
        a++;
        b++;
    }
    return d < 0 ? -1 : d > 0;
}
