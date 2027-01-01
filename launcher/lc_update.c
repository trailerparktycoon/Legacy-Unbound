/* The launcher's updates (lc_update.h, docs/updater.md). */
#include "lc_update.h"
#include "lc_zip.h"

#include "gdl_platform.h"
#include "launcher_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define SEP "\\"
#else
#include <sys/stat.h>
#include <unistd.h>
#define SEP "/"
#endif
#ifdef __APPLE__
#include <errno.h>
#include <removefile.h>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

/* The files in tools/release.py's Windows zip (LC_WIN_ASSET): the only ones
 * an update unpacks and installs. The launcher and the game come first: no
 * release goes in without them. gdl.canon is built into gdl.exe
 * (tools/scripts/canon_embed.py), not a file of its own. */
const char *const lc_update_files[] = {"gdl-launcher.exe", "gdl.exe", "SDL2.dll", "avformat-61.dll", "avcodec-61.dll",
                                       "avutil-59.dll", "swresample-5.dll", "LICENSE.txt", "NOTICE.md", "Lato-OFL.txt",
                                       "NewRocker-OFL.txt", "LICENSE-bc7enc.txt", "SDL2-LICENSE.txt", "THIRD_PARTY.md",
                                       "FFmpeg-LGPL-2.1.txt", NULL};

const char *lc_update_off(void)
{
    const char *on = gdl_setting("GDL_UPDATE_CHECK");

#if defined(__APPLE__)
    if (!lc_app_bundle()[0])
        return "updates are for the app (" LC_MAC_APP "), not a build folder";
#elif !defined(_WIN32) && !defined(__linux__)
    return "updates are for the Windows and Linux builds";
#endif
    if (!gdl_version_is_release(gdl_update_current()))
        return "this is a dev build (GDL_VERSION=dev), which never updates";
    if (on && !strcmp(on, "0"))
        return "[update] check is 0 in gdl.ini";
    if (!gdl_http_available())
        return "this build has no HTTP";
    return NULL;
}

int lc_update_notify_only(void)
{
    return gdl_update_notify_only(gdl_setting("GDL_UPDATE_MODE"));
}

const char *lc_update_page(const LcUpdate *u)
{
    /* Only a web page: the feed is data, never something to open. */
    return !strncmp(u->rel.page, "https://", 8) || !strncmp(u->rel.page, "http://", 7) ? u->rel.page : "";
}

static void path_in(char *out, size_t n, const char *dir, const char *leaf)
{
    snprintf(out, n, "%s" SEP "%s", dir, leaf);
}

static const char *update_dir(void)
{
    static char d[1100];
    path_in(d, sizeof d, lc_exe_dir(), "update");
    return d;
}

