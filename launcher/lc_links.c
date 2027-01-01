/* Invite links (include/gdl_invite.h, docs/online.md "Invite links"): the
 * launcher is the system's handler for legacy-unbound:// links, and starts
 * the game straight into the link's room.
 *
 * - Windows: HKEY_CURRENT_USER\Software\Classes\legacy-unbound, whose open
 *   command is this launcher with the link ("%1"). Per user, no admin.
 * - Linux (the Steam Deck's Desktop Mode too): a hidden .desktop file in
 *   ~/.local/share/applications naming this launcher, made the handler of
 *   x-scheme-handler/legacy-unbound with xdg-mime.
 * - macOS: the app's Info.plist claims the scheme (tools/scripts/
 *   package_macos.py) and macOS registers it when the app is first opened;
 *   the link reaches the launcher as an SDL_DROPFILE (SDL's Cocoa
 *   GetURL handler), launcher_gui.c.
 *
 * A release launcher registers itself each time its window opens, when the
 * registration names another launcher or none (a moved install); a dev
 * build only with `--cli links on`. */
#include "lc_links.h"

#include "gdl_invite.h"
#include "gdl_update.h"
#include "launcher_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <limits.h>
#include <mach-o/dyld.h>
#endif

/* This launcher's own path. */
static const char *self_path(void)
{
    static char path[1100];
#ifdef _WIN32
    /* Only the file's name from here: a letter the code page lacks is a '?'
     * in this call's folder, and the links would open nothing. lc_exe_dir
     * has the folder by its short name then (gdl_own_path.h). */
    char name[MAX_PATH] = "";
    DWORD n = GetModuleFileNameA(NULL, path, (DWORD)sizeof path);
    if (n > 0 && n < sizeof path && strrchr(path, '\\'))
        snprintf(name, sizeof name, "%s", strrchr(path, '\\'));
    path[0] = 0;
    if (name[0] && !strchr(name, '?'))
        snprintf(path, sizeof path, "%s%s", lc_exe_dir(), name);
#elif defined(__APPLE__)
    uint32_t n = sizeof path;
    if (_NSGetExecutablePath(path, &n) != 0)
        path[0] = 0;
#else
    ssize_t n = readlink("/proc/self/exe", path, sizeof path - 1);
    path[n > 0 ? n : 0] = 0;
#endif
    return path;
}

#ifdef _WIN32
#define KEY "Software\\Classes\\" GDL_INVITE_SCHEME

static void command_for(char *out, size_t n)
{
    snprintf(out, n, "\"%s\" \"%%1\"", self_path());
}

static int set_value(HKEY root, const char *sub, const char *name, const char *value)
{
    HKEY k;
    LONG r = RegCreateKeyExA(root, sub, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL);
    if (r != ERROR_SUCCESS)
        return -1;
    r = RegSetValueExA(k, name, 0, REG_SZ, (const BYTE *)value, (DWORD)strlen(value) + 1);
    RegCloseKey(k);
    return r == ERROR_SUCCESS ? 0 : -1;
}

static int registered_command(char *out, DWORD n)
{
    HKEY k;
    DWORD type = 0, len = n;
    out[0] = 0;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, KEY "\\shell\\open\\command", 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS)
        return 0;
    if (RegQueryValueExA(k, NULL, NULL, &type, (BYTE *)out, &len) != ERROR_SUCCESS || type != REG_SZ)
        out[0] = 0;
    else
        out[n - 1] = 0;
    RegCloseKey(k);
    return out[0] != 0;
}

int lc_links_status(char *msg, int msgsz)
{
    char want[1200], have[1200];
    command_for(want, sizeof want);
    if (!registered_command(have, sizeof have)) {
        snprintf(msg, (size_t)msgsz, "links     off (no handler for %s://)", GDL_INVITE_SCHEME);
        return 0;
    }
    snprintf(msg, (size_t)msgsz, "links     %s (%s)", _stricmp(have, want) == 0 ? "on" : "another launcher", have);
    return _stricmp(have, want) == 0;
}

