/* XAPI os: strings, console settings, launching and debug output
 * (docs/xapi.md). */
#include "xdk/xapi.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static DWORD last_error;

DWORD WINAPI GetLastError(void)
{
    return last_error;
}

VOID WINAPI SetLastError(DWORD err)
{
    last_error = err;
}

LPSTR WINAPI lstrcpyA(LPSTR dst, LPCSTR src)
{
    if (!dst || !src)
        return NULL;
    return strcpy(dst, src);
}

LPSTR WINAPI lstrcatA(LPSTR dst, LPCSTR src)
{
    if (!dst || !src)
        return NULL;
    return strcat(dst, src);
}

int WINAPI lstrlenW(LPCWSTR s)
{
    int n = 0;

    if (!s)
        return 0;
    while (s[n])
        n++;
    return n;
}

VOID WINAPI OutputDebugStringA(LPCSTR s)
{
    if (s) {
        fputs(s, stderr);
        fflush(stderr);
    }
}

/* wsprintfW ---------------------------------------------------------- */

#define WSPRINTF_MAX 1024

typedef struct WOut {
    LPWSTR p;
    int n;
} WOut;

static void wput(WOut *o, WCHAR c)
{
    if (o->n < WSPRINTF_MAX - 1)
        o->p[o->n++] = c;
}

static void wpad(WOut *o, int count, WCHAR c)
{
    while (count-- > 0)
        wput(o, c);
}

int __cdecl wsprintfW(LPWSTR out, LPCWSTR fmt, ...)
{
    WOut o = {out, 0};
    va_list ap;

    if (!out || !fmt)
        return 0;
    va_start(ap, fmt);
    while (*fmt) {
        int left = 0, zero = 0, width = 0, size = 0, len, i;
        WCHAR conv, buf[16];
        const char *ns = NULL;
        LPCWSTR ws = NULL;

        if (*fmt != '%') {
            wput(&o, *fmt++);
            continue;
        }
        fmt++;
        for (;; fmt++) {
            if (*fmt == '-')
                left = 1;
            else if (*fmt == '0')
                zero = 1;
            else
                break;
        }
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');
        if (*fmt == 'h' || *fmt == 'l')
            size = *fmt++;
        conv = *fmt;
        if (!conv)
            break;
        fmt++;
        len = 0;
        switch (conv) {
        case 'd':
        case 'i':
        case 'u':
        case 'x':
        case 'X': {
            unsigned v;
            int neg = 0;
            const char *digits = conv == 'x' ? "0123456789abcdef" : "0123456789ABCDEF";
            unsigned base = (conv == 'x' || conv == 'X') ? 16 : 10;
            char tmp[16];
            int t = 0;

            if (conv == 'd' || conv == 'i') {
                int sv = va_arg(ap, int);
                neg = sv < 0;
                v = neg ? 0u - (unsigned)sv : (unsigned)sv;
            } else {
                v = va_arg(ap, unsigned);
            }
            do {
                tmp[t++] = digits[v % base];
                v /= base;
            } while (v);
            if (neg)
                buf[len++] = '-';
            /* Zero padding goes after the sign. */
            if (zero && !left)
                while (len + t < width && len + t < 15)
                    buf[len++] = '0';
            while (t)
                buf[len++] = (WCHAR)tmp[--t];
            ws = buf;
            break;
        }
        case 'c':
            /* Wide by default in wsprintfW; %hc is a narrow char. */
            buf[0] = (WCHAR)(size == 'h' ? (unsigned char)va_arg(ap, int) : (WCHAR)va_arg(ap, int));
            len = 1;
            ws = buf;
            break;
        case 's':
            if (size == 'h') {
                ns = va_arg(ap, const char *);
                if (!ns)
                    ns = "(null)";
                len = (int)strlen(ns);
            } else {
                ws = va_arg(ap, LPCWSTR);
                if (!ws) {
                    ns = "(null)";
                    len = 6;
                } else {
                    len = lstrlenW(ws);
                }
            }
            break;
        default: /* %% and anything unknown print the character */
            buf[0] = conv;
            len = 1;
            ws = buf;
            break;
        }
        if (!left)
            wpad(&o, width - len, ' ');
        for (i = 0; i < len; i++)
            wput(&o, ns ? (WCHAR)(unsigned char)ns[i] : ws[i]);
        if (left)
            wpad(&o, width - len, ' ');
    }
    va_end(ap);
    out[o.n] = 0;
    return o.n;
}

/* Console settings ---------------------------------------------------- */

DWORD WINAPI XGetVideoStandard(void)
{
    const char *v = getenv("GDL_VIDEO_STANDARD");
    int s = v ? atoi(v) : 0;

    if (s >= XC_VIDEO_STANDARD_NTSC_M && s <= XC_VIDEO_STANDARD_PAL_I)
        return (DWORD)s;
    return XC_VIDEO_STANDARD_NTSC_M;
}

DWORD WINAPI XGetVideoFlags(void)
{
    return XC_VIDEO_FLAGS_HDTV_480p;
}

DWORD WINAPI XGetAudioFlags(void)
{
    return XC_AUDIO_FLAGS_STEREO;
}

DWORD WINAPI XLaunchNewImageA(LPCSTR lpTitlePath, PLAUNCH_DATA pLaunchData)
{
    if (!lpTitlePath) {
        const LD_LAUNCH_DASHBOARD *ld = (const LD_LAUNCH_DASHBOARD *)pLaunchData;
        if (ld)
            fprintf(stderr, "gdl: XLaunchNewImageA: dashboard (reason %lu, parameters %lu, %lu) "
                    "not available; continuing\n", (unsigned long)ld->dwReason,
                    (unsigned long)ld->dwParameter1, (unsigned long)ld->dwParameter2);
        else
            fprintf(stderr, "gdl: XLaunchNewImageA: dashboard not available; continuing\n");
        SetLastError(ERROR_NOT_SUPPORTED);
        return ERROR_NOT_SUPPORTED;
    }
    fprintf(stderr, "gdl: XLaunchNewImageA(%s): no other images run on the port; exiting\n",
            lpTitlePath);
    fflush(NULL);
    exit(0);
}
