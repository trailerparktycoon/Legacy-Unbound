/* Invite links in the launcher (lc_links.c; docs/online.md, "Invite links").
 *
 * A right room code starts the game in that room, whatever case it was typed
 * in. A wrong one starts nothing, sets nothing and says why. When the game
 * can't start, the reason reaches the caller.
 *
 * A release launcher with the game beside it makes itself the system's
 * handler for legacy-unbound:// links when its window opens: a click then
 * starts it with the link as its one argument. It takes the links over from
 * another launcher (a moved install), changes nothing when they are its own
 * already, and leaves them alone when told to or with no game beside it.
 *
 * Nothing real is started or changed. launcher_core.c is left out: its
 * lc_play, lc_game_exe, lc_exe_dir and lc_app_bundle are here, and so is all
 * of update_version.c, so the test picks its version. lc_links.c is included
 * below, after the system's calls in it are replaced: on Windows the registry
 * is a few values in memory, on Linux the .desktop file goes under the test's
 * own folder and there is no xdg-mime to run. On both, the launcher's own
 * path is the one the test gives. A Mac's app claims the links in its
 * Info.plist, so only what the launcher says about that is checked there. */
#include "lc_test.h"

#include "gdl_update.h"
#include "launcher_core.h"
#include "lc_links.h"

#ifdef _WIN32
#include <windows.h> /* as lc_links.c does */
#endif

#define LINK "legacy-unbound://join/K7QX2M"
#define RELEASE "0.9.7"

#ifdef _WIN32
#define FIRST_DIR "C:\\Program Files\\Legacy Unbound"
#define MOVED_DIR "D:\\My games\\Legacy Unbound"
#define SLASH "\\"
#define EXE ".exe"
#else
#define FIRST_DIR "/opt/Legacy Unbound"
#define MOVED_DIR "/srv/My games/Legacy Unbound"
#define SLASH "/"
#define EXE ""
#endif

/* ---- update_version.c's part ---- */

static const char *version = RELEASE;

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

/* ---- launcher_core.c's part ---- */

static char own_dir[1500], own_path[1600]; /* the launcher's folder and program */
static char game_exe[1600];                /* the game it finds, "" none */
static const char *app_bundle = "";

static const char *play_fails; /* why the game can't start; NULL: it starts */
static int plays;              /* how often it was started */
static int play_wait;          /* the last start waited for the game to end */
static char play_net[64], play_room[64];

const char *lc_exe_dir(void)
{
    return own_dir;
}

const char *lc_game_exe(void)
{
    return game_exe;
}

const char *lc_app_bundle(void)
{
    return app_bundle;
}

/* A setting as a program started now would get it. */
static void game_env(const char *name, char *out, size_t n)
{
#ifdef _WIN32
    if (!GetEnvironmentVariableA(name, out, (DWORD)n))
        snprintf(out, n, "(not set)");
#else
    const char *v = getenv(name);
    snprintf(out, n, "%s", v ? v : "(not set)");
#endif
}

int lc_play(char *err, int errsz, int wait, int *exit_code)
{
    (void)exit_code;
    plays++;
    play_wait = wait;
    game_env("GDL_NET", play_net, sizeof play_net);
    game_env("GDL_NET_ROOM", play_room, sizeof play_room);
    if (!play_fails)
        return 0;
    snprintf(err, (size_t)errsz, "%s", play_fails);
    return -1;
}

/* The launcher runs from dir, with the game beside it. */
static void install_at(const char *dir)
{
    snprintf(own_dir, sizeof own_dir, "%s", dir);
    snprintf(own_path, sizeof own_path, "%s" SLASH "gdl-launcher" EXE, dir);
    snprintf(game_exe, sizeof game_exe, "%s" SLASH "gdl" EXE, dir);
}

/* ---- the system's part ---- */

#if defined(_WIN32) || defined(__linux__)

