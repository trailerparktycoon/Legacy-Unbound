/* The window's Windows side (lc_window.h). */
#include "lc_window.h"

#include <SDL.h>

#ifdef _WIN32
#include <SDL_syswm.h>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
/* The themes' own "draw a title bar" and "draw a frame"; in no header. */
#define WM_NCUAHDRAWCAPTION 0x00AE
#define WM_NCUAHDRAWFRAME 0x00AF

static WNDPROC sdl_proc;

/* Maximised, a window is larger than the screen's free part by a frame on
 * each side. This one is picture all over, so the picture keeps to the free
 * part. */
static int keep_on_screen(RECT *r)
{
    MONITORINFO mi;
    RECT shown;

    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromRect(r, MONITOR_DEFAULTTONEAREST), &mi) ||
        !IntersectRect(&shown, r, &mi.rcWork))
        return 0;
    *r = shown;
    return 1;
}

static LRESULT CALLBACK window_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT r;

    switch (msg) {
    case WM_GETMINMAXINFO: {
        /* Maximised at the system's own place and size, which fit whichever
         * screen it is on. SDL asks for all of the main one. */
        MINMAXINFO *mm = (MINMAXINFO *)lp, own = *mm;

        r = CallWindowProcW(sdl_proc, w, msg, wp, lp);
        mm->ptMaxPosition = own.ptMaxPosition;
        mm->ptMaxSize = own.ptMaxSize;
        return r;
    }
    case WM_NCCALCSIZE:
        if (wp && IsZoomed(w) && keep_on_screen(&((NCCALCSIZE_PARAMS *)lp)->rgrc[0]))
            return 0;
        break;
    case WM_NCACTIVATE:
        lp = -1; /* the focus came or went: no title bar over the picture for it */
        break;
    case WM_NCUAHDRAWCAPTION:
    case WM_NCUAHDRAWFRAME:
        return 0;
    case WM_DPICHANGED:
        /* SDL works the size out with the scaling of the screen before
         * (2.30.9), and puts that right only when the window next moves:
         * until then clicks land beside the buttons. */
        r = CallWindowProcW(sdl_proc, w, msg, wp, lp);
        SetWindowPos(w, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        return r;
    }
    return CallWindowProcW(sdl_proc, w, msg, wp, lp);
}
#endif

void lc_window_hints(void)
{
#ifdef _WIN32
    /* Read in SDL_windowswindow.c; not in SDL_hints.h. */
    SDL_SetHint("SDL_BORDERLESS_RESIZABLE_STYLE", "1");
#endif
}

void lc_window_made(struct SDL_Window *w)
{
#ifdef _WIN32
    SDL_SysWMinfo info;

    SDL_VERSION(&info.version);
    if (!sdl_proc && SDL_GetWindowWMInfo(w, &info) && info.subsystem == SDL_SYSWM_WINDOWS)
        sdl_proc = (WNDPROC)SetWindowLongPtrW(info.info.win.window, GWLP_WNDPROC, (LONG_PTR)window_proc);
#else
    (void)w;
#endif
}
