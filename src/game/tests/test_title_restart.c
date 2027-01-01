/* Going back to the start screen after an online or LAN game
 * (src/game/net_title.c). The program starts again, so what the player finds
 * there is what the next run is started with. The test stands in for the
 * system's "start this program" and for exit, and looks at what the next run
 * is handed:
 * - a joiner is at the start screen again, not in the lobby, with the room's
 *   code there for Join online, their own saves folder and every setting of
 *   their own as it was, whatever characters it has;
 * - a host is back in its lobby with its room, its settings and the players
 *   it removed;
 * - nothing of the last session's own settings stays;
 * - the window closes first, and a program that can't be started again, or
 *   a run without a start screen, ends with the code it was given.
 * - on the Switch, which hands on arguments and not an environment, the next
 *   run is told the same.
 * Not covered: the Switch's loader and Android's activity themselves, which
 * need the console. */
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "gdl_net.h"
#include "gdl_platform.h"

static int failures;

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d (%s): CHECK failed: %s\n", __FILE__, __LINE__, now_testing, #x);                    \
        }                                                                                                              \
    } while (0)

/* What the next run finds under a name is this text (NULL: not set). */
#define NEXT(name, want) next_has(__LINE__, name, want)

static const char *now_testing = "";

/* ---- the rest of the program ---- */

GdlConfig gdl_config;
int gdl_main_argc;
char **gdl_main_argv;
static const char *room; /* the session's room code; NULL for a LAN game */

const char *gdl_net_room_code(void)
{
    return room;
}

/* The settings file has none of these: the environment is all there is. */
static int net_closed; /* the others in a session were told */
void gdl_net_close(int quiet)
{
    (void)quiet;
    net_closed++;
}

const char *gdl_setting(const char *name)
{
    const char *v = getenv(name);

    return v && *v ? v : NULL;
}

/* Restart now's (test_game_restart.c). */
void gdl_video_options_next_run(void (*fn)(const char *env, const char *value))
{
    (void)fn;
}

static int closed;     /* the window and the sound have been closed */
static int started;    /* the program was started again */
static int can_start;  /* the system starts it */
static int right_one;  /* it was this program with this command line, after the window closed */
static int ended;      /* the code this run exits with; -1 before */
static jmp_buf gone;

void gdl_platform_shutdown(void)
{
    closed++;
}

static void leave_run(int code)
{
    ended = code;
    longjmp(gone, 1);
}

#ifdef _WIN32
/* The command line as the player's shortcut has it: spaces and quotes. */
static wchar_t line[] = L"\"C:\\My Games\\Dark Legacy\\gdl.exe\" --disc \"D:\\Discs\\Gauntlet (US).iso\"";

static wchar_t *command_line(void)
{
    return line;
}

static BOOL start_process(const wchar_t *exe, wchar_t *cmd, LPSECURITY_ATTRIBUTES a, LPSECURITY_ATTRIBUTES b,
                          BOOL inherit, DWORD flags, void *environment, const wchar_t *folder, STARTUPINFOW *si,
                          PROCESS_INFORMATION *pi)
{
    wchar_t self[MAX_PATH];

    (void)a, (void)b, (void)inherit, (void)flags, (void)folder, (void)si;
    GetModuleFileNameW(NULL, self, MAX_PATH);
    /* NULL: this process's own environment is the one handed on. */
    right_one = closed == 1 && !wcscmp(exe, self) && !wcscmp(cmd, line) && !environment;
    if (!can_start)
        return FALSE;
    started++;
    memset(pi, 0, sizeof *pi);
    return TRUE;
}