int lc_links_register(char *msg, int msgsz)
{
    char cmd[1200], icon[1200];
    if (!self_path()[0]) {
        snprintf(msg, (size_t)msgsz, "This launcher's path isn't known.");
        return -1;
    }
    command_for(cmd, sizeof cmd);
    snprintf(icon, sizeof icon, "\"%s\",0", self_path());
    if (set_value(HKEY_CURRENT_USER, KEY, NULL, "URL:Legacy Unbound invite") != 0 ||
        set_value(HKEY_CURRENT_USER, KEY, "URL Protocol", "") != 0 ||
        set_value(HKEY_CURRENT_USER, KEY "\\DefaultIcon", NULL, icon) != 0 ||
        set_value(HKEY_CURRENT_USER, KEY "\\shell\\open\\command", NULL, cmd) != 0) {
        snprintf(msg, (size_t)msgsz, "Windows didn't let the launcher register %s:// links.", GDL_INVITE_SCHEME);
        return -1;
    }
    snprintf(msg, (size_t)msgsz, "links     on (%s)", cmd);
    return 0;
}

int lc_links_unregister(char *msg, int msgsz)
{
    LONG r = RegDeleteTreeA(HKEY_CURRENT_USER, KEY);
    if (r != ERROR_SUCCESS && r != ERROR_FILE_NOT_FOUND) {
        snprintf(msg, (size_t)msgsz, "Windows didn't let the launcher remove its links (error %ld).", r);
        return -1;
    }
    snprintf(msg, (size_t)msgsz, "links     off");
    return 0;
}

#elif defined(__linux__)

#define DESKTOP_NAME "legacy-unbound-invite.desktop"

static int desktop_path(char *out, size_t n)
{
    const char *data = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (data && data[0] == '/')
        snprintf(out, n, "%s/applications/" DESKTOP_NAME, data);
    else if (home && home[0] == '/')
        snprintf(out, n, "%s/.local/share/applications/" DESKTOP_NAME, home);
    else
        return -1;
    return 0;
}

/* The file's text for this launcher. The Exec path is quoted, its
 * backslashes, quotes, backticks and dollars escaped (the Desktop Entry
 * spec's quoting rules), and % doubled. */
static void desktop_text(char *out, size_t n)
{
    char exec[2400];
    size_t k = 0;
    const char *p = self_path();
    exec[k++] = '"';
    for (; *p && k + 4 < sizeof exec; p++) {
        if (*p == '"' || *p == '`' || *p == '$' || *p == '\\') {
            exec[k++] = '\\';
            exec[k++] = '\\';
        }
        if (*p == '%')
            exec[k++] = '%';
        exec[k++] = *p;
    }
    exec[k++] = '"';
    exec[k] = 0;
    snprintf(out, n,
             "[Desktop Entry]\n"
             "Type=Application\n"
             "Name=Legacy Unbound invite\n"
             "Comment=Opens Legacy Unbound invite links\n"
             "Exec=%s %%u\n"
             "NoDisplay=true\n"
             "Terminal=false\n"
             "MimeType=x-scheme-handler/" GDL_INVITE_SCHEME ";\n",
             exec);
}

static int read_file(const char *path, char *out, size_t n)
{
    FILE *f = fopen(path, "rb");
    size_t got;
    if (!f)
        return -1;
    got = fread(out, 1, n - 1, f);
    out[got] = 0;
    fclose(f);
    return 0;
}

static int run(const char *const *argv)
{
    int status = 0;
    pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : -1;
}

static void mkdirs(char *path)
{
    for (char *p = path + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(path, 0755);
            *p = '/';
        }
    }
}

