/* Which launcher takes the invite links by itself when its window opens
 * (lc_links_auto in lc_links.c; docs/online.md, "Invite links"): a release
 * with the game next to it, never a dev build, which would take them from
 * the player's installed one. Nothing real changes: on Windows the registry
 * calls are stand-ins that count the writes, on Linux the .desktop file goes
 * under argv[1], a scratch folder, and there is no xdg-mime to run.
 * lc_links.c is included below, after them. */
#include "gdl_update.h"
#include "launcher_core.h"
#include "lc_links.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

/* ---- update_version.c, whole: the test picks the version ---- */

static const char *version;

const char *gdl_version(void)
{
    return version;
}

const char *gdl_update_current(void)
{
    return version;
}

const char *gdl_update_default_url(void)
{
    return "";
}

const char *gdl_update_mode(const char *setting)
{
    (void)setting;
    return "apply";
}

int gdl_update_notify_only(const char *setting)
{
    (void)setting;
    return 0;
}

/* ---- launcher_core.c: a launcher with the game next to it ---- */

const char *lc_exe_dir(void)
{
    return "/games/legacy-unbound";
}

const char *lc_game_exe(void)
{
    return "/games/legacy-unbound/gdl";
}

const char *lc_app_bundle(void)
{
    return "";
}

int lc_play(char *err, int errsz, int wait, int *exit_code)
{
    (void)err, (void)errsz, (void)wait, (void)exit_code;
    return -1;
}

/* ---- the system ---- */

#ifdef _WIN32
#include <windows.h>

static int writes;

static LONG count_write(HKEY *key)
{
    *key = NULL;
    writes++;
    return ERROR_ACCESS_DENIED;
}

static LONG nothing_there(HKEY *key)
{
    *key = NULL;
    return ERROR_FILE_NOT_FOUND;
}

#define RegCreateKeyExA(root, path, zero, cls, options, sam, security, key, what) count_write(key)
#define RegOpenKeyExA(root, path, options, sam, key) nothing_there(key)

/* How often the launcher tried to take the links since the last call. */
static int taken(void)
{
    int n = writes;

    writes = 0;
    return n;
}
#else
#include <unistd.h>

static char desktop[1200];

static int taken(void)
{
    return remove(desktop) == 0;
}
#endif

#include "../lc_links.c"

int main(int argc, char **argv)
{
#ifdef _WIN32
    (void)argc;
    (void)argv;
    _putenv_s("GDL_NO_LINKS", "");
#else
    const char *root = argc > 1 ? argv[1] : ".";
    char data[1100];

    /* HOME too: nothing reaches the player's own ~/.local. */
    snprintf(data, sizeof data, "%s", root);
    snprintf(desktop, sizeof desktop, "%s/applications/legacy-unbound-invite.desktop", root);
    setenv("XDG_DATA_HOME", data, 1);
    setenv("HOME", data, 1);
    setenv("PATH", data, 1);
    unsetenv("GDL_NO_LINKS");
#endif
    (void)taken();

    version = "dev";
    lc_links_auto();
    CHECK(!taken());

    version = "1.2.0";
    lc_links_auto();
    CHECK(taken());

    if (failures) {
        fprintf(stderr, "links_dev: %d check(s) failed\n", failures);
        return 1;
    }
    printf("links_dev: ok\n");
    return 0;
}