/* What a program gets from a command line with the link in mark's place:
 * its own path into prog, its first argument into arg (both LT_PATH), split
 * at the spaces outside double quotes. How many words there are. */
static int start_with(const char *command, const char *mark, const char *link, char *prog, char *arg)
{
    char line[4000], *out = NULL;
    const char *at = strstr(command, mark), *p;
    size_t k = 0;
    int n = 0, in_word = 0, quoted = 0;

    snprintf(line, sizeof line, "%.*s%s%s", (int)(at ? (size_t)(at - command) : strlen(command)), command,
             at ? link : "", at ? at + strlen(mark) : "");
    for (p = line; *p; p++) {
        if (*p == ' ' && !quoted) {
            in_word = 0;
            continue;
        }
        if (!in_word) {
            in_word = 1;
            n++;
            k = 0;
            out = n == 1 ? prog : n == 2 ? arg : NULL;
        }
        if (*p == '"')
            quoted = !quoted;
        else if (out && k + 1 < LT_PATH)
            out[k++] = *p;
        if (out)
            out[k] = 0;
    }
    return n;
}

#endif

#ifdef _WIN32

/* The registry: every value in it, by its key and name. */
#define REG_VALUES 12
typedef struct RegValue {
    char key[128], name[32], text[1300];
} RegValue;
typedef struct RegKey {
    char path[128];
    REGSAM sam;
} RegKey;
static RegValue reg[REG_VALUES];
static int reg_count;
static long reg_changes; /* values written, and trees removed */
static int reg_refuse;   /* Windows refuses the write this many from now; 0 none */
/* The keys open now. The launcher needs one at a time: keys it forgets to
 * close use these up, and then nothing opens. */
#define REG_KEYS 2
static RegKey reg_keys[REG_KEYS];

/* The roots are none of Windows' own, so a call with no stand-in here fails
 * instead of reaching the real registry. */
#undef HKEY_CURRENT_USER
#undef HKEY_LOCAL_MACHINE
#undef HKEY_CLASSES_ROOT
#define HKEY_CURRENT_USER ((HKEY)(ULONG_PTR)0x7ffffff0)
#define HKEY_LOCAL_MACHINE ((HKEY)(ULONG_PTR)0x7fffffe0)
#define HKEY_CLASSES_ROOT ((HKEY)(ULONG_PTR)0x7fffffd0)

static RegValue *reg_find(const char *key, const char *name)
{
    int i;

    for (i = 0; i < reg_count; i++)
        if (!_stricmp(reg[i].key, key) && !_stricmp(reg[i].name, name))
            return &reg[i];
    return NULL;
}

static int reg_under(const char *key, const char *top)
{
    size_t n = strlen(top);
    return !_strnicmp(key, top, n) && (key[n] == 0 || key[n] == '\\');
}

static LONG reg_take(const char *path, REGSAM sam, HKEY *out)
{
    int i;

    for (i = 0; i < REG_KEYS; i++)
        if (!reg_keys[i].path[0]) {
            snprintf(reg_keys[i].path, sizeof reg_keys[i].path, "%s", path);
            reg_keys[i].sam = sam;
            *out = (HKEY)&reg_keys[i];
            return ERROR_SUCCESS;
        }
    return ERROR_NO_SYSTEM_RESOURCES;
}

/* A player who isn't an administrator may write under their own root only. */
static LONG reg_create(HKEY root, const char *path, REGSAM sam, HKEY *out)
{
    return root == HKEY_CURRENT_USER ? reg_take(path, sam, out) : ERROR_ACCESS_DENIED;
}

static LONG reg_open(HKEY root, const char *path, REGSAM sam, HKEY *out)
{
    int i;

    for (i = 0; root == HKEY_CURRENT_USER && i < reg_count; i++)
        if (reg_under(reg[i].key, path))
            return reg_take(path, sam, out);
    return ERROR_FILE_NOT_FOUND;
}