static BOOL close_handle(HANDLE h)
{
    (void)h;
    return TRUE;
}
#undef GetCommandLineW
#undef CreateProcessW
#undef CloseHandle
#define GetCommandLineW command_line
#define CreateProcessW start_process
#define CloseHandle close_handle
#else
static int start_process(const char *path, char *const *argv)
{
    right_one = closed == 1 && !strcmp(path, gdl_main_argv[0]) && argv == gdl_main_argv;
    if (!can_start)
        return -1;
    started++;
    longjmp(gone, 1); /* it takes this process over and never returns */
}
#define execv start_process
/* The made-up program is there (net_title.c's self_path looks). */
static int there(const char *path, int mode)
{
    (void)path, (void)mode;
    return 0;
}
#define access there
#endif
#define exit leave_run

/* The Switch's list of arguments is plain C: read here on a PC. */
#define GDL_TEST_SWITCH_ARGS
#include "../net_title.c"

#undef exit

/* ---- what the next run gets ---- */

static void set(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

/* What a program started now finds in its environment. */
static const char *next_run(const char *name)
{
#ifdef _WIN32
    static char v[8192];
    DWORD n = GetEnvironmentVariableA(name, v, sizeof v);

    return n && n < sizeof v ? v : NULL;
#else
    return getenv(name);
#endif
}

static void next_has(int line_no, const char *name, const char *want)
{
    const char *v = next_run(name);

    if (want ? v && !strcmp(v, want) : !v)
        return;
    failures++;
    fprintf(stderr, "%s:%d (%s): the next run has %s=\"%s\", not \"%s\"\n", __FILE__, line_no, now_testing, name,
            v ? v : "(not set)", want ? want : "(not set)");
}

/* Every name a session is played with. A run starts with none of them. */
static const char *const session[] = {
    "GDL_NET", "GDL_NET_ROOM", "GDL_NET_PLAYERS", "GDL_NET_LEAVE_AT", "GDL_NET_CUT", "GDL_NET_REBIND", "GDL_NET_SHOT",
    "GDL_NET_END_SHOT", "GDL_NET_THEN", "GDL_NET_OWN_USER_DIR", "GDL_NET_KEEP_ROOM", "GDL_NET_KEEP_SEATS",
    "GDL_NET_REMOVED", "GDL_NET_KICK", "GDL_NET_READY", "GDL_NET_ROOM_SET", "GDL_NET_LAST_ROOM", "GDL_RESTARTED",
    "GDL_USER_DIR", "GDL_FRAMES", "GDL_START_SCREEN", "GDL_DISC_IMAGE", "GDL_FULLSCREEN", "GDL_NET_SERVER",
    "GDL_DISC_LOST"};

static void new_run(const char *name)
{
    static char exe[] = "/opt/My Games/gdl", disc[] = "--disc", image[] = "Gauntlet \"DL\" (US).iso";
    static char *args[] = {exe, disc, image, NULL};

    now_testing = name;
    for (size_t i = 0; i < sizeof session / sizeof session[0]; i++)
        set(session[i], NULL);
    memset(&gdl_config, 0, sizeof gdl_config);
    gdl_main_argv = args;
    gdl_main_argc = 3;
    room = NULL;
    can_start = 1;
}

/* The game ends and goes back; 1 when the program was started again. */
static int back(int code, const char *next)
{
    closed = started = right_one = 0;
    ended = -1;
    if (!setjmp(gone))
        gdl_title_restart(code, next);
#ifdef _WIN32
    /* The new one is its own process there: this one ends, with no error. */
    CHECK(started ? ended == 0 : ended == code);
#endif
    return started == 1 && right_one;
}

/* ---- */

/* A joiner's game is over. */
static void joiner_goes_back(void)
{
    static const char disc[] = "D:/My Discs/Gauntlet \"Dark Legacy\"; 100% (US) | a=b.iso";
    static const char saves[] = "C:/Games/Saved Games; \"GDL\" | a=b";

    new_run("a joiner goes back");
    room = "K7QX2M";
    set("GDL_NET", "join-online");
    set("GDL_NET_ROOM", "K7QX2M");
    set("GDL_NET_PLAYERS", "4");
    set("GDL_NET_READY", "1");
    set("GDL_NET_KICK", "2");
    set("GDL_NET_LEAVE_AT", "900");
    set("GDL_NET_CUT", "30");
    set("GDL_NET_REBIND", "300");
    set("GDL_NET_SHOT", "a.ppm");
    set("GDL_NET_END_SHOT", "b.ppm");
    set("GDL_NET_LAST_ROOM", "AAAAAA");
    /* The player's own. */
    set("GDL_DISC_IMAGE", disc);
    set("GDL_FULLSCREEN", "1");
    set("GDL_NET_SERVER", "[::1]:47475");
    set("GDL_USER_DIR", "/host's/saves/netplay");
    set("GDL_NET_OWN_USER_DIR", saves);
    CHECK(back(0, NULL));
    NEXT("GDL_NET", "off"); /* the start screen, not the lobby again */
    NEXT("GDL_NET_LAST_ROOM", "K7QX2M");
    NEXT("GDL_USER_DIR", saves);
    NEXT("GDL_RESTARTED", "1");
    NEXT("GDL_DISC_IMAGE", disc);
    NEXT("GDL_FULLSCREEN", "1");
    NEXT("GDL_NET_SERVER", "[::1]:47475");
    NEXT("GDL_NET_ROOM", NULL);
    NEXT("GDL_NET_PLAYERS", NULL);
    NEXT("GDL_NET_READY", NULL);
    NEXT("GDL_NET_KICK", NULL);
    NEXT("GDL_NET_LEAVE_AT", NULL);
    NEXT("GDL_NET_CUT", NULL);
    NEXT("GDL_NET_REBIND", NULL);
    NEXT("GDL_NET_SHOT", NULL);
    NEXT("GDL_NET_END_SHOT", NULL);
    NEXT("GDL_NET_OWN_USER_DIR", NULL);
    NEXT("GDL_NET_THEN", NULL);

    /* And after another game in that run, started from the menu: the newer
     * room's code, everything else the same again. */
    room = "T7QX2N";
    CHECK(back(0, NULL));
    NEXT("GDL_NET", "off");
    NEXT("GDL_NET_LAST_ROOM", "T7QX2N");
    NEXT("GDL_USER_DIR", saves);
    NEXT("GDL_DISC_IMAGE", disc);
}

/* The saves folder: the player's own comes back, or none was set. */
static void saves_folder(void)
{
    new_run("no folder of their own");
    set("GDL_USER_DIR", "/host's/saves/netplay");
    set("GDL_NET_OWN_USER_DIR", "-");
    CHECK(back(0, NULL));
    NEXT("GDL_USER_DIR", NULL);
    NEXT("GDL_NET_OWN_USER_DIR", NULL);

    /* The usual case: the session never changed it. */
    new_run("the folder untouched");
    set("GDL_USER_DIR", "/games/our saves");
    CHECK(back(0, NULL));
    NEXT("GDL_USER_DIR", "/games/our saves");
}

/* A host ends its game: net.c says how the lobby comes back. */
static void host_goes_back(void)
{
    char next[600], removed[440] = "";

    new_run("a host goes back online");
    room = "K7QX2M";
    set("GDL_NET", "host-online");
    set("GDL_NET_REMOVED", "9.9.9.9");
    set("GDL_NET_KEEP_ROOM", "AAAAAA:1:1:0"); /* of the time before */
    CHECK(back(0, "host-online;GDL_NET_KEEP_ROOM=K7QX2M:12:0123456789abcdef:0;"
                  "GDL_NET_ROOM_SET=1,0,3,2,0,7,8,9,0"));
    NEXT("GDL_NET", "host-online"); /* the lobby, not the start screen */
    NEXT("GDL_NET_KEEP_ROOM", "K7QX2M:12:0123456789abcdef:0");
    NEXT("GDL_NET_ROOM_SET", "1,0,3,2,0,7,8,9,0");
    NEXT("GDL_NET_REMOVED", NULL); /* it removed nobody this time */
    NEXT("GDL_RESTARTED", "1");
    /* It leaves that lobby and joins a friend's game: when that is over, a
     * room it makes is a new one, private until it says otherwise. */
    room = "T7QX2N";
    CHECK(back(0, NULL));
    NEXT("GDL_NET", "off");
    NEXT("GDL_NET_KEEP_ROOM", NULL);
    NEXT("GDL_NET_ROOM_SET", NULL);

    new_run("a host goes back on a LAN");
    set("GDL_NET", "host");
    CHECK(back(0, "host;GDL_NET_KEEP_SEATS=203.0.113.20,0.0.0.0,203.0.113.22;GDL_NET_ROOM_SET=0,1,4,1,2,0,0,0,1"));
    NEXT("GDL_NET", "host");
    NEXT("GDL_NET_KEEP_SEATS", "203.0.113.20,0.0.0.0,203.0.113.22");
    NEXT("GDL_NET_ROOM_SET", "0,1,4,1,2,0,0,0,1");
    NEXT("GDL_NET_KEEP_ROOM", NULL);
    NEXT("GDL_NET_LAST_ROOM", NULL); /* a LAN game has no code */

    /* The most net.c hands over (its buffer's 512 bytes): the last player it
     * removed is still kept out. */
    new_run("a host that removed many");
    while (strlen(removed) + 16 < sizeof removed)
        snprintf(removed + strlen(removed), sizeof removed - strlen(removed), "%s203.0.113.%d", *removed ? "," : "",
                 100 + (int)(strlen(removed) / 12));
    snprintf(next, sizeof next, "host-online;GDL_NET_KEEP_ROOM=K7QX2M:12:0123456789abcdef:0;GDL_NET_REMOVED=%s",
             removed);
    CHECK(strlen(next) > 480 && strlen(next) < 512);
    CHECK(back(0, next));
    NEXT("GDL_NET_REMOVED", removed);
}

/* Runs that a script plays (GDL_NET_THEN): one item a run. */
static void scripted_runs(void)
{
    new_run("a script's runs");
    gdl_config.headless = 1;
    room = "K7QX2M";
    set("GDL_NET_THEN", "join-online;GDL_NET_ROOM=T7QX2N;GDL_NET_LEAVE_AT=300;GDL_USER_DIR=/a=b/c d|host||-");
    CHECK(back(3, NULL));
    NEXT("GDL_NET", "join-online");
    NEXT("GDL_NET_ROOM", "T7QX2N");
    NEXT("GDL_NET_LEAVE_AT", "300");
    NEXT("GDL_USER_DIR", "/a=b/c d");
    NEXT("GDL_NET_THEN", "host||-");
    CHECK(back(3, NULL));
    NEXT("GDL_NET", "host");
    NEXT("GDL_NET_ROOM", NULL);
    NEXT("GDL_NET_LEAVE_AT", NULL);
    NEXT("GDL_NET_THEN", "|-");
    CHECK(back(3, NULL));
    NEXT("GDL_NET", "off"); /* an item without a mode */

    /* Over a host's own lobby: "-" keeps it and adds to it, a mode replaces
     * the mode alone. */
    new_run("a script over a host");
    set("GDL_NET_THEN", "-;GDL_NET_PLAYERS=3");
    CHECK(back(0, "host-online;GDL_NET_KEEP_ROOM=K7QX2M:1:2:0"));
    NEXT("GDL_NET", "host-online");
    NEXT("GDL_NET_KEEP_ROOM", "K7QX2M:1:2:0");
    NEXT("GDL_NET_PLAYERS", "3");
    NEXT("GDL_NET_THEN", NULL);
}

/* [net] start_screen = 0, a run of so many frames, a hidden one: there is
 * no start screen to go to, so the game ends and nothing is started. */
static void no_start_screen(void)
{
    new_run("a hidden run");
    gdl_config.headless = 1;
    set("GDL_NET", "join");
    CHECK(!back(7, NULL));
    CHECK(started == 0 && ended == 7);
    NEXT("GDL_NET", "join");
    /* But a host's lobby is somewhere to go. */
    CHECK(back(7, "host;GDL_NET_KEEP_SEATS=1.2.3.4,0.0.0.0,0.0.0.0"));

    new_run("a run of 600 frames");
    set("GDL_FRAMES", "600");
    CHECK(!back(7, NULL));
    CHECK(started == 0 && ended == 7);
    set("GDL_FRAMES", "0"); /* no limit: a player's run */
    CHECK(back(7, NULL));

    new_run("no start screen");
    set("GDL_START_SCREEN", "0");
    CHECK(!back(0, NULL));
    CHECK(started == 0 && ended == 0);
    set("GDL_START_SCREEN", "1");
    CHECK(back(0, NULL));
}

/* The game can't go on (a disc file that can't be read, an error of its own):
 * the start screen, which says so once; a hidden run ends with the code. */
static int stop(void (*how)(void))
{
    closed = started = right_one = net_closed = 0;
    ended = -1;
    if (!setjmp(gone)) {
        how();
        return -1; /* it came back to the game */
    }
    return started == 1 && right_one;
}

static void fatal(void)
{
    gdl_title_fatal(71);
}

static void stopped(void)
{
    new_run("a disc file is lost");
    CHECK(!gdl_title_was_lost());
    CHECK(stop(gdl_title_disc_lost) == 1 && net_closed == 1);
    NEXT("GDL_NET", "off");
    NEXT("GDL_DISC_LOST", "1");
    CHECK(gdl_title_was_lost() && !gdl_title_was_lost());
    NEXT("GDL_DISC_LOST", NULL);

    new_run("a disc file is lost in a hidden run");
    gdl_config.headless = 1;
    CHECK(stop(gdl_title_disc_lost) == 0 && ended == 72);

    /* No start screen: the game's own message box is left to say it. */
    new_run("a disc file is lost with no start screen");
    set("GDL_START_SCREEN", "0");
    CHECK(stop(gdl_title_disc_lost) == -1 && net_closed == 0);

    new_run("an error of the game's");
    CHECK(stop(fatal) == 1 && net_closed == 1);
    NEXT("GDL_DISC_LOST", NULL);
    new_run("an error in a hidden run");
    gdl_config.headless = 1;
    CHECK(stop(fatal) == 0 && ended == 71);
}

/* The program is gone (an update or the player moved it): the game closes
 * with the code it was given, its window already gone. */
static void cannot_start(void)
{
    new_run("it can't be started again");
    can_start = 0;
    CHECK(!back(4, NULL));
    CHECK(right_one && started == 0 && ended == 4 && closed == 1);
#ifndef _WIN32
    /* Started without a name of its own. */
    gdl_main_argc = 0;
    CHECK(!back(4, NULL));
    CHECK(!right_one && ended == 4 && closed == 1);
#endif
}

/* The argument as main.c takes it at the next start: its value, or NULL when
 * it isn't there or is there twice. */
static const char *argument(const char *args, const char *name)
{
    static char value[2048];
    size_t n = strlen(name);
    int found = 0;

    /* The program first, in quotes. */
    args = args[0] == '"' ? strchr(args + 1, '"') : NULL;
    while (args && *args) {
        args += strcspn(args, " ");
        args += strspn(args, " ");
        if (strncmp(args, name, n) != 0 || args[n] != '=')
            continue;
        snprintf(value, sizeof value, "%.*s", (int)strcspn(args + n + 1, " "), args + n + 1);
        found++;
    }
    return found == 1 ? value : NULL;
}

static void told(int line_no, const char *args, const char *name, const char *want)
{
    const char *v = argument(args, name);

    if (want ? v && !strcmp(v, want) : !v)
        return;
    failures++;
    fprintf(stderr, "%s:%d (%s): the next run isn't told %s=%s: %s\n", __FILE__, line_no, now_testing, name,
            want ? want : "(nothing)", args);
}
#define TOLD(args, name, want) told(__LINE__, args, name, want)

/* The Switch has no environment to hand on: the next run starts with this
 * one's arguments and what the start screen or the lobby needs. */
static void on_the_switch(void)
{
    static char nro[] = "sdmc:/switch/my games/gdl.nro", server[] = "GDL_NET_SERVER=relay.example:47475",
                net[] = "GDL_NET=host-online", most[] = "GDL_NET_PLAYERS=2", other[] = "--other";
    static char *args[] = {nro, server, net, most, other, NULL};
    char next[2048];

    new_run("a Switch host goes back");
    gdl_main_argv = args;
    gdl_main_argc = 5;
    room = "K7QX2M";
    set("GDL_NET_SERVER", "relay.example:47475");
    set("GDL_NET", "host-online");
    set("GDL_NET_PLAYERS", "2");
    CHECK(back(0, "host-online;GDL_NET_KEEP_ROOM=K7QX2M:12:0123456789abcdef:0;GDL_NET_ROOM_SET=0,1,2,2,0,7,8,9,1;"
                  "GDL_NET_REMOVED=203.0.113.9"));
    CHECK(switch_args(next, sizeof next) == 0);
    CHECK(!strncmp(next, "\"sdmc:/switch/my games/gdl.nro\" ", 32));
    TOLD(next, "GDL_NET", "host-online");
    TOLD(next, "GDL_NET_KEEP_ROOM", "K7QX2M:12:0123456789abcdef:0");
    TOLD(next, "GDL_NET_REMOVED", "203.0.113.9");
    TOLD(next, "GDL_NET_ROOM_SET", "0,1,2,2,0,7,8,9,1"); /* closed, two players, Hard ... as it was */
    TOLD(next, "GDL_NET_LAST_ROOM", "K7QX2M");
    TOLD(next, "GDL_RESTARTED", "1");
    TOLD(next, "GDL_NET_SERVER", "relay.example:47475"); /* its own argument */
    TOLD(next, "GDL_NET_PLAYERS", NULL);                 /* for that session alone */

    /* A LAN host; then a joiner, back at the start screen. */
    new_run("a Switch LAN host goes back");
    gdl_main_argv = args;
    gdl_main_argc = 1;
    CHECK(back(0, "host;GDL_NET_KEEP_SEATS=203.0.113.20,0.0.0.0,0.0.0.0"));
    CHECK(switch_args(next, sizeof next) == 0);
    TOLD(next, "GDL_NET", "host");
    TOLD(next, "GDL_NET_KEEP_SEATS", "203.0.113.20,0.0.0.0,0.0.0.0");
    CHECK(back(0, NULL));
    CHECK(switch_args(next, sizeof next) == 0);
    TOLD(next, "GDL_NET", "off");
    TOLD(next, "GDL_NET_KEEP_SEATS", NULL);
    TOLD(next, "GDL_DISC_LOST", NULL);
    /* Stopped over a disc file: the next run is told there too. */
    CHECK(stop(gdl_title_disc_lost) == 1);
    CHECK(switch_args(next, sizeof next) == 0);
    TOLD(next, "GDL_DISC_LOST", "1");
    CHECK(gdl_title_was_lost());
    /* More than the loader takes: told so, not cut short. */
    CHECK(switch_args(next, 40) == -1);
}

int main(void)
{
    joiner_goes_back();
    saves_folder();
    host_goes_back();
    scripted_runs();
    no_start_screen();
    stopped();
    cannot_start();
    on_the_switch();
    if (failures) {
        fprintf(stderr, "title_restart: %d check%s failed\n", failures, failures == 1 ? "" : "s");
        return 1;
    }
    printf("title_restart: ok\n");
    return 0;
}
