/* Portable mode switched on again after a copy that failed (lc_portable_set
 * in launcher_core.c, docs/saves.md): the first try, which can't copy one
 * of the saves, changes nothing and leaves nothing half-copied; the second
 * brings every file across, as it is by then. argv[1] is a scratch folder:
 * user/ in it stands for the per-user folder (SDL_GetPrefPath is replaced
 * by the target's definitions) and game/ for the game's (GDL_GAME_DIR). */
#include "gdl_platform.h"
#include "launcher_core.h"
#include "lc_copy.h"

#include <SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define drop_dir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0755)
#define drop_dir(p) rmdir(p)
#endif

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

static const char *root;

static const char *at(const char *name)
{
    static char ring[4][1200];
    static int i;

    i = (i + 1) % 4;
    snprintf(ring[i], sizeof ring[i], "%s/%s", root, name);
    return ring[i];
}

char *SDLCALL SDL_GetPrefPath(const char *org, const char *app)
{
    (void)org;
    (void)app;
    return SDL_strdup(at("user/"));
}

static void put_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    if (*value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

static void write_text(const char *name, const char *text)
{
    FILE *f = fopen(at(name), "wb");

    if (!f || fputs(text, f) < 0) {
        fprintf(stderr, "CHECK failed: the test can't write %s\n", at(name));
        exit(1);
    }
    fclose(f);
}

/* The file's text; "(none)" when it isn't there. */
static const char *text_of(const char *name)
{
    static char buf[512];
    FILE *f = fopen(at(name), "rb");
    size_t n;

    if (!f)
        return "(none)";
    n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

/* What an earlier run left, file by file. */
static void clear(void)
{
    static const char *const files[] = {"game/portable.txt", "game/user-data/gdl.ini", "game/user-data/saves/one",
                                        "game/user-data/saves/two", "user/gdl.ini", "user/saves/one", "user/saves/two",
                                        "game/user-data/gdl.ini.bak", "user/gdl.ini.bak"};
    static const char *const dirs[] = {"game/user-data/saves/two", "game/user-data/saves", "game/user-data", "game",
                                       "user/saves", "user"};
    size_t i;

    for (i = 0; i < sizeof files / sizeof *files; i++)
        remove(at(files[i]));
    for (i = 0; i < sizeof dirs / sizeof *dirs; i++)
        drop_dir(at(dirs[i]));
}

static int full_at_two(const char *step, const char *path)
{
    size_t n = strlen(path);

    return !strcmp(step, "write") && n > 3 && !strcmp(path + n - 3, "two") ? ENOSPC : 0;
}

int main(int argc, char **argv)
{
    char msg[1200];

    root = argc > 1 ? argv[1] : ".";
    clear();
    make_dir(at("user"));
    make_dir(at("user/saves"));
    make_dir(at("game"));
    write_text("user/gdl.ini", "[settings]\nversion = 8\n");
    write_text("user/saves/one", "an early save");
    write_text("user/saves/two", "the other save");
    put_env("GDL_USER_DIR", "");
    put_env("GDL_CONFIG", "");
    put_env("GDL_GAME_DIR", at("game"));
    gdl_config_load();

    /* The drive full at the second save: that copy fails. */
    lc_copy_hook = full_at_two;
    CHECK(lc_portable_set(1, msg, (int)sizeof msg) != 0);
    CHECK(strstr(msg, "nothing was switched") != NULL);
    CHECK(!lc_portable_on());
    CHECK(strcmp(text_of("game/user-data/gdl.ini"), "(none)") == 0);
    CHECK(strcmp(text_of("game/user-data/saves/one"), "(none)") == 0);
    CHECK(strcmp(text_of("user/saves/two"), "the other save") == 0);

    /* Tried again, after another save: everything comes across. */
    lc_copy_hook = NULL;
    write_text("user/saves/one", "a later save");
    CHECK(lc_portable_set(1, msg, (int)sizeof msg) == 0);
    CHECK(strstr(msg, "4 files were copied") != NULL);
    CHECK(lc_portable_on());
    CHECK(strcmp(text_of("game/user-data/saves/one"), "a later save") == 0);
    CHECK(strcmp(text_of("game/user-data/saves/two"), "the other save") == 0);
    CHECK(strstr(text_of("game/user-data/gdl.ini"), "[settings]") != NULL);
    CHECK(strcmp(text_of("user/saves/one"), "a later save") == 0);

    clear();
    if (failures) {
        fprintf(stderr, "portable_retry: %d check(s) failed: %s\n", failures, msg);
        return 1;
    }
    printf("portable_retry: ok\n");
    return 0;
}