static LONG reg_set(HKEY key, const char *name, DWORD type, const char *text, DWORD n)
{
    const RegKey *k = (const RegKey *)key;
    RegValue *v = reg_find(k->path, name ? name : "");

    if (!(k->sam & KEY_SET_VALUE) || (reg_refuse && --reg_refuse == 0))
        return ERROR_ACCESS_DENIED;
    CHECK(type == REG_SZ && n == strlen(text) + 1); /* a text, whole, with its end */
    if (!v && reg_count < REG_VALUES) {
        v = &reg[reg_count++];
        snprintf(v->key, sizeof v->key, "%s", k->path);
        snprintf(v->name, sizeof v->name, "%s", name ? name : "");
    }
    if (!v)
        return ERROR_NO_SYSTEM_RESOURCES;
    snprintf(v->text, sizeof v->text, "%s", text);
    reg_changes++;
    return ERROR_SUCCESS;
}

static LONG reg_query(HKEY key, const char *name, DWORD *type, char *out, DWORD *n)
{
    const RegKey *k = (const RegKey *)key;
    const RegValue *v = reg_find(k->path, name ? name : "");
    DWORD room = *n;

    if (!(k->sam & KEY_QUERY_VALUE))
        return ERROR_ACCESS_DENIED;
    if (!v)
        return ERROR_FILE_NOT_FOUND;
    *type = REG_SZ;
    *n = (DWORD)strlen(v->text) + 1;
    if (*n > room)
        return ERROR_MORE_DATA;
    memcpy(out, v->text, *n);
    return ERROR_SUCCESS;
}

static LONG reg_close(HKEY key)
{
    ((RegKey *)key)->path[0] = 0;
    return ERROR_SUCCESS;
}

static LONG reg_delete_tree(HKEY root, const char *path)
{
    int i, kept = 0, was = reg_count;

    if (root != HKEY_CURRENT_USER || (reg_refuse && --reg_refuse == 0))
        return ERROR_ACCESS_DENIED;
    for (i = 0; i < reg_count; i++)
        if (!reg_under(reg[i].key, path))
            reg[kept++] = reg[i];
    reg_count = kept;
    if (kept == was)
        return ERROR_FILE_NOT_FOUND;
    reg_changes++;
    return ERROR_SUCCESS;
}

/* As Windows does it: a path that doesn't fit is cut, and the answer is the
 * buffer's whole size. */
static DWORD module_path(char *out, DWORD n)
{
    size_t len = strlen(own_path);

    snprintf(out, n, "%s", own_path);
    return len < n ? (DWORD)len : n;
}

#define RegCreateKeyExA(root, path, zero, cls, opts, sam, sec, out, what) reg_create(root, path, sam, out)
#define RegOpenKeyExA(root, path, opts, sam, out) reg_open(root, path, sam, out)
#define RegSetValueExA(key, name, zero, type, data, n) reg_set(key, name, type, (const char *)(data), n)
#define RegQueryValueExA(key, name, zero, type, data, n) reg_query(key, name, type, (char *)(data), n)
#define RegCloseKey(key) reg_close(key)
#define RegDeleteTreeA(root, path) reg_delete_tree(root, path)
#define GetModuleFileNameA(module, out, n) module_path(out, n)

/* A PC where nothing opens invite links. */
static void no_handler(void)
{
    reg_count = 0;
    reg_refuse = 0;
}

/* A click on link: Windows takes the scheme's key only when it is marked as
 * one for links ("URL Protocol"), and runs its open command. How many words
 * that command line has, 0 when nothing opens. */
static int click(const char *link, char *prog, char *arg)
{
    const RegValue *mark = reg_find("Software\\Classes\\legacy-unbound", "URL Protocol");
    const RegValue *command = reg_find("Software\\Classes\\legacy-unbound\\shell\\open\\command", "");

    prog[0] = arg[0] = 0;
    return mark && command ? start_with(command->text, "%1", link, prog, arg) : 0;
}

