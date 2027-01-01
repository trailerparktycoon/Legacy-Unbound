/* The launcher's jobs (launcher_core.h). */
#include "launcher_core.h"

#include "gdl_disc_find.h"
#include "gdl_disc_pick.h"
#include "gdl_own_path.h"
#include "gdl_platform.h"
#include "gdl_portable.h"
#include "gdl_replace.h"
#include "gdl_savebundle.h"
#include "lc_copy.h"
#include "xapi_internal.h"

#include <SDL.h>
#include <ctype.h>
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
#ifndef _WIN32
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <sys/wait.h>
#endif
#ifdef __APPLE__
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

static char exe_dir[1024], root[1024], disc[1024], image[1024], game[1024];
/* lc_play set GDL_USER_DIR for the game (portable mode). */
static int portable_env_ours;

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
#ifdef __APPLE__
    /* The executable's own folder: in an app bundle SDL's base path is
     * Contents/Resources, and the game is next to the launcher in
     * Contents/MacOS (docs/macos.md). */
    if (!exe_dir[0]) {
        char raw[PATH_MAX], real[PATH_MAX];
        uint32_t n = sizeof raw;
        if (_NSGetExecutablePath(raw, &n) == 0 && realpath(raw, real)) {
            snprintf(exe_dir, sizeof exe_dir, "%s", real);
            up(exe_dir);
        }
    }
