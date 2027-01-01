/* net_title.c's gdl_game_restart (Options > Graphics, Restart now), for
 * real: this program sets up what a run may hold, starts itself again
 * through it, and the second run checks what it was given. ctest sees the
 * second run's exit code, since a process here replaces itself.
 *
 *     test_game_restart one "two words" */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_video_options.h"

int gdl_game_restart_can(void);
void gdl_game_restart(void);

int gdl_main_argc;
char **gdl_main_argv;
GdlConfig gdl_config;
static int shut;

void gdl_platform_shutdown(void)
{
    shut = 1;
}
const char *gdl_setting(const char *env)
{
    /* [net] start_screen = 0: a Restart now works without that screen. */
    return strcmp(env, "GDL_START_SCREEN") == 0 ? "0" : NULL;
}
const char *gdl_net_room_code(void)
{
    return "QRST";
}
void gdl_net_close(int keep_room) /* gdl_title_disc_lost's */
{
    (void)keep_room;
}
/* The page's choice for a setting whose variable was set outside. */
void gdl_video_options_next_run(void (*fn)(const char *env, const char *value))
{
    fn("GDL_INTERPOLATE", "0");
}

static int fails;
static void is(const char *name, const char *want)
{
    const char *v = getenv(name);

    if ((v == NULL) != (want == NULL) || (v && strcmp(v, want) != 0)) {
        printf("FAIL: %s is %s, not %s\n", name, v ? v : "unset", want ? want : "unset");
        fails++;
    }
}

int main(int argc, char **argv)
{
    gdl_main_argc = argc;
    gdl_main_argv = argv;
    if (!getenv("GDL_RESTARTED")) {
        /* As after an online game, started by a test's GDL_NET_THEN. */
        setenv("GDL_NET", "host-online", 1);
        setenv("GDL_NET_ROOM", "ABCD", 1);
        setenv("GDL_NET_LAST_ROOM", "ABCD", 1);
        setenv("GDL_NET_THEN", "join;GDL_NET_PLAYERS=2|off", 1);
        setenv("GDL_NET_KEEP_ROOM", "ABCD:1:2", 1);
        setenv("GDL_NET_OWN_USER_DIR", "/own", 1);
        setenv("GDL_USER_DIR", "/own/netplay", 1);
        /* The player's own. */
        setenv("GDL_INTERPOLATE", "1", 1);
        setenv("GDL_SCALE", "2", 1);
        setenv("GDL_START_SCREEN", "0", 1);
        setenv("OTHER_THING", "kept", 1);
        if (argc != 3 || !gdl_game_restart_can()) {
            printf("FAIL: can't start %s again\n", argc ? argv[0] : "nothing");
            return 1;
        }
        gdl_game_restart();
        printf("FAIL: gdl_game_restart came back\n");
        return 1;
    }
    is("GDL_RESTARTED", "1");
    is("GDL_NET", "off");
    is("GDL_NET_ROOM", NULL);
    is("GDL_NET_LAST_ROOM", NULL);
    is("GDL_NET_THEN", NULL);
    is("GDL_NET_KEEP_ROOM", NULL);
    is("GDL_NET_OWN_USER_DIR", NULL);
    is("GDL_USER_DIR", "/own");
    is("GDL_INTERPOLATE", "0");
    is("GDL_SCALE", "2");
    is("GDL_START_SCREEN", "0");
    is("OTHER_THING", "kept");
    if (argc != 3 || strcmp(argv[1], "one") != 0 || strcmp(argv[2], "two words") != 0) {
        printf("FAIL: the arguments weren't kept (%d)\n", argc);
        fails++;
    }

    /* A name the shell found in PATH names no file here: this program's
     * own path starts it all the same. Once more round, then done. */
    if (!fails && !getenv("OTHER_ROUND")) {
        static char bare[] = "no-such-program";
        setenv("OTHER_ROUND", "1", 1);
        argv[0] = bare;
        if (!gdl_game_restart_can()) {
            printf("FAIL: a bare name can't be started again\n");
            return 1;
        }
        gdl_game_restart();
        return 1;
    }
    (void)shut;
    printf(fails ? "game_restart: %d FAILED\n" : "game_restart: ok\n", fails);
    return fails ? 1 : 0;
}
