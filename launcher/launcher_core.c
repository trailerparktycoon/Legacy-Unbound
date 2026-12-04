/* The launcher's jobs (launcher_core.h). */
#include "launcher_core.h"

#include "gdl_disc_find.h"
#include "gdl_platform.h"
#include "xapi_internal.h"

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
#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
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
static const char *install_dir(void)
{
    static char dir[1024];

    if (gdl_app_folder(dir, sizeof dir, lc_exe_dir()))
        return dir;
    return lc_exe_dir();
}

/* An install keeps the game next to the launcher as the Switch keeps it in
 * sdmc:/switch/gdl: the extracted files in disc\, or the disc image as
 * gdl.iso. A checkout keeps the files in assets\disc. */
static int has_xbe(const char *dir)
{
    char probe[1100];

    /* Default.xbe as well off Windows (gdl_disc_find.h). */
    return gdl_find_ci(probe, sizeof probe, dir, "default.xbe");
}

const char *lc_disc_dir(void)
{
    const char *env = getenv("GDL_DISC_DIR");

    if (env && *env) {
        snprintf(disc, sizeof disc, "%s", env);
        return disc;
    }
    snprintf(disc, sizeof disc, "%s" SEP "disc", install_dir());
    /* A checkout (play.bat above the launcher) keeps them in assets\disc. */
    if (!has_xbe(disc) && strcmp(lc_root(), lc_exe_dir()) != 0)
        snprintf(disc, sizeof disc, "%s" SEP "assets" SEP "disc", lc_root());
    return disc;
}

const char *lc_disc_image(void)
{
    const char *env = getenv("GDL_DISC_IMAGE");

    if (env && *env) {
        snprintf(image, sizeof image, "%s", env);
        if (!exists(image))
            image[0] = 0;
    } else if (!gdl_find_ci(image, sizeof image, install_dir(), "gdl.iso")) {
        image[0] = 0;
    }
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
    GdlXiso iso;
    GdlXisoEntry e;
    int ok;

    if (!path || !*path || gdl_xiso_open(&iso, path) != 0)
        return 0;
    ok = gdl_xiso_lookup(&iso, "default.xbe", &e) == 0 && !(e.attributes & GDL_XISO_ATTR_DIRECTORY) && e.size > 0;
    gdl_xiso_close(&iso);
    return ok;
}

const char *lc_disc_where(void)
{
    return lc_has_disc_dir() || !lc_disc_image()[0] ? lc_disc_dir() : lc_disc_image();
}

const char *lc_disc_help(void)
{
    static char help[1400];

    snprintf(help, sizeof help,
#ifdef __linux__
             "Put your own disc image next to gdl-launcher as gdl.iso"
#elif defined(__APPLE__)
             "Put your own disc image next to Legacy Unbound as gdl.iso"
#else
             "Put your own disc image next to gdl-launcher.exe as gdl.iso"
#endif
             " (%s" SEP "gdl.iso), or the files "
             "extracted from it in a folder named disc there.",
             install_dir());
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
    if (!lc_has_disc()) {
        snprintf(err, (size_t)errsz, "The game files weren't found. %s", lc_disc_help());
        return -1;
    }
    /* Any file named gdl.iso passed, and the game then stopped at its own
     * Play with no word on a Mac (v0.9.0): look inside it first. */
    if (!lc_has_disc_dir() && !lc_image_ok(lc_disc_image())) {
        snprintf(err, (size_t)errsz,
                 "%s isn't an Xbox disc image with the game on it, or it's damaged. Use an image of the US "
                 "Xbox release (a .iso, not a .cso, .chd or archive), or the files extracted from it in a "
                 "folder named disc next to it.",
                 lc_disc_image());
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
