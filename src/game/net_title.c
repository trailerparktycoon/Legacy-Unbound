/* Back to the start screen after a netplay session (include/gdl_net.h's
 * gdl_net_title_hook, docs/netplay.md "Leaving").
 *
 * The game can't be taken back to its first frame in place: the decomp's
 * code keeps its state in globals and on its own heap from the frame it
 * started. So the game starts again, from the start: on the PC a new
 * gdl.exe with the same command line, then this one exits; on the Switch
 * the loader starts this gdl.nro again in the same process (envSetNextLoad;
 * where the loader can't, the game exits as before); on Android the app's
 * StartAgain activity starts it in a new process once this one has gone
 * (GameActivity.startAgain). Nothing of the game or the session is left
 * over, and the next session starts as the first did.
 *
 * What the next run needs comes in its environment (on the Switch, as
 * GDL_NAME=value arguments, as nxlink's are; on Android, in the intent):
 * - GDL_NET=off: the start screen, not the lobby again;
 * - GDL_NET_LAST_ROOM: the online room's code, for Join online to fill in;
 * - GDL_USER_DIR back to the player's own (a joiner played from the host's
 *   saves in <user>/netplay; net.c kept the own one in GDL_NET_OWN_USER_DIR);
 * - GDL_RESTARTED=1: the log goes on (GDL_LOG appends).
 *
 * A host that ends a game goes back to its lobby instead: net.c passes
 * `next`, a GDL_NET_THEN item ("host-online;GDL_NET_KEEP_ROOM=...", the
 * room kept; docs/netplay.md "Rejoining"). So does a console that joins
 * again because the host left ("join-online;GDL_NET_ROOM=...;
 * GDL_NET_REJOIN=...", docs/netplay-joining.md).
 *
 * Tests and headless runs: the start screen never shows headless, so the
 * run only starts again when GDL_NET_THEN (or net.c's `next`) says what the
 * next run does: `mode;NAME=value;...|mode;...`, each item a GDL_NET mode
 * (or "off") and settings for the run after this one; the rest goes on to
 * the run after that. Over a `next`, an item's mode "-" keeps next's mode
 * and only adds its settings. Without either a headless run exits as
 * before.
 *
 * The title screen's Options > Graphics starts the game again the same way
 * (gdl_game_restart, "Restart now", gfx_restart.c), with no session behind
 * it: the next run gets the player's own arguments and environment, no
 * room and no GDL_NET_THEN, whether or not there is a start screen. */
#include "gdl_disc_pick.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_video_options.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__SWITCH__)
#include <switch.h>
#elif defined(__ANDROID__)
#include <SDL_system.h>
#include <jni.h>
#else
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <unistd.h>
#endif

extern int gdl_main_argc;     /* src/platform/sdl/main.c */
extern char **gdl_main_argv;
void gdl_title_restart(int code, const char *next);
int gdl_game_restart_can(void);
void gdl_game_restart(void);

/* Settings for one session only: never carried to the next run (a GDL_NET_THEN
 * item may set them again). */
static const char *const once[] = {"GDL_NET", "GDL_NET_ROOM", "GDL_NET_INVITE", "GDL_NET_PLAYERS", "GDL_NET_LEAVE_AT",
                                   "GDL_NET_CUT", "GDL_NET_REBIND", "GDL_NET_SHOT", "GDL_NET_END_SHOT",
                                   "GDL_NET_THEN", "GDL_NET_OWN_USER_DIR", "GDL_NET_KEEP_ROOM", "GDL_NET_ROOM_SET",
                                   "GDL_NET_KEEP_SEATS", "GDL_NET_REMOVED", "GDL_NET_KICK", "GDL_NET_READY",
                                   "GDL_NET_BACK", "GDL_NET_REJOIN", NULL};

/* Every setting put for the next run, set or taken away: the Switch's
 * loader hands on nothing but arguments, so switch_args names them all.
 * The names are literals or in next_env's buffers. */
static const char *given[64];
static int ngiven;

