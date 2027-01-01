/* lc_pick.h: GetOpenFileName on Windows, NSOpenPanel on a Mac. */
#include "lc_pick.h"

#include "gdl_own_path.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <SDL_syswm.h>

int lc_pick_disc(SDL_Window *over, char *out, size_t n)
{
    static wchar_t path[2048];
    static char utf8[3 * 2048];
    OPENFILENAMEW o;
    SDL_SysWMinfo wm;

    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o;
    SDL_VERSION(&wm.version);
    if (over && SDL_GetWindowWMInfo(over, &wm))
        o.hwndOwner = wm.info.win.window;
    o.lpstrFilter = L"Disc images (*.iso)\0*.iso;*.xiso\0All files\0*.*\0";
    path[0] = 0;
    o.lpstrFile = path;
    o.nMaxFile = 2048;
    o.lpstrTitle = L"Choose your disc image";
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&o)) {
        DWORD e = CommDlgExtendedError();
        if (!e)
            return 0;
        fprintf(stderr, "launcher: the file window didn't open (%lu)\n", (unsigned long)e);
        return -1;
    }
    WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8, (int)sizeof utf8, NULL, NULL);
    lc_path_own(utf8, out, n);
    return 1;
}

#elif defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>

#define MSG(ret, ...) ((ret(*)(id, SEL, ##__VA_ARGS__))objc_msgSend)

int lc_pick_disc(SDL_Window *over, char *out, size_t n)
{
    Class panel = objc_getClass("NSOpenPanel"), str = objc_getClass("NSString");
    id p, title, url, path;
    const char *u;

    (void)over;
    if (!panel || !str)
        return -1;
    p = MSG(id)((id)panel, sel_registerName("openPanel"));
    if (!p)
        return -1;
    title = MSG(id, const char *)((id)str, sel_registerName("stringWithUTF8String:"),
                                  "Choose your disc image (.iso), or the folder of the files extracted from it");
    MSG(void, id)(p, sel_registerName("setMessage:"), title);
    MSG(void, BOOL)(p, sel_registerName("setCanChooseFiles:"), 1);
    MSG(void, BOOL)(p, sel_registerName("setCanChooseDirectories:"), 1);
    MSG(void, BOOL)(p, sel_registerName("setAllowsMultipleSelection:"), 0);
    if (MSG(long)(p, sel_registerName("runModal")) != 1) /* NSModalResponseOK */
        return 0;
    url = MSG(id)(p, sel_registerName("URL"));
    path = url ? MSG(id)(url, sel_registerName("path")) : NULL;
    u = path ? MSG(const char *)(path, sel_registerName("UTF8String")) : NULL;
    if (!u || strlen(u) >= n)
        return 0;
    snprintf(out, n, "%s", u);
    return 1;
}

#else

int lc_pick_disc(SDL_Window *over, char *out, size_t n)
{
    (void)over;
    (void)out;
    (void)n;
    return -1;
}
#endif

void lc_path_own(const char *utf8, char *out, size_t n)
{
    gdl_own_path(utf8, out, n);
}