int lc_links_status(char *msg, int msgsz)
{
    char path[1100], want[4096], have[4096];
    if (desktop_path(path, sizeof path) != 0 || read_file(path, have, sizeof have) != 0) {
        snprintf(msg, (size_t)msgsz, "links     off (no %s)", DESKTOP_NAME);
        return 0;
    }
    desktop_text(want, sizeof want);
    snprintf(msg, (size_t)msgsz, "links     %s (%s)", strcmp(want, have) == 0 ? "on" : "another launcher", path);
    return strcmp(want, have) == 0;
}

int lc_links_register(char *msg, int msgsz)
{
    char path[1100], text[4096], tmp[1110];
    static const char *const mime[] = {"xdg-mime", "default", DESKTOP_NAME, "x-scheme-handler/" GDL_INVITE_SCHEME,
                                       NULL};
    FILE *f;
    if (!self_path()[0] || desktop_path(path, sizeof path) != 0) {
        snprintf(msg, (size_t)msgsz, "The launcher's path or the home folder isn't known.");
        return -1;
    }
    desktop_text(text, sizeof text);
    mkdirs(path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "wb")) || fputs(text, f) < 0 || fclose(f) != 0 || rename(tmp, path) != 0) {
        snprintf(msg, (size_t)msgsz, "Couldn't write %s.", path);
        return -1;
    }
    /* No xdg-mime (a bare system): the file alone still lets desktops that
     * read MimeType= offer it. */
    if (run(mime) != 0) {
        snprintf(msg, (size_t)msgsz, "links     on (%s; xdg-mime didn't run)", path);
        return 0;
    }
    snprintf(msg, (size_t)msgsz, "links     on (%s)", path);
    return 0;
}

int lc_links_unregister(char *msg, int msgsz)
{
    char path[1100];
    if (desktop_path(path, sizeof path) == 0 && remove(path) != 0 && errno != ENOENT) {
        snprintf(msg, (size_t)msgsz, "Couldn't remove %s.", path);
        return -1;
    }
    snprintf(msg, (size_t)msgsz, "links     off");
    return 0;
}

#else /* macOS: the Info.plist's CFBundleURLTypes */

int lc_links_status(char *msg, int msgsz)
{
    snprintf(msg, (size_t)msgsz, "links     %s", lc_app_bundle()[0] ? "on (the app's Info.plist)" : "off (not in the app)");
    return lc_app_bundle()[0] != 0;
}

int lc_links_register(char *msg, int msgsz)
{
    snprintf(msg, (size_t)msgsz, "On a Mac the app claims %s:// links itself (its Info.plist).", GDL_INVITE_SCHEME);
    return lc_app_bundle()[0] ? 0 : -1;
}

int lc_links_unregister(char *msg, int msgsz)
{
    return lc_links_register(msg, msgsz);
}

#endif

void lc_links_auto(void)
{
    char msg[1300];
    const char *v = getenv("GDL_NO_LINKS");
    if (v && *v && strcmp(v, "0") != 0)
        return;
    /* A release with the game next to it. A dev build would take the links
     * from the player's installed one. */
    if (!gdl_version_is_release(gdl_version()) || !lc_game_exe()[0] ||
        strncmp(lc_game_exe(), lc_exe_dir(), strlen(lc_exe_dir())) != 0)
        return;
    if (lc_links_status(msg, (int)sizeof msg) == 1)
        return;
    lc_links_register(msg, (int)sizeof msg);
}

static void put(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
    SetEnvironmentVariableA(name, value);
#else
    setenv(name, value, 1);
#endif
}

int lc_invite_play(const char *code, char *err, int errsz)
{
    char c[7];
    if (!code || !gdl_invite_code6(code, c) || code[6]) {
        snprintf(err, (size_t)errsz, "That isn't a room code.");
        return -1;
    }
    /* As a joiner from the start screen would: the game goes straight into
     * the room (GDL_NET and GDL_NET_ROOM last one session, net_title.c). */
    put("GDL_NET", "join-online");
    put("GDL_NET_ROOM", c);
    return lc_play(err, errsz, 0, NULL);
}