static void put(const char *name, const char *value)
{
    int i = 0;

    while (i < ngiven && strcmp(given[i], name) != 0)
        i++;
    if (i == ngiven && ngiven < (int)(sizeof given / sizeof given[0]))
        given[ngiven++] = name;
#ifdef _WIN32
    /* Both the C library's copy and the process's, which CreateProcess
     * hands on. */
    _putenv_s(name, value ? value : "");
    SetEnvironmentVariableA(name, value);
#else
    if (value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

/* One item, "mode;NAME=value;...": a mode of "-" keeps the one set. */
static void apply_item(char *item)
{
    char *kv = strchr(item, ';');

    if (kv)
        *kv++ = 0;
    if (strcmp(item, "-") != 0)
        put("GDL_NET", *item ? item : "off");
    while (kv && *kv) {
        char *next = strchr(kv, ';'), *eq;
        if (next)
            *next++ = 0;
        eq = strchr(kv, '=');
        if (eq) {
            *eq = 0;
            put(kv, eq + 1);
        }
        kv = next;
    }
}

/* The environment for the next run: net.c's `next`, then GDL_NET_THEN's
 * first item over it. */
static void next_env(const char *next, const char *then)
{
    static char buf[4096], nbuf[512];
    const char *own = getenv("GDL_NET_OWN_USER_DIR"), *room = gdl_net_room_code();
    char ownbuf[1024], *rest;

    snprintf(ownbuf, sizeof ownbuf, "%s", own ? own : "");
    snprintf(buf, sizeof buf, "%s", then ? then : "");
    snprintf(nbuf, sizeof nbuf, "%s", next ? next : "");
    for (int i = 0; once[i]; i++)
        put(once[i], NULL);
    if (own)
        put("GDL_USER_DIR", strcmp(ownbuf, "-") == 0 ? NULL : ownbuf);
    put("GDL_NET", "off");
    if (room && *room)
        put("GDL_NET_LAST_ROOM", room);
    put("GDL_RESTARTED", "1");
    if (nbuf[0])
        apply_item(nbuf);
    if (!buf[0])
        return;
    rest = strchr(buf, '|');
    if (rest) {
        *rest++ = 0;
        put("GDL_NET_THEN", rest);
    }
    apply_item(buf);
}

#if defined(__SWITCH__) || defined(GDL_TEST_SWITCH_ARGS) /* the test's, on a PC */
/* " NAME=value", in quotes where the value (a folder) holds a space. */
static size_t add_arg(char *out, size_t n, size_t cap, const char *name, const char *value)
{
    const char *q = strchr(value, ' ') ? "\"" : "";

    return n < cap ? n + (size_t)snprintf(out + n, cap - n, " %s%s=%s%s", q, name, value, q) : n;
}

/* The next NRO's arguments: this one's path, then every GDL_ setting this
 * run was started with or that put() set, as nxlink passes them. */
static int switch_args(char *out, size_t cap)
{
    size_t n;
    const char *self = gdl_main_argc > 0 ? gdl_main_argv[0] : NULL;

    if (!self)
        return -1;
    n = (size_t)snprintf(out, cap, "\"%s\"", self);
    for (int i = 1; i < gdl_main_argc; i++) {
        const char *a = gdl_main_argv[i], *eq = a ? strchr(a, '=') : NULL;
        char name[64];
        const char *v;
        int dup = 0;
        if (!eq || strncmp(a, "GDL_", 4) != 0 || (size_t)(eq - a) >= sizeof name)
            continue;
        snprintf(name, sizeof name, "%.*s", (int)(eq - a), a);
        for (int k = 0; k < ngiven; k++)
            dup |= strcmp(given[k], name) == 0;
        v = getenv(name);
        if (dup || !v)
            continue;
        n = add_arg(out, n, cap, name, v);
    }
    for (int k = 0; k < ngiven; k++) {
        const char *v = getenv(given[k]);
        if (v && *v)
            n = add_arg(out, n, cap, given[k], v);
    }
    return n < cap ? 0 : -1;
}
#endif

#ifdef __ANDROID__
extern char **environ;

/* Hands every GDL_ setting of the next run to GameActivity.startAgain,
 * which starts the app again in a new process once this one has gone. The
 * disc image's descriptor is this process's: the next one opens its own. */
static int android_again(void)
{
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject act = env ? (jobject)SDL_AndroidGetActivity() : NULL;
    jobjectArray arr;
    jmethodID m;
    int n = 0, k = 0;

    if (!act)
        return -1;
    for (char **e = environ; *e; e++)
        n += strncmp(*e, "GDL_", 4) == 0 && strncmp(*e, "GDL_DISC_IMAGE=fd:", 18) != 0;
    arr = (*env)->NewObjectArray(env, n, (*env)->FindClass(env, "java/lang/String"), NULL);
    for (char **e = environ; arr && *e && k < n; e++)
        if (strncmp(*e, "GDL_", 4) == 0 && strncmp(*e, "GDL_DISC_IMAGE=fd:", 18) != 0)
            (*env)->SetObjectArrayElement(env, arr, k++, (*env)->NewStringUTF(env, *e));
    m = arr ? (*env)->GetMethodID(env, (*env)->GetObjectClass(env, act), "startAgain", "([Ljava/lang/String;)Z") : NULL;
    if (!m || (*env)->ExceptionCheck(env) || !(*env)->CallBooleanMethod(env, act, m, arr) ||
        (*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return -1;
    }
    return 0;
}
#endif

#if !defined(_WIN32) && !defined(__SWITCH__) && !defined(__ANDROID__)
/* The program to start again: argv[0], or where that isn't a file here (a
 * bare name the shell found in PATH) the running program's own path. */
static const char *self_path(void)
{
    static char self[4096];
    const char *a = gdl_main_argc > 0 ? gdl_main_argv[0] : NULL;

    if (a && strchr(a, '/') && access(a, X_OK) == 0)
        return a;
#ifdef __APPLE__
    {
        uint32_t size = sizeof self;
        if (_NSGetExecutablePath(self, &size) != 0)
            return NULL;
    }
#else
    {
        ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
        if (n <= 0)
            return NULL;
        self[n] = 0;
    }
#endif
    return gdl_main_argc > 0 && access(self, X_OK) == 0 ? self : NULL;
}
#endif

static void start_again(int code, int stay);

void gdl_title_restart(int code, const char *next)
{
    const char *then = getenv("GDL_NET_THEN"), *frames = getenv("GDL_FRAMES"), *on = gdl_setting("GDL_START_SCREEN");
    const char *pick = getenv("GDL_PICK_DISC");
    /* As gdl_start_screen decides (net_screen.c): headless, test and
     * hardware runs (GDL_FRAMES) and [net] start_screen = 0 have none.
     * Android's picker (GDL_PICK_DISC, disc_first there) shows with
     * start_screen = 0 too, as the Game files page does elsewhere. */
    int none = gdl_config.headless || (frames && *frames && strcmp(frames, "0") != 0) ||
               (on && strcmp(on, "0") == 0 && !(pick && *pick));

    if (none && !(then && *then) && !next) {
        printf("gdl: net: back to the start screen: this run has none, so it ends (exit %d)\n", code);
        fflush(stdout);
        exit(code);
    }
    next_env(next, then);
    printf(next ? "gdl: net: back to the lobby: the game starts again\n"
                : "gdl: net: back to the start screen: the game starts again\n");
    fflush(stdout);
    start_again(code, 0);
}

/* Whether gdl_game_restart can work here: on the Switch only where the
 * loader can start this NRO again (not under every launcher). */
int gdl_game_restart_can(void)
{
#if defined(__SWITCH__)
    return gdl_main_argc > 0 && envHasNextLoad();
#elif defined(_WIN32) || defined(__ANDROID__)
    return 1;
#else
    return self_path() != NULL;
#endif
}

/* Restart now on the title screen's Options > Graphics (gfx_restart.c):
 * the game starts again as its player started it, with the settings as
 * they are now. They are in gdl.ini already; a variable set outside the
 * game would win over it there, so the choice made on the page goes to the
 * next run in that variable (gdl_video_options_next_run). Comes back only
 * where the game couldn't be started again and nothing is closed yet. */
void gdl_game_restart(void)
{
    static char pad[1024];
    const char *test = getenv("GDL_GFX_RESTART_TEST");

    next_env(NULL, NULL);
    put("GDL_NET_LAST_ROOM", NULL);
    gdl_video_options_next_run(put);
    /* tools/scripts/feature_check.py: the next run's own pad script. */
    if (test && *test && strlen(test) < sizeof pad) {
        strcpy(pad, test); /* put may move the environment */
        put("GDL_PAD_SCRIPT", pad);
        put("GDL_GFX_RESTART_TEST", "");
    }
    printf("gdl: graphics: Restart now: the game starts again\n");
    fflush(stdout);
    start_again(1, 1);
}

/* This run ends and the game starts again, with the environment as it is
 * now. Where it can't, the game closes with exit code `code`, or with
 * `stay` goes on if nothing is closed yet (the Switch, Android). */
static void start_again(int code, int stay)
{
#ifdef _WIN32
    (void)stay;
    {
        static wchar_t exe[MAX_PATH], cmd[32768];
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);

        wcsncpy(cmd, GetCommandLineW(), sizeof cmd / sizeof cmd[0] - 1);
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
        /* The window and the audio go first: one window at a time. */
        gdl_platform_shutdown();
        if (n == 0 || n >= MAX_PATH || !CreateProcessW(exe, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
            printf("gdl: net: couldn't start the game again (error %lu); it closes\n", (unsigned long)GetLastError());
            fflush(stdout);
            exit(code);
        }
        printf("gdl: net: started again as process %lu\n", (unsigned long)pi.dwProcessId);
        fflush(stdout);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        exit(0);
    }
#elif defined(__SWITCH__)
    {
        static char args[2048];
        if (!envHasNextLoad() || switch_args(args, sizeof args) != 0 ||
            R_FAILED(envSetNextLoad(gdl_main_argv[0], args))) {
            printf("gdl: net: the loader can't start this NRO again; the game %s\n", stay ? "goes on" : "closes");
            fflush(stdout);
            if (stay)
                return;
            exit(code);
        }
        /* exit runs gdl_platform_shutdown (atexit), then the loader starts
         * this NRO again in this process (docs/switch.md, "Starting again
         * from the Homebrew Menu"). */
        exit(0);
    }
#elif defined(__ANDROID__)
    /* The process is the app's (app_process), not a program to exec:
     * StartAgain, in a process of its own, waits for this one to end, then
     * starts the app again (docs/android.md). exit writes the game's files
     * as at a Quit. */
    if (android_again() != 0) {
        printf("gdl: net: couldn't start the game again; it %s\n", stay ? "goes on" : "closes");
        fflush(stdout);
        if (stay)
            return;
        exit(code);
    }
    exit(0);
#else
    {
        const char *self = self_path();

        (void)stay;
        gdl_platform_shutdown();
        if (self)
            execv(self, gdl_main_argv);
    }
    printf("gdl: net: couldn't start the game again; it closes\n");
    fflush(stdout);
    exit(code);
#endif
}

/* A file of the disc's can't be opened or read (gdl_disc_failed,
 * fakelib_files.c). Back to the start screen, which says so; a headless or
 * test run ends with exit code 72. Returns when the player has turned the
 * start screen off ([net] start_screen = 0): the game's own message box is
 * all there is then. */
void gdl_title_disc_lost(void)
{
    const char *frames = getenv("GDL_FRAMES"), *on = gdl_setting("GDL_START_SCREEN");

    if (!gdl_config.headless && !(frames && *frames && strcmp(frames, "0") != 0) && on && strcmp(on, "0") == 0)
        return;
    gdl_net_close(0); /* the others in a session hear of it now */
#ifdef __ANDROID__
    /* DiscActivity.java asks, before the game starts. */
    put("GDL_PICK_DISC", "lost");
#else
    put("GDL_DISC_LOST", "1");
#endif
    gdl_title_restart(72, NULL);
}

/* The game stopped with an error of its own (fatal_log.c): back to the start
 * screen, which offers to report it, as after a crash. Without one the run
 * ends with the code. */
void gdl_title_fatal(int code)
{
    gdl_net_close(0);
    gdl_title_restart(code, NULL);
}

/* 1 when this run started because of gdl_title_disc_lost; only the first
 * time it's asked. */
int gdl_title_was_lost(void)
{
    const char *lost = getenv("GDL_DISC_LOST");
    int r = lost && *lost == '1';

    if (r)
        put("GDL_DISC_LOST", NULL);
    return r;
}
