/* The launcher's jobs (launcher_core.h). */
#include "launcher_core.h"

#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define SEP "\\"
#define GL_CALL __stdcall
#else
#define SEP "/"
#define GL_CALL
#endif

static char exe_dir[1024], root[1024], disc[1024], image[1024], game[1024];

static int exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

/* dir without its last component; 0 at the top. */
static int up(char *dir)
{
    size_t n = strlen(dir);

    while (n > 0 && (dir[n - 1] == '/' || dir[n - 1] == '\\'))
        dir[--n] = 0;
    while (n > 0 && dir[n - 1] != '/' && dir[n - 1] != '\\')
        n--;
    if (n <= 1)
        return 0;
    dir[n - 1] = 0;
    return 1;
}

const char *lc_exe_dir(void)
{
    if (!exe_dir[0]) {
        char *b = SDL_GetBasePath();
        size_t n;
        snprintf(exe_dir, sizeof exe_dir, "%s", b ? b : ".");
        SDL_free(b);
        /* Without its trailing separator. */
        n = strlen(exe_dir);
        while (n > 1 && (exe_dir[n - 1] == '/' || exe_dir[n - 1] == '\\'))
            exe_dir[--n] = 0;
    }
    return exe_dir;
}

const char *lc_root(void)
{
    if (!root[0]) {
        char dir[1024], probe[1100];
        int i;
        snprintf(dir, sizeof dir, "%s", lc_exe_dir());
        snprintf(root, sizeof root, "%s", dir);
        for (i = 0; i < 6; i++) {
            snprintf(probe, sizeof probe, "%s" SEP "play.bat", dir);
            if (exists(probe)) {
                snprintf(root, sizeof root, "%s", dir);
                break;
            }
            if (!up(dir))
                break;
        }
    }
    return root;
}

/* An install keeps the game next to the launcher as the Switch keeps it in
 * sdmc:/switch/gdl: the extracted files in disc\, or the disc image as
 * gdl.iso. A checkout keeps the files in assets\disc. */
static int has_xbe(const char *dir)
{
    char probe[1100];

    snprintf(probe, sizeof probe, "%s" SEP "default.xbe", dir);
    return exists(probe);
}

const char *lc_disc_dir(void)
{
    const char *env = getenv("GDL_DISC_DIR");

    if (env && *env) {
        snprintf(disc, sizeof disc, "%s", env);
        return disc;
    }
    snprintf(disc, sizeof disc, "%s" SEP "disc", lc_exe_dir());
    /* A checkout (play.bat above the launcher) keeps them in assets\disc. */
    if (!has_xbe(disc) && strcmp(lc_root(), lc_exe_dir()) != 0)
        snprintf(disc, sizeof disc, "%s" SEP "assets" SEP "disc", lc_root());
    return disc;
}

const char *lc_disc_image(void)
{
    const char *env = getenv("GDL_DISC_IMAGE");

    if (env && *env)
        snprintf(image, sizeof image, "%s", env);
    else
        snprintf(image, sizeof image, "%s" SEP "gdl.iso", lc_exe_dir());
    if (!exists(image))
        image[0] = 0;
    return image;
}

int lc_has_disc_dir(void)
{
    return has_xbe(lc_disc_dir());
}

int lc_has_disc(void)
{
    return lc_has_disc_dir() || lc_disc_image()[0];
}

const char *lc_disc_where(void)
{
    return lc_has_disc_dir() || !lc_disc_image()[0] ? lc_disc_dir() : lc_disc_image();
}

const char *lc_disc_help(void)
{
    static char help[1400];

    snprintf(help, sizeof help,
             "Put your own disc image next to gdl-launcher.exe as gdl.iso (%s" SEP "gdl.iso), or the files "
             "extracted from it in a folder named disc there.",
             lc_exe_dir());
    return help;
}