static int exists(const char *p)
{
    FILE *f = fopen(p, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

static int move(const char *from, const char *to)
{
#ifdef _WIN32
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
#else
    return rename(from, to);
#endif
}

/* An .old file, read-only or not. */
static int remove_old(const char *p)
{
#ifdef _WIN32
    SetFileAttributesA(p, FILE_ATTRIBUTE_NORMAL);
#endif
    return remove(p);
}

/* update\ and everything an update puts there. */
static void clear_update_dir(void)
{
    char p[1200];
    int i;

    path_in(p, sizeof p, update_dir(), LC_WIN_ASSET);
    remove(p);
    snprintf(p + strlen(p), sizeof p - strlen(p), ".part");
    remove(p);
    for (i = 0; lc_update_files[i]; i++) {
        path_in(p, sizeof p, update_dir(), lc_update_files[i]);
        remove(p);
        snprintf(p + strlen(p), sizeof p - strlen(p), ".part");
        remove(p);
    }
#ifdef _WIN32
    RemoveDirectoryA(update_dir());
#else
    rmdir(update_dir());
#endif
}

#ifdef __APPLE__
/* macOS (docs/macos.md): a release carries the whole app as one zip
 * (LC_MAC_ASSET, made by package_macos.py with ditto). It is downloaded
 * and checked into a folder beside the app, unpacked there with ditto,
 * and swapped in for the running app, which goes aside as <app>.old until
 * the new launcher's first start removes it. The bundle is renamed, never
 * written into, so its signature stays whole. */
static const char *mac_stage(void)
{
    static char d[1100];
    char parent[1024];
    size_t n;

    snprintf(parent, sizeof parent, "%s", lc_app_bundle());
    n = strlen(parent);
    while (n > 0 && parent[n - 1] != '/')
        n--;
    parent[n > 1 ? n - 1 : n] = 0;
    snprintf(d, sizeof d, "%s/.legacy-unbound-update", parent);
    return d;
}

static void rm_tree(const char *p)
{
    removefile(p, NULL, REMOVEFILE_RECURSIVE);
}

static int run_wait(const char *exe, char *const argv[])
{
    pid_t pid;
    int st = 0;

    if (posix_spawn(&pid, exe, NULL, NULL, argv, environ) != 0)
        return -1;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
        ;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
#endif

void lc_update_cleanup(void)
{
    char p[1300], dst[1200];
    int i, tries;

#ifdef __APPLE__
    if (lc_app_bundle()[0]) {
        snprintf(p, sizeof p, "%s.old", lc_app_bundle());
        rm_tree(p);
        rm_tree(mac_stage());
    }
    (void)i;
    (void)tries;
    return;
#endif
#ifdef __linux__
    /* The Linux build swaps everything in at once and leaves nothing
     * running from the old files (gdl_update_linux_apply). */
    gdl_update_linux_cleanup(lc_exe_dir());
    return;
#endif
    for (i = 0; lc_update_files[i]; i++) {
        path_in(dst, sizeof dst, lc_exe_dir(), lc_update_files[i]);
        snprintf(p, sizeof p, "%s.old", dst);
        /* An update cut off between this file's two moves: the old one
         * back, at a later start if another program has it open now. On
         * Windows rename never replaces a file that is there. */
        if (!exists(dst)) {
            rename(p, dst);
            continue;
        }
        /* The launcher that ran the update may take a moment to exit. */
        for (tries = 0; exists(p) && remove_old(p) != 0 && tries < 30; tries++)
#ifdef _WIN32
            Sleep(100);
#else
            usleep(100000);
#endif
    }
    clear_update_dir();
}

static const char *user_dir(void)
{
    const char *d = lc_user_dir();
    return d && *d ? d : NULL;
}

int lc_update_check(LcUpdate *u)
{
    int newer = 0;
    char setting[1024];
    const char *s = gdl_setting("GDL_UPDATE_URL");

    snprintf(setting, sizeof setting, "%s", s && !getenv("GDL_UPDATE_URL") ? s : "");
    u->state = LU_CHECKING;
    u->err[0] = 0;
    if (gdl_update_fetch(gdl_update_url(setting), gdl_update_token(user_dir()), &u->rel, &newer, u->err,
                         (int)sizeof u->err) != 0) {
        u->state = LU_FAILED;
        return -1;
    }
    snprintf(u->version, sizeof u->version, "%s", u->rel.version);
    u->state = newer ? LU_AVAILABLE : LU_NONE;
    return 0;
}

static int progress(void *user, long long got, long long total)
{
    LcUpdate *u = (LcUpdate *)user;
    u->got = got;
    u->total = total;
    return 0;
}

static int fail(LcUpdate *u, const char *why)
{
    if (why)
        snprintf(u->err, sizeof u->err, "%s", why);
    clear_update_dir();
    u->state = LU_FAILED;
    return -1;
}

#ifdef __APPLE__
static int mac_fail(LcUpdate *u, const char *why)
{
    snprintf(u->err, sizeof u->err, "%s", why);
    rm_tree(mac_stage());
    u->state = LU_FAILED;
    return -1;
}

static int mac_apply(LcUpdate *u)
{
    const char *token = gdl_update_token(user_dir());
    const char *app = lc_app_bundle();
    char zip[1200], out[1200], fresh[1300], old[1100], probe[1400], why[512];
    char *sums;

    if (!app[0])
        return mac_fail(u, "the launcher isn't running from " LC_MAC_APP "; get the release by hand");
    if (lc_update_notify_only())
        return mac_fail(u, "this build only points at the release page; get it there");
    if (!gdl_release_asset(&u->rel, LC_MAC_ASSET))
        return mac_fail(u, "the release has no " LC_MAC_ASSET);
    u->files = 1;
    u->file = 1;
    sums = gdl_update_fetch_sums(&u->rel, token, u->err, (int)sizeof u->err);
    if (!sums) {
        snprintf(why, sizeof why, "%s", u->err);
        return mac_fail(u, why);
    }
    /* 1. The zip, checked against SHA256SUMS, then unpacked beside the
     *    app (the same volume, so the swap is a rename). */
    rm_tree(mac_stage());
    mkdir(mac_stage(), 0755);
    snprintf(zip, sizeof zip, "%s/%s", mac_stage(), LC_MAC_ASSET);
    snprintf(out, sizeof out, "%s/x", mac_stage());
    if (gdl_update_download(&u->rel, sums, LC_MAC_ASSET, zip, token, progress, u, why, (int)sizeof why) != 0) {
        free(sums);
        snprintf(u->err, sizeof u->err, "%s; nothing was changed", why);
        snprintf(why, sizeof why, "%s", u->err);
        return mac_fail(u, why);
    }
    free(sums);
    {
        char *argv[] = {"ditto", "-x", "-k", zip, out, NULL};
        if (run_wait("/usr/bin/ditto", argv) != 0)
            return mac_fail(u, "couldn't unpack " LC_MAC_ASSET "; nothing was changed");
    }
    snprintf(fresh, sizeof fresh, "%s/" LC_MAC_APP, out);
    snprintf(probe, sizeof probe, "%s/Contents/MacOS/gdl-launcher", fresh);
    if (!exists(probe))
        return mac_fail(u, LC_MAC_ASSET " holds no " LC_MAC_APP "; nothing was changed");
    /* 2. The running app aside, the new one in its place; a failure puts
     *    the old one back. */
    snprintf(old, sizeof old, "%s.old", app);
    rm_tree(old);
    if (rename(app, old) != 0)
        return mac_fail(u, "couldn't move the app aside; nothing was changed");
    if (rename(fresh, app) != 0) {
        rename(old, app);
        return mac_fail(u, "couldn't put the new app in place; the old one was put back");
    }
    rm_tree(mac_stage());
    snprintf(u->applied, sizeof u->applied, "%s", LC_MAC_APP);
    u->state = LU_DONE;
    return 0;
}
#endif

int lc_update_apply(LcUpdate *u)
{
#ifdef __APPLE__
    u->state = LU_APPLYING;
    u->err[0] = u->applied[0] = 0;
    return mac_apply(u);
#else
    const char *token = gdl_update_token(user_dir());
    const char *names[16];
    int present[16];
    char *sums;
    char zip[1200], src[1200], dst[1200], old[1300], why[512];
    int n = 0, i, moved;

    u->state = LU_APPLYING;
    u->err[0] = u->applied[0] = 0;
    if (lc_update_notify_only())
        return fail(u, "this build only points at the release page; get it there");
#ifdef __linux__
    /* One tarball, unpacked and swapped in as a whole (src/update/update_linux.c). */
    u->files = 1;
    u->file = 1;
    u->got = 0;
    u->total = -1;
    if (gdl_update_linux_apply(&u->rel, lc_exe_dir(), token, progress, u, u->applied, (int)sizeof u->applied, u->err,
                               (int)sizeof u->err) != 0) {
        u->state = LU_FAILED;
        return -1;
    }
    u->state = LU_DONE;
    return 0;
#endif
    if (!gdl_release_asset(&u->rel, LC_WIN_ASSET))
        return fail(u, "the release has no " LC_WIN_ASSET);
    u->files = 1;
    u->file = 1;
    u->got = 0;
    u->total = -1;
    sums = gdl_update_fetch_sums(&u->rel, token, u->err, (int)sizeof u->err);
    if (!sums)
        return fail(u, NULL);

    /* 1. The zip into update\, checked against SHA256SUMS, and its files
     *    unpacked there (only lc_update_files, lc_zip.c); anything wrong
     *    stops it all before anything in the install changes. */
    clear_update_dir();
#ifdef _WIN32
    CreateDirectoryA(update_dir(), NULL);
#else
    mkdir(update_dir(), 0755);
#endif
    path_in(zip, sizeof zip, update_dir(), LC_WIN_ASSET);
    if (gdl_update_download(&u->rel, sums, LC_WIN_ASSET, zip, token, progress, u, why, (int)sizeof why) != 0) {
        free(sums);
        snprintf(u->err, sizeof u->err, "%s; nothing was changed", why);
        return fail(u, NULL);
    }
    free(sums);
    if (lc_zip_unpack(zip, LC_WIN_TOP, lc_update_files, present, update_dir(), why, (int)sizeof why) != 0) {
        snprintf(u->err, sizeof u->err, "%s; nothing was changed", why);
        return fail(u, NULL);
    }
    remove(zip);
    for (i = 0; i < 2; i++) /* the launcher and the game */
        if (!present[i]) {
            snprintf(u->err, sizeof u->err, LC_WIN_ASSET " has no %s; nothing was changed", lc_update_files[i]);
            return fail(u, NULL);
        }
    /* The launcher last: an update cut off before that leaves the old one,
     * which offers the release again. */
    for (i = 1; lc_update_files[i] && n < 15; i++)
        if (present[i])
            names[n++] = lc_update_files[i];
    names[n++] = lc_update_files[0];

    /* 2. The old files aside (a running program's file can be renamed,
     *    not removed), then the new ones in; any failure puts it all back. */
    for (moved = 0; moved < n; moved++) {
        path_in(src, sizeof src, update_dir(), names[moved]);
        path_in(dst, sizeof dst, lc_exe_dir(), names[moved]);
        snprintf(old, sizeof old, "%s.old", dst);
        if (exists(dst)) /* else the .old is the only copy, to put back if this fails */
            remove_old(old);
        if ((exists(dst) && move(dst, old) != 0) || move(src, dst) != 0) {
            snprintf(why, sizeof why, "couldn't replace %s; the old files were put back", dst);
            if (!exists(dst))
                move(old, dst);
            break;
        }
    }
    if (moved < n) {
        for (i = 0; i < moved; i++) {
            path_in(dst, sizeof dst, lc_exe_dir(), names[i]);
            snprintf(old, sizeof old, "%s.old", dst);
            if (exists(old)) {
                remove(dst);
                move(old, dst);
            } else {
                remove(dst); /* the update added it */
            }
        }
        return fail(u, why);
    }
    for (i = 0; i < n; i++) {
        path_in(dst, sizeof dst, lc_exe_dir(), names[i]);
        snprintf(old, sizeof old, "%s.old", dst);
        remove_old(old); /* not the running launcher's: lc_update_cleanup on its next start */
        snprintf(u->applied + strlen(u->applied), sizeof u->applied - strlen(u->applied), "%s%s", i ? " " : "",
                 names[i]);
    }
    clear_update_dir();
    u->state = LU_DONE;
    return 0;
#endif
}

int lc_update_restart(char *err, int errsz)
{
#ifdef _WIN32
    char exe[1100], cmd[1200];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;

    path_in(exe, sizeof exe, lc_exe_dir(), "gdl-launcher.exe");
    snprintf(cmd, sizeof cmd, "\"%s\"", exe);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, lc_exe_dir(), &si, &pi)) {
        snprintf(err, (size_t)errsz, "Windows couldn't start %s (error %lu). Start it again by hand.", exe,
                 GetLastError());
        return -1;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
#elif defined(__APPLE__)
    /* The new app's launcher, from the same path the swap put it at. */
    char exe[1200];
    char *argv[2];
    pid_t pid;
    int rc;

    snprintf(exe, sizeof exe, "%s/Contents/MacOS/gdl-launcher", lc_app_bundle());
    if (!lc_app_bundle()[0] || !exists(exe)) {
        snprintf(err, (size_t)errsz, "Start the launcher again to use the new version.");
        return -1;
    }
    argv[0] = exe;
    argv[1] = NULL;
    rc = posix_spawn(&pid, exe, NULL, NULL, argv, environ);
    if (rc != 0) {
        snprintf(err, (size_t)errsz, "Couldn't start %s (%s). Start it again by hand.", exe, strerror(rc));
        return -1;
    }
    return 0;
#elif defined(__linux__)
    char exe[1100];
    pid_t pid;

    path_in(exe, sizeof exe, lc_exe_dir(), "gdl-launcher");
    pid = fork();
    if (pid == 0) {
        if (chdir(lc_exe_dir()) == 0)
            execl(exe, exe, (char *)NULL);
        _exit(127);
    }
    if (pid < 0) {
        snprintf(err, (size_t)errsz, "Couldn't start %s. Start it again by hand.", exe);
        return -1;
    }
    return 0;
#else
    snprintf(err, (size_t)errsz, "Start the launcher again to use the new version.");
    return -1;
#endif
}