/* Another number after each change to what opens the links. */
static long changes(void)
{
    return reg_changes;
}

/* What opens the links has text in it somewhere (an icon counts). */
static int handler_has(const char *text)
{
    int i;

    for (i = 0; i < reg_count; i++)
        if (strstr(reg[i].text, text))
            return 1;
    return 0;
}

#elif defined(__linux__)

static ssize_t own_link(char *out, size_t n)
{
    size_t len = strlen(own_path);

    len = len < n ? len : n;
    memcpy(out, own_path, len);
    return (ssize_t)len;
}

#define readlink(path, out, n) own_link(out, n)

static const char *desktop_file(void)
{
    return lt_path("data/applications/legacy-unbound-invite.desktop");
}

/* A system where nothing opens invite links. HOME too, so nothing can reach
 * the player's own ~/.local; PATH has no xdg-mime in it. */
static void no_handler(void)
{
    lt_remove(lt_path("data"));
    lt_setenv("XDG_DATA_HOME", lt_path("data"));
    lt_setenv("HOME", lt_path("home"));
    lt_setenv("PATH", lt_path("no-programs"));
}

/* A click on link, as a desktop that reads MimeType= does it. */
static int click(const char *link, char *prog, char *arg)
{
    const char *text = lt_read(desktop_file()), *exec = strstr(text, "\nExec=");
    char command[3000];

    prog[0] = arg[0] = 0;
    if (!exec || !strstr(text, "\nMimeType=x-scheme-handler/legacy-unbound;\n"))
        return 0;
    snprintf(command, sizeof command, "%.*s", (int)strcspn(exec + 6, "\n"), exec + 6);
    return start_with(command, "%u", link, prog, arg);
}

/* The launcher writes a new file and moves it into place. */
static long changes(void)
{
    struct stat st;
    return stat(desktop_file(), &st) == 0 ? (long)st.st_ino : 0;
}

static int handler_has(const char *text)
{
    return strstr(lt_read(desktop_file()), text) != NULL;
}

#endif

#include "../lc_links.c"

/* ---- a room code opens its room ---- */

static void right_code(const char *code, const char *room)
{
    char err[600] = "";

    /* What an earlier game left doesn't win over the invite. */
    lt_setenv("GDL_NET", "host-online");
    lt_setenv("GDL_NET_ROOM", "ZZZZZZ");
    plays = 0;
    play_fails = NULL;
    CHECK_INT(lc_invite_play(code, err, (int)sizeof err), 0);
    CHECK_INT(plays, 1);
    CHECK_STR(play_net, "join-online");
    CHECK_STR(play_room, room);
    CHECK_INT(play_wait, 0); /* the launcher is done, the game goes on */
}

static void wrong_code(const char *code)
{
    int before = lt_failures;
    char err[600] = "", net[64], room[64];

    lt_setenv("GDL_NET", NULL);
    lt_setenv("GDL_NET_ROOM", NULL);
    plays = 0;
    play_fails = NULL;
    CHECK(lc_invite_play(code, err, (int)sizeof err) != 0);
    CHECK_INT(plays, 0);
    game_env("GDL_NET", net, sizeof net);
    game_env("GDL_NET_ROOM", room, sizeof room);
    CHECK_STR(net, "(not set)");
    CHECK_STR(room, "(not set)");
    CHECK_HAS(err, "room code");
    if (lt_failures != before)
        fprintf(stderr, "  with the code \"%s\"\n", code ? code : "(null)");
}

static void codes(void)
{
    right_code("K7QX2M", "K7QX2M");
    right_code("k7qx2m", "K7QX2M");
    right_code("k7Qx2M", "K7QX2M");
    right_code("zyw983", "ZYW983");

    wrong_code(NULL);
    wrong_code("");
    wrong_code("K7QX2");
    wrong_code("K7QX2MM");
    wrong_code("K7QX2O"); /* no O, 0, I, 1 or L in a code */
    wrong_code("K7QX21");
    wrong_code("K7-X2M");
    wrong_code("K7QX2 ");
    wrong_code("K7QX2\xc9");
    wrong_code("any"); /* quick join's word in GDL_NET_ROOM: a stranger's room */
    wrong_code("K7QX2M/");
    wrong_code("K7QX2M\n");
    wrong_code("K7QX2M&GDL_NET=off");
}