const char *lc_game_exe(void)
{
    const char *env = getenv("GDL_EXE");
    const char *tries[4] = {"%s" SEP "boot" SEP "gdlboot.exe", "%s" SEP "gdlboot.exe",
                            "%s" SEP "build" SEP "w32" SEP "boot" SEP "gdlboot.exe",
                            "%s" SEP "build" SEP "ci-Win32" SEP "boot" SEP "gdlboot.exe"};
    int i;

    game[0] = 0;
    if (env && *env) {
        snprintf(game, sizeof game, "%s", env);
        return exists(game) ? game : (game[0] = 0, game);
    }
#ifdef _WIN32
    /* A release install: gdl.exe (the 64-bit game build, docs/pc64.md) next
     * to the launcher. A build folder keeps its gdl.exe a level down. */
    snprintf(game, sizeof game, "%s" SEP "gdl.exe", lc_exe_dir());
    if (exists(game))
        return game;
#endif
    for (i = 0; i < 4; i++) {
        snprintf(game, sizeof game, tries[i], i < 2 ? lc_exe_dir() : lc_root());
        if (exists(game))
            return game;
    }
    game[0] = 0;
    return game;
}

double lc_vsync_fps(int hz)
{
    int n;
    double period;

    if (hz <= 0)
        return 0.0;
    n = (34 * hz + 500) / 1000;
    if (n < 1)
        n = 1;
    period = 1e6 * n / hz;
    if (period < 34000.0 * 0.97 || period > 34000.0 * 1.03)
        return 0.0;
    return 1e6 / period;
}

void lc_hardware(LcHardware *hw, int probe_gpu, int typical)
{
    SDL_DisplayMode mode;

    memset(hw, 0, sizeof *hw);
    if (typical) {
        snprintf(hw->renderer, sizeof hw->renderer, "a typical graphics card");
        hw->screen_w = 1920;
        hw->screen_h = 1080;
        hw->hz = 60;
        return;
    }
    if (SDL_GetDesktopDisplayMode(0, &mode) == 0) {
        hw->screen_w = mode.w;
        hw->screen_h = mode.h;
        hw->hz = mode.refresh_rate;
    }
#ifdef _WIN32
    {
        /* Real pixels: SDL's size is after display scaling. */
        DEVMODEA dm;
        memset(&dm, 0, sizeof dm);
        dm.dmSize = sizeof dm;
        if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm)) {
            hw->screen_w = (int)dm.dmPelsWidth;
            hw->screen_h = (int)dm.dmPelsHeight;
            if (dm.dmDisplayFrequency > 1)
                hw->hz = (int)dm.dmDisplayFrequency;
        }
    }
#endif
    if (probe_gpu) {
        SDL_Window *w = SDL_CreateWindow("", 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        SDL_GLContext ctx = w ? SDL_GL_CreateContext(w) : NULL;
        if (ctx) {
            typedef const unsigned char *(GL_CALL * GetString)(unsigned);
            GetString get = (GetString)SDL_GL_GetProcAddress("glGetString");
            const unsigned char *r = get ? get(0x1F01 /* GL_RENDERER */) : NULL;
            if (r)
                snprintf(hw->renderer, sizeof hw->renderer, "%s", (const char *)r);
            SDL_GL_DeleteContext(ctx);
        }
        if (w)
            SDL_DestroyWindow(w);
    }
}