#endif
    if (!exe_dir[0]) {
        char *b = gdl_base_path();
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

const char *lc_app_bundle(void)
{
#ifdef __APPLE__
    /* <name>.app/Contents/MacOS/gdl-launcher: the bundle's own folder. */
    static char app[1024];
    const char *d = lc_exe_dir();
    size_t n = strlen(d);
    const char *tail = "/Contents/MacOS";

    if (!app[0] && n > strlen(tail) && !strcmp(d + n - strlen(tail), tail)) {
        snprintf(app, sizeof app, "%.*s", (int)(n - strlen(tail)), d);
        if (strlen(app) < 4 || strcmp(app + strlen(app) - 4, ".app") != 0)
            app[0] = 0;
    }
    return app;
#else
    return "";
#endif
}

/* Where a player puts their disc: next to the launcher, or on a Mac next to
 * the app (nothing goes inside a signed bundle). */
const char *lc_install_dir(void)
{
    static char dir[1024];

    if (gdl_app_folder(dir, sizeof dir, lc_exe_dir()))
        return dir;
    return lc_exe_dir();
}

static int has_xbe(const char *dir)
{
    char probe[1100];

    /* Default.xbe as well off Windows (gdl_disc_find.h). */
    return gdl_find_ci(probe, sizeof probe, dir, "default.xbe");
}

static int disc_kind; /* 0 none, 1 disc is the folder, 2 image is the image */
static int disc_video; /* none, and the disc folder holds only VIDEO_TS */
static int disc_lost;  /* gdl_disc_check's answer for a pick that can't be used, else 0 */
static char lost_name[200];
static int disc_known;
static Uint32 disc_at, disc_took; /* the last look's end, and its length in ms */

static void disc_find(void)
{
    const char *dir = getenv("GDL_DISC_DIR"), *img = getenv("GDL_DISC_IMAGE"), *picked = gdl_setting("GDL_DISC_PATH");

    disc_kind = disc_lost = 0;
    image[0] = 0;
    if (dir && *dir) {
        snprintf(disc, sizeof disc, "%s", dir);
        disc_kind = has_xbe(disc) ? 1 : 0;
    } else {
        snprintf(disc, sizeof disc, "%s" SEP "disc", lc_install_dir());
    }
    if (disc_kind)
        return;
    if (img && *img) {
        /* As it is: Play says what is wrong with it. */
        snprintf(image, sizeof image, "%s", img);
        if (exists(image))
            disc_kind = 2;
        else
            image[0] = 0;
        return;
    }
    if (dir && *dir)
        return;
    if (picked && *picked && (disc_lost = gdl_disc_check(picked)) == GDL_DISC_OK) {
        if (gdl_disc_is_folder(picked)) {
            snprintf(disc, sizeof disc, "%s", picked);
            disc_kind = 1;
        } else {
            snprintf(image, sizeof image, "%s", picked);
            disc_kind = 2;
        }
        return;
    }
    if (disc_lost)
        gdl_disc_name(picked, lost_name, sizeof lost_name);
    if (has_xbe(disc)) {
        disc_kind = 1;
        return;
    }
    /* A checkout (play.bat above the launcher) keeps them in assets\disc. */
    if (strcmp(lc_root(), lc_exe_dir()) != 0) {
        char assets[1100];
        snprintf(assets, sizeof assets, "%s" SEP "assets" SEP "disc", lc_root());
        if (has_xbe(assets)) {
            snprintf(disc, sizeof disc, "%s", assets);
            disc_kind = 1;
            return;
        }
    }
    if (gdl_disc_image_in(lc_install_dir(), image, sizeof image))
        disc_kind = 2;
}

static void disc_read(void)
{
    Uint32 from = SDL_GetTicks();
    char dir[1100];

    disc_find();
    snprintf(dir, sizeof dir, "%s" SEP "disc", lc_install_dir());
    disc_video = !disc_kind && (gdl_disc_video_only(disc) || gdl_disc_video_only(dir));
    disc_known = 1;
    disc_at = SDL_GetTicks();
    disc_took = disc_at - from;
}

int lc_disc_due(int asked, unsigned took, unsigned ago)
{
    if (ago < 1000)
        return 0;
    return asked || took < 250 || ago / 20 >= took;
}

void lc_disc_again(int asked)
{
    if (!disc_known || lc_disc_due(asked, disc_took, SDL_GetTicks() - disc_at))
        disc_read();
}

int lc_disc_known(void)
{
    return disc_known;
}

/* The window asks on every frame, so this never reads the files again by
 * itself: a pick on a network machine that is off, or on a drive that has
 * gone, can hold one look for 40 seconds, and the window with it. */
static int disc_look(void)
{
    if (!disc_known)
        disc_read();
    return disc_kind;
}

const char *lc_disc_dir(void)
{
    disc_look();
    return disc;
}

const char *lc_disc_image(void)
{
    disc_look();
    return image;
}

int lc_has_disc_dir(void)
{
    return disc_look() == 1;
}

int lc_has_disc(void)
{
    return disc_look() != 0;
}

/* path from the current folder, whole: the game, and the launcher's next
 * start, have another current folder. */
static void whole_path(char *out, size_t n, const char *path)
{
#ifdef _WIN32
    DWORD k = GetFullPathNameA(path, (DWORD)n, out, NULL);

    if (k == 0 || k >= n)
        snprintf(out, n, "%s", path);
#else
    char cwd[1024];

    while (path[0] == '.' && path[1] == '/')
        path += 2 + strspn(path + 2, "/");
    if (path[0] != '/' && getcwd(cwd, sizeof cwd))
        snprintf(out, n, "%s/%s", strcmp(cwd, "/") ? cwd : "", path);
    else
        snprintf(out, n, "%s", path);
#endif
}

int lc_disc_set(const char *path)
{
    char whole[2048] = "";
    int r = GDL_DISC_OK;

    if (path && *path) {
        whole_path(whole, sizeof whole, path);
        r = gdl_disc_check(whole);
    }
    if (r != GDL_DISC_OK)
        return r;
    if (gdl_setting_save("GDL_DISC_PATH", whole) != 0)
        return -1;
    /* This pick from here on, over what the launcher was started with. */
#ifdef _WIN32
    _putenv_s("GDL_DISC_DIR", "");
    _putenv_s("GDL_DISC_IMAGE", "");
#else
    unsetenv("GDL_DISC_DIR");
    unsetenv("GDL_DISC_IMAGE");
#endif
    disc_read();
    return r;
}

/* xiso.c's one call into the game's host layer (hostfs.c there). */
int gdl_host_seek(FILE *f, int64_t pos)
{
#ifdef _MSC_VER
    return _fseeki64(f, pos, SEEK_SET);
#else
    return fseeko(f, (off_t)pos, SEEK_SET);
#endif
}

int lc_image_ok(const char *path)
{
    return gdl_disc_check(path) == GDL_DISC_OK;
}

const char *lc_disc_where(void)
{
    return lc_has_disc_dir() || !lc_disc_image()[0] ? lc_disc_dir() : lc_disc_image();
}

const char *lc_hd_disc(void)
{
    lc_disc_again(1);
    if (lc_has_disc_dir())
        return lc_disc_dir();
    return lc_image_ok(lc_disc_image()) ? lc_disc_image() : "";
}

int lc_disc_video_only(void)
{
    disc_look();
    return disc_video;
}

const char *lc_disc_lost(int *why)
{
    disc_look();
    if (why)
        *why = disc_lost;
    return disc_lost ? lost_name : "";
}

const char *lc_disc_help(void)
{
    static char lost[400];

    if (lc_disc_lost(NULL)[0]) {
        /* As the game's start screen says it (net_screen.c, disc_first). */
        snprintf(lost, sizeof lost, "%s: %s", lost_name, gdl_disc_check_text(disc_lost));
        return lost;
    }
    /* LU issue #2: a PC's DVD drive reads an Xbox disc's video part only. */
    if (lc_disc_video_only())
        return "The disc folder holds only VIDEO_TS. That's the disc's small video part, the only part a PC's "
               "DVD drive can read, and the game isn't in it. The game needs a full image of your disc, made "
               "on an Xbox or a drive made for dumping Xbox discs. It can have any name: choose it under Game files.";
    return "Click Game files and choose your own disc image (.iso). It can have any name and be in any folder.";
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
#elif defined(__linux__) || defined(__APPLE__)
    /* The Linux folder build (docs/linux.md): gdl next to the launcher, as
     * both are in a build folder and in package_linux.py's folder. On a
     * Mac, the same in a build folder and in the app's Contents/MacOS. */
    snprintf(game, sizeof game, "%s" SEP "gdl", lc_exe_dir());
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
        SDL_Window *w = SDL_CreateWindow("", 0, 0, 16, 16,
                                         SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN | SDL_WINDOW_ALLOW_HIGHDPI);
        SDL_GLContext ctx = w ? SDL_GL_CreateContext(w) : NULL;
#ifdef __APPLE__
        if (w) {
            /* Real pixels: a Retina Mac's display mode is in points, as
             * many as the window's own drawable has per point. */
            int ww = 0, wh = 0, dw = 0, dh = 0;
            SDL_GetWindowSize(w, &ww, &wh);
            SDL_GL_GetDrawableSize(w, &dw, &dh);
            if (ww > 0 && wh > 0 && dw > ww && dh > wh) {
                hw->screen_w = (int)((long long)hw->screen_w * dw / ww);
                hw->screen_h = (int)((long long)hw->screen_h * dh / wh);
            }
        }
#endif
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

/* The last run's log becomes previous-run.log before a new run writes
 * last-run.log, so a report after a crash still has it (docs/report.md). */
static void keep_last_log(const char *dir, const char *log_path)
{
    char prev[1100];

    snprintf(prev, sizeof prev, "%s" SEP "previous-run.log", dir);
    if (exists(log_path)) {
        remove(prev);
        rename(log_path, prev);
    }
}

int lc_play(char *err, int errsz, int wait, int *exit_code)
{
    const char *exe = lc_game_exe();

    if (exit_code)
        *exit_code = 0;
    lc_disc_again(1);
    if (!lc_has_disc()) {
        snprintf(err, (size_t)errsz, "The game files weren't found. %s", lc_disc_help());
        return -1;
    }
    /* The game would stop at its own Play with no word on a Mac (v0.9.0):
     * look inside the image first. */
    if (!lc_has_disc_dir() && !lc_image_ok(lc_disc_image())) {
        snprintf(err, (size_t)errsz, "%s can't be used. %s", lc_disc_image(),
                 gdl_disc_check_text(gdl_disc_check(lc_disc_image())));
        return -1;
    }
    if (!exe[0]) {
#ifdef __APPLE__
        snprintf(err, (size_t)errsz,
                 "gdl isn't next to gdl-launcher. Download the app again from the release, or "
                 "build the game (docs/macos.md).");
#elif defined(__linux__)
        snprintf(err, (size_t)errsz,
                 "gdl isn't next to gdl-launcher. Download it from the same release, or "
                 "build the game (docs/linux.md).");
#else
        snprintf(err, (size_t)errsz,
                 "gdl.exe isn't next to gdl-launcher.exe. Download it from the same release, or "
                 "build the game (docs/build.md).");
#endif
        return -1;
    }
    {
        /* Portable mode: the game gets the launcher's folder by name, so the
         * two agree even when they aren't side by side (a build folder). */
        char pd[1024];
        int on = !lc_portable_locked() && gdl_portable_dir(pd, sizeof pd);
#ifdef _WIN32
        if (on || portable_env_ours)
            _putenv_s("GDL_USER_DIR", on ? pd : ""); /* "" removes it */
#else
        if (on)
            setenv("GDL_USER_DIR", pd, 1);
        else if (portable_env_ours)
            unsetenv("GDL_USER_DIR");
#endif
        portable_env_ours = on;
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
            keep_last_log(dir, log_path);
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
        /* Not with the launcher's error mode (launcher.c): a missing DLL is still
         * named by Windows, or the game would just not appear. */
        if (!CreateProcessA(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_DEFAULT_ERROR_MODE, NULL, dir, &si,
                            &pi)) {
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
#elif defined(__linux__)
    {
        char log_path[1100], dir[1024];
        const char *cfg;
        static const char *const clear[] = {"GDL_HEADLESS", "GDL_FRAMES", "GDL_FIXED_CLOCK", "GDL_PAD_SCRIPT",
                                            "GDL_SHOT"};
        pid_t pid;
        int i;

        /* A player's run, as on Windows above. */
        for (i = 0; i < 5; i++)
            unsetenv(clear[i]);
        if (lc_has_disc_dir()) {
            setenv("GDL_DISC_DIR", lc_disc_dir(), 1);
            unsetenv("GDL_DISC_IMAGE");
        } else {
            setenv("GDL_DISC_IMAGE", lc_disc_image(), 1);
            unsetenv("GDL_DISC_DIR");
        }
        setenv("GDL_FROM_LAUNCHER", "1", 1);
        log_path[0] = 0;
        cfg = gdl_config_path();
        if (cfg && *cfg) {
            snprintf(dir, sizeof dir, "%s", cfg);
            up(dir);
            snprintf(log_path, sizeof log_path, "%s" SEP "last-run.log", dir);
            keep_last_log(dir, log_path);
        }
        snprintf(dir, sizeof dir, "%s", exe);
        up(dir);
        pid = fork();
        if (pid < 0) {
            snprintf(err, (size_t)errsz, "Couldn't start %s (%s).", exe, strerror(errno));
            return -1;
        }
        if (pid == 0) {
            if (log_path[0]) {
                int fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd >= 0) {
                    dup2(fd, 1);
                    dup2(fd, 2);
                    if (fd > 2)
                        close(fd);
                }
            }
            if (chdir(dir) == 0)
                execl(exe, exe, (char *)NULL);
            _exit(127);
        }
        /* Without wait the GUI quits right after; the game carries on. */
        if (wait) {
            int status = 0;
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
                ;
            if (exit_code)
                *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        }
        return 0;
    }
#elif defined(__APPLE__)
    {
        /* As on Linux, with posix_spawn. In the app the game runs in the
         * settings folder (its run files land in the current folder, and
         * nothing may be written inside the signed bundle). */
        char log_path[1100], dir[1024];
        const char *cfg;
        static const char *const clear[] = {"GDL_HEADLESS", "GDL_FRAMES", "GDL_FIXED_CLOCK", "GDL_PAD_SCRIPT",
                                            "GDL_SHOT"};
        posix_spawn_file_actions_t fa;
        char *argv[2];
        pid_t pid;
        int i, rc;

        for (i = 0; i < 5; i++)
            unsetenv(clear[i]);
        if (lc_has_disc_dir()) {
            setenv("GDL_DISC_DIR", lc_disc_dir(), 1);
            unsetenv("GDL_DISC_IMAGE");
        } else {
            setenv("GDL_DISC_IMAGE", lc_disc_image(), 1);
            unsetenv("GDL_DISC_DIR");
        }
        setenv("GDL_FROM_LAUNCHER", "1", 1);
        log_path[0] = 0;
        cfg = gdl_config_path();
        if (cfg && *cfg) {
            snprintf(dir, sizeof dir, "%s", cfg);
            up(dir);
            snprintf(log_path, sizeof log_path, "%s" SEP "last-run.log", dir);
            keep_last_log(dir, log_path);
        }
        if (lc_app_bundle()[0] && lc_user_dir()[0]) {
            snprintf(dir, sizeof dir, "%s", lc_user_dir());
        } else {
            snprintf(dir, sizeof dir, "%s", exe);
            up(dir);
        }
        posix_spawn_file_actions_init(&fa);
        if (log_path[0]) {
            posix_spawn_file_actions_addopen(&fa, 1, log_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            posix_spawn_file_actions_adddup2(&fa, 1, 2);
        }
        /* The _np name: posix_spawn_file_actions_addchdir is macOS 26 on,
         * and the app runs from macOS 13. */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        posix_spawn_file_actions_addchdir_np(&fa, dir);
#pragma clang diagnostic pop
        argv[0] = (char *)exe;
        argv[1] = NULL;
        rc = posix_spawn(&pid, exe, &fa, NULL, argv, environ);
        posix_spawn_file_actions_destroy(&fa);
        if (rc != 0) {
            snprintf(err, (size_t)errsz, "Couldn't start %s (%s).", exe, strerror(rc));
            return -1;
        }
        if (wait) {
            int status = 0;
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
                ;
            if (exit_code)
                *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
        }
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
    else if (lc_app_bundle()[0])
        /* Never inside the app: that breaks its signature, an update
         * replaces it, and a translocated app is read-only. */
        snprintf(dir, sizeof dir, "%s" SEP "upscaler", lc_user_dir());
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

/* ---- Portable mode (gdl_portable.h) ---- */

int lc_portable_locked(void)
{
    const char *u = getenv("GDL_USER_DIR");
    /* GDL_USER_DIR from outside wins over portable mode; lc_play's own
     * doesn't count. */
    return u && *u && !portable_env_ours;
}

int lc_portable_on(void)
{
    char d[1024];
    return !lc_portable_locked() && gdl_portable_dir(d, sizeof d);
}

const char *lc_portable_game_dir(void)
{
    static char d[1024];
    if (!gdl_portable_game_dir(d, sizeof d))
        d[0] = 0;
    return d;
}

static int is_dir(const char *p)
{
#ifdef _WIN32
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat s;
    return stat(p, &s) == 0 && S_ISDIR(s.st_mode);
#endif
}

static int make_dir(const char *p)
{
#ifdef _WIN32
    CreateDirectoryA(p, NULL);
#else
    mkdir(p, 0755);
#endif
    return is_dir(p) ? 0 : -1;
}

/* What a user folder holds: whole saves, and settings that say something (a
 * gdl.ini cut to nothing by a full disk doesn't count). */
typedef struct Holds {
    int saves, settings;
    unsigned long hash; /* of the saves */
} Holds;

static void look(const char *dir, Holds *h)
{
    static GdlLus b;
    static char buf[65536];
    char p[1100];
    size_t n = 0;
    FILE *f;

    h->saves = gdl_lus_read(dir, &b);
    h->hash = gdl_lus_hash(&b);
    snprintf(p, sizeof p, "%s" SEP "gdl.ini", dir);
    if ((f = fopen(p, "rb")) != NULL) {
        n = fread(buf, 1, sizeof buf, f);
        fclose(f);
    }
    h->settings = n > 0 && memchr(buf, '=', n) != NULL;
}

/* The saves of from as a .lus file in to, for Import saves: its name in
 * name, one already there when it holds the same. 0, or -1. */
static int leave_saves_file(const char *from, const char *to, unsigned long hash, char *name, size_t n, int *made)
{
    static GdlLusFile files[40];
    static GdlLus b;
    char path[GDL_LUS_PATH];
    const char *dirs[2], *leaf = path;
    int count;

    *made = 0;
    dirs[0] = to;
    dirs[1] = NULL;
    count = gdl_lus_list(dirs, files, (int)(sizeof files / sizeof files[0]));
    for (int i = 0; i < count; i++)
        if (gdl_lus_load(files[i].path, &b) == GDL_LUS_OK && gdl_lus_hash(&b) == hash) {
            snprintf(name, n, "%s", files[i].name);
            return 0;
        }
    if (gdl_lus_write_saves(from, to, "saves", path, sizeof path) != 0)
        return -1;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            leaf = p + 1;
    snprintf(name, n, "%s", leaf);
    *made = 1;
    return 0;
}

static int same_dir(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a == '\\' ? '/' : *a, y = *b == '\\' ? '/' : *b;
#ifdef _WIN32
        x = (char)tolower((unsigned char)x);
        y = (char)tolower((unsigned char)y);
#endif
        if (x != y)
            return 0;
    }
    while (*a == '/' || *a == '\\')
        a++;
    while (*b == '/' || *b == '\\')
        b++;
    return !*a && !*b;
}

/* Why a copy stopped, and what to do about it. */
static void copy_trouble(const LcCopy *c, const char *to, char *msg, size_t n)
{
    switch (c->why) {
    case LC_COPY_READ:
        snprintf(msg, n,
                 "%s couldn't be read, so nothing was switched and your files are as they were. Close the game if it "
                 "is running, then try again.",
                 c->bad);
        return;
    case LC_COPY_FULL:
        snprintf(msg, n,
                 "There isn't enough space for your files in %s, so nothing was switched. Free some space on that "
                 "drive, then try again.",
                 to);
        return;
    case LC_COPY_BIG:
        snprintf(msg, n,
                 "%s is too big for that drive (one formatted as FAT32 takes files up to 4 GB), so nothing was "
                 "switched. Use a drive formatted as exFAT, or move that file out of your user folder first.",
                 c->bad);
        return;
    case LC_COPY_PATH:
        snprintf(msg, n,
                 "The path of %s is too long, so nothing was switched. Move the game to a folder with a shorter "
                 "path, then try again.",
                 c->bad);
        return;
    default:
        snprintf(msg, n,
                 "%s couldn't be written, so nothing was switched. Check that the drive isn't full or read-only, "
                 "then try again.",
                 c->bad);
    }
}

int lc_portable_set(int on, char *msg, int msgsz)
{
    static const char *const saves_only[] = {"U", NULL}, *const saves_backups[] = {"U", "backups", NULL};
    static const char *const settings_only[] = {"gdl.ini", NULL}, *const state[] = {"sync-state.txt", NULL};
    char game[1024], marker[1100], ready[1110], portable[1100], from[1100], to[1100], probe[1200], file[300] = "";
    char *pref;
    int rc = 0, made = 0, whole = 0;
    Holds had, has;
    LcCopy c;
    FILE *f;

    msg[0] = 0;
    if (lc_portable_locked()) {
        snprintf(msg, (size_t)msgsz, "GDL_USER_DIR is set, so the game uses %s whatever this says.",
                 getenv("GDL_USER_DIR"));
        return -1;
    }
    if (!gdl_portable_game_dir(game, sizeof game)) {
        snprintf(msg, (size_t)msgsz, "The game's own folder couldn't be found.");
        return -1;
    }
    snprintf(marker, sizeof marker, "%s" SEP GDL_PORTABLE_MARKER, game);
    snprintf(ready, sizeof ready, "%s.tmp", marker);
    snprintf(portable, sizeof portable, "%s" SEP GDL_PORTABLE_FOLDER, game);
    pref = gdl_pref_path();
    snprintf(from, sizeof from, "%s", lc_user_dir());
    if (on) {
        snprintf(to, sizeof to, "%s", portable);
    } else {
        snprintf(to, sizeof to, "%s", pref ? pref : "");
        {
            size_t n = strlen(to);
            while (n > 1 && (to[n - 1] == '/' || to[n - 1] == '\\'))
                to[--n] = 0;
        }
    }
    SDL_free(pref);
    if (!to[0]) {
        snprintf(msg, (size_t)msgsz, "The per-user folder couldn't be found.");
        return -1;
    }
    if (on == lc_portable_on()) {
        snprintf(msg, (size_t)msgsz, "Already using %s.", from);
        return 0;
    }
    /* 1. The new folder and a test that it can be written, and portable.txt
     *    under another name until everything else is in place. */
    snprintf(probe, sizeof probe, "%s" SEP ".write-test", to);
    f = on ? fopen(ready, "wb") : NULL;
    if (f) {
        fputs("Portable mode: Legacy Unbound keeps its settings, saves, HD pack and logs in the\n"
              "user-data folder next to this file. Delete this file (or switch it off in the\n"
              "launcher's Graphics page) to go back to the per-user folder.\n",
              f);
        rc = gdl_replace_close(f);
    }
    if ((on && !f) || rc != 0 || make_dir(to) != 0 || !(f = fopen(probe, "wb")) || (fclose(f), remove(probe)) != 0) {
        remove(ready);
        snprintf(msg, (size_t)msgsz,
                 on ? "%s can't be written to, so nothing was changed. Move the game to a folder you own "
                      "(not Program Files or a read-only drive) and try again."
                    : "%s can't be written to, so nothing was changed. Free some space on that drive or make the "
                      "folder writable, then try again.",
                 on ? game : to);
        return -1;
    }
    /* 2. The files there now, into the new folder: all of them when it has
     *    neither settings nor saves of its own, else the one of the two it
     *    lacks. Saves of its own are used as they are, and the ones in use
     *    now left beside them as a file to import. A copy, never a move:
     *    the old folder stays as it was (lc_copy.h). */
    memset(&c, 0, sizeof c);
    memset(&had, 0, sizeof had);
    if (from[0])
        look(from, &had);
    look(to, &has);
    if (from[0] && is_dir(from) && !same_dir(from, to)) {
        char backups[1200];
        snprintf(backups, sizeof backups, "%s" SEP "backups", to);
        whole = !has.saves && !has.settings;
        if (whole)
            rc = lc_copy(from, to, NULL, NULL, game, &c);
        else if (!has.saves && had.saves)
            /* The state is about the saves that were there: gone too. */
            rc = lc_copy(from, to, is_dir(backups) ? saves_only : saves_backups, state, game, &c);
        else if (!has.settings && had.settings)
            rc = lc_copy(from, to, settings_only, NULL, game, &c);
        if (rc != 0) {
            copy_trouble(&c, to, msg, (size_t)msgsz);
            lc_copy_free(&c);
            remove(ready);
            return -1;
        }
        if (has.saves && had.saves && has.hash != had.hash &&
            leave_saves_file(from, to, had.hash, file, sizeof file, &made) != 0) {
            lc_copy_undo(&c);
            lc_copy_free(&c);
            remove(ready);
            snprintf(msg, (size_t)msgsz,
                     "Your saves couldn't be written to %s, so nothing was switched. Free some space on that drive, "
                     "then try again.",
                     to);
            return -1;
        }
    }
    /* 3. The marker on or off: the switch itself. */
    if (on)
        rc = gdl_replace_file(ready, marker);
    else
        rc = remove(marker) == 0 || !exists(marker) ? 0 : -1;
    if (rc != 0) {
        remove(ready);
        lc_copy_undo(&c);
        lc_copy_free(&c);
        if (made) {
            snprintf(probe, sizeof probe, "%.850s" SEP "%s", to, file);
            remove(probe);
        }
        snprintf(msg, (size_t)msgsz,
                 on ? "%s couldn't be written, so nothing was switched. Check that the game's folder isn't read-only."
                    : "%s couldn't be removed, so nothing was switched. Delete it by hand to go back to your user "
                      "folder.",
                 marker);
        return -1;
    }
    gdl_config_load();
    disc_known = 0; /* its own pick */
    if (file[0])
        snprintf(msg, (size_t)msgsz,
                 "Now using %s, which already had %d save%s of its own. The %d you used until now %s there as a file, "
                 "%s: Import saves on the Play page brings %s in. %s is left as it was.",
                 to, has.saves, has.saves == 1 ? "" : "s", had.saves, had.saves == 1 ? "is" : "are", file,
                 had.saves == 1 ? "it" : "them", from);
    else if (whole)
        snprintf(msg, (size_t)msgsz, "Now using %s. %d file%s copied there from %s, which is left as it was.",
                 to, c.files, c.files == 1 ? " was" : "s were", from);
    else if (!has.saves && had.saves)
        snprintf(msg, (size_t)msgsz,
                 "Now using %s, which already had settings. Your %d save%s copied there from %s, which is left as it "
                 "was.",
                 to, had.saves, had.saves == 1 ? " was" : "s were", from);
    else if (!same_dir(from, to))
        snprintf(msg, (size_t)msgsz, "Now using %s, which already had %s; %s is left as it was.", to,
                 has.settings ? "settings" : "saves", from);
    else
        snprintf(msg, (size_t)msgsz, "Now using %s.", to);
    lc_copy_free(&c);
    return 0;
}