static void game_wont_start(void)
{
    char err[600] = "";

    play_fails = "The game files weren't found. Click Game files and choose your own disc image (.iso).";
    CHECK(lc_invite_play("K7QX2M", err, (int)sizeof err) != 0);
    CHECK_STR(err, play_fails);
}

/* ---- which launcher opens the links ---- */

#if defined(_WIN32) || defined(__linux__)

/* Nothing opens the links yet; a release is installed in FIRST_DIR. */
static void new_pc(void)
{
    no_handler();
    version = RELEASE;
    install_at(FIRST_DIR);
    lt_setenv("GDL_NO_LINKS", NULL);
}

/* A click on an invite link starts this launcher, with the link whole. */
static int opens_here(void)
{
    char prog[LT_PATH], arg[LT_PATH];
    return click(LINK, prog, arg) == 2 && !strcmp(prog, own_path) && !strcmp(arg, LINK);
}

static int opens_nothing(void)
{
    char prog[LT_PATH], arg[LT_PATH];
    return click(LINK, prog, arg) == 0;
}

static void first_start(void)
{
    char msg[1300], prog[LT_PATH], arg[LT_PATH];

    new_pc();
    CHECK(opens_nothing());
    CHECK_INT(lc_links_status(msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, " off (");

    lc_links_auto();
    CHECK_INT(click(LINK, prog, arg), 2);
    CHECK_STR(prog, own_path);
    CHECK_STR(arg, LINK);
    CHECK_INT(lc_links_status(msg, (int)sizeof msg), 1);
    CHECK_HAS(msg, " on (");
#ifdef _WIN32
    /* Windows puts the link into the command as it is: whatever is in one
     * has to stay in that argument, which the launcher checks as a whole. */
    CHECK_INT(click(LINK " --cli links off", prog, arg), 2);
    CHECK_STR(arg, LINK " --cli links off");
#endif
}

static void second_start(void)
{
    long before;

    new_pc();
    lc_links_auto();
    before = changes();
    lc_links_auto();
    CHECK_INT(changes(), before);
#ifdef _WIN32
    /* The same program to Windows, as a shortcut may spell it. */
    install_at("c:\\PROGRAM FILES\\legacy unbound");
    lc_links_auto();
    CHECK_INT(changes(), before);
#endif
}

static void moved_install(void)
{
    char msg[1300];

    new_pc();
    lc_links_auto();
    install_at(MOVED_DIR);
    CHECK_INT(lc_links_status(msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, " another launcher (");
#ifdef _WIN32
    CHECK_HAS(msg, FIRST_DIR); /* which one */
#endif
    CHECK(!opens_here());

    lc_links_auto();
    CHECK(opens_here());
    CHECK(!handler_has(FIRST_DIR));
    CHECK_INT(lc_links_status(msg, (int)sizeof msg), 1);
}

/* Another launcher opens its window, from MOVED_DIR: this build, with this
 * game ("" none, NULL the one beside it) and GDL_NO_LINKS. It leaves the
 * links alone, whether nothing opens them or the player's own release does. */
static void left_alone(const char *build, const char *game, const char *no_links)
{
    int fails = lt_failures, had;
    long before;

    for (had = 0; had < 2; had++) {
        new_pc();
        if (had)
            lc_links_auto();
        before = changes();
        version = build;
        install_at(MOVED_DIR);
        if (game)
            snprintf(game_exe, sizeof game_exe, "%s", game);
        lt_setenv("GDL_NO_LINKS", no_links);
        lc_links_auto();
        CHECK_INT(changes(), before);
        install_at(FIRST_DIR);
        CHECK(had ? opens_here() : opens_nothing());
    }
    if (lt_failures != fails)
        fprintf(stderr, "  with build %s, game %s, GDL_NO_LINKS %s\n", build, game ? game : "beside it",
                no_links ? no_links : "not set");
}

static void not_its_job(void)
{
    left_alone(RELEASE, "", NULL);                        /* it has no game to start */
    left_alone(RELEASE, FIRST_DIR SLASH "gdl" EXE, NULL); /* its game is another install's (GDL_EXE) */
    left_alone(RELEASE, NULL, "1");                       /* it was told not to */

    new_pc();
    lt_setenv("GDL_NO_LINKS", "0");
    lc_links_auto();
    CHECK(opens_here());
}

/* --cli links on and off, in any build. */
static void on_and_off(const char *build)
{
    char msg[1300];

    new_pc();
    version = build;
    CHECK_INT(lc_links_register(msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, " on (");
    CHECK(opens_here());
    CHECK_INT(lc_links_unregister(msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, " off");
    CHECK(opens_nothing());
    CHECK(!handler_has(FIRST_DIR));
    CHECK_INT(lc_links_status(msg, (int)sizeof msg), 0);
    /* Off already is off. */
    CHECK_INT(lc_links_unregister(msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, " off");
}

#endif

#ifdef _WIN32

/* Windows refuses one of the writes: the launcher says so and doesn't take
 * the links for its own, so the next start sets right what is missing. */
static void refused(void)
{
    char msg[1300];
    int at;

    for (at = 1; at < 20; at++) {
        new_pc();
        reg_refuse = at;
        if (lc_links_register(msg, (int)sizeof msg) == 0)
            break;
        CHECK_HAS(msg, "didn't let");
        CHECK_INT(lc_links_status(msg, (int)sizeof msg), 0);
        reg_refuse = 0;
        lc_links_auto();
        CHECK(opens_here());
    }
    CHECK(at > 1 && at < 20);

    new_pc();
    lc_links_auto();
    reg_refuse = 1;
    CHECK(lc_links_unregister(msg, (int)sizeof msg) != 0);
    CHECK_HAS(msg, "didn't let");
    CHECK(opens_here());
}

/* A folder too deep for the launcher to know its own path: better no
 * handler than one that starts half a path. */
static void path_too_long(void)
{
    char dir[1300], msg[1300];

    memset(dir, 'x', sizeof dir);
    memcpy(dir, "C:\\", 3);
    dir[sizeof dir - 1] = 0;
    new_pc();
    install_at(dir);
    lc_links_auto();
    CHECK(opens_nothing());
    CHECK(lc_links_register(msg, (int)sizeof msg) != 0);
    CHECK_HAS(msg, "path isn't known");
}

#elif !defined(__linux__)

/* A Mac: the app has the links, a launcher outside one hasn't. */
static void mac_app(void)
{
    char msg[1300];

    app_bundle = "/Applications/Legacy Unbound.app";
    CHECK_INT(lc_links_status(msg, (int)sizeof msg), 1);
    CHECK_HAS(msg, " on (");
    CHECK_INT(lc_links_register(msg, (int)sizeof msg), 0);
    app_bundle = "";
    CHECK_INT(lc_links_status(msg, (int)sizeof msg), 0);
    CHECK_HAS(msg, " off (");
    CHECK(lc_links_register(msg, (int)sizeof msg) != 0);
}

#endif

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "lc_links");
    install_at(FIRST_DIR);
    codes();
    game_wont_start();
#if defined(_WIN32) || defined(__linux__)
    first_start();
    second_start();
    moved_install();
    not_its_job();
    on_and_off(RELEASE);
    on_and_off("dev");
#endif
#ifdef _WIN32
    refused();
    path_too_long();
#elif !defined(__linux__)
    mac_app();
#endif
    return lt_end("lc_links");
}