int lc_play(char *err, int errsz, int wait, int *exit_code)
{
    const char *exe = lc_game_exe();

    if (exit_code)
        *exit_code = 0;
    if (!lc_has_disc()) {
        snprintf(err, (size_t)errsz, "The game files weren't found. %s", lc_disc_help());
        return -1;
    }
    if (!exe[0]) {
        snprintf(err, (size_t)errsz,
                 "gdl.exe isn't next to gdl-launcher.exe. Download it from the same release, or "
                 "build the game (docs/build.md).");
        return -1;
    }
#ifdef _WIN32
    {
        char cmd[1100], log_path[1100], dir[1024];
        const char *cfg;
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
        HANDLE log = INVALID_HANDLE_VALUE;
        static const char *const clear[] = {"GDL_HEADLESS", "GDL_FRAMES", "GDL_FIXED_CLOCK", "GDL_PAD_SCRIPT",
                                            "GDL_SHOT"};
        int i;

        /* A player's run, as play.bat sets it up. */
        for (i = 0; i < 5; i++)
            SetEnvironmentVariableA(clear[i], NULL);
        /* The extracted files if there are any, else the disc image. */
        if (lc_has_disc_dir()) {
            SetEnvironmentVariableA("GDL_DISC_DIR", lc_disc_dir());
            SetEnvironmentVariableA("GDL_DISC_IMAGE", NULL);
        } else {
            SetEnvironmentVariableA("GDL_DISC_IMAGE", lc_disc_image());
            SetEnvironmentVariableA("GDL_DISC_DIR", NULL);
        }
        SetEnvironmentVariableA("GDL_FROM_LAUNCHER", "1");
        cfg = gdl_config_path();
        if (cfg && *cfg) {
            snprintf(dir, sizeof dir, "%s", cfg);
            up(dir);
            snprintf(log_path, sizeof log_path, "%s" SEP "last-run.log", dir);
            log = CreateFileA(log_path, GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, NULL);
        }
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        if (log != INVALID_HANDLE_VALUE) {
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdOutput = si.hStdError = log;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        }
        snprintf(cmd, sizeof cmd, "\"%s\"", exe);
        snprintf(dir, sizeof dir, "%s", exe);
        up(dir);
        if (!CreateProcessA(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, dir, &si, &pi)) {
            snprintf(err, (size_t)errsz, "Windows couldn't start %s (error %lu).", exe, GetLastError());
            if (log != INVALID_HANDLE_VALUE)
                CloseHandle(log);
            return -1;
        }
        if (wait) {
            DWORD code = 0;
            WaitForSingleObject(pi.hProcess, INFINITE);
            GetExitCodeProcess(pi.hProcess, &code);
            if (exit_code)
                *exit_code = (int)code;
        }
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (log != INVALID_HANDLE_VALUE)
            CloseHandle(log);
        return 0;
    }
#else
    (void)wait;
    snprintf(err, (size_t)errsz, "The game runs on Windows only for now (the boot path, docs/boot.md).");
    return -1;
#endif
}

/* ---- HD textures (docs/hd-textures.md) ---- */

const char *lc_user_dir(void)
{
    static char dir[1024];
    size_t n;

    snprintf(dir, sizeof dir, "%s", gdl_config_path());
    n = strlen(dir);
    while (n > 0 && dir[n - 1] != '/' && dir[n - 1] != '\\')
        n--;
    while (n > 0 && (dir[n - 1] == '/' || dir[n - 1] == '\\'))
        n--;
    dir[n] = 0;
    return dir;
}

const char *lc_upscaler_dir(void)
{
    static char dir[1100];
    const char *env = getenv("GDL_UPSCALER_DIR");

    if (env && *env)
        snprintf(dir, sizeof dir, "%s", env);
    else
        snprintf(dir, sizeof dir, "%s" SEP "upscaler", lc_exe_dir());
    return dir;
}

const char *lc_hd_work_dir(void)
{
    static char dir[1100];

    snprintf(dir, sizeof dir, "%s" SEP "hd-textures-work", lc_user_dir());
    return dir;
}

const char *lc_hd_pack(int nx)
{
    static char path[2][1100];

    if (nx)
        snprintf(path[1], sizeof path[1], "%s" SEP "switch-sd" SEP "switch" SEP "gdl" SEP "hd-textures.gtp",
                 lc_user_dir());
    else
        snprintf(path[0], sizeof path[0], "%s" SEP "hd-textures.gtp", lc_user_dir());
    return path[nx ? 1 : 0];
}
