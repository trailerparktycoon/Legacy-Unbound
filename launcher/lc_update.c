/* The launcher's updates (lc_update.h, docs/updater.md). */
#include "lc_update.h"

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

/* tools/release.py's PC files; the release's gdl.nro and SHA256SUMS are
 * not installed. */
const char *const lc_update_files[] = {"gdl-launcher.exe", "gdl.exe", "SDL2.dll", "avformat-61.dll", "avcodec-61.dll",
                                       "avutil-59.dll", "swresample-5.dll", "LICENSE.txt", "NOTICE.md", "Lato-OFL.txt",
                                       "NewRocker-OFL.txt", "LICENSE-bc7enc.txt", "SDL2-LICENSE.txt", "THIRD_PARTY.md",
                                       "FFmpeg-LGPL-2.1.txt", NULL};

const char *lc_update_off(void)
{
    const char *on = gdl_setting("GDL_UPDATE_CHECK");

#ifndef _WIN32
    return "updates are for the Windows build";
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

/* update\ and everything an update puts there. */
static void clear_update_dir(void)
{
    char p[1200];
    int i;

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

void lc_update_cleanup(void)
{
    char p[1200];
    int i, tries;

    for (i = 0; lc_update_files[i]; i++) {
        path_in(p, sizeof p, lc_exe_dir(), lc_update_files[i]);
        snprintf(p + strlen(p), sizeof p - strlen(p), ".old");
        /* The launcher that ran the update may take a moment to exit. */
        for (tries = 0; exists(p) && remove(p) != 0 && tries < 30; tries++)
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

int lc_update_apply(LcUpdate *u)
{
    const char *token = gdl_update_token(user_dir());
    const char *names[16];
    char *sums;
    char src[1200], dst[1200], old[1300], why[512];
    int n = 0, i, moved;

    u->state = LU_APPLYING;
    u->err[0] = u->applied[0] = 0;
    if (lc_update_notify_only())
        return fail(u, "updates are set to notify only ([update] mode); get it from the release page");
    for (i = 0; lc_update_files[i] && n < 16; i++)
        if (gdl_release_asset(&u->rel, lc_update_files[i]))
            names[n++] = lc_update_files[i];
    if (!gdl_release_asset(&u->rel, "gdl-launcher.exe"))
        return fail(u, "the release has no gdl-launcher.exe");
    u->files = n;
    sums = gdl_update_fetch_sums(&u->rel, token, u->err, (int)sizeof u->err);
    if (!sums)
        return fail(u, NULL);

    /* 1. Every file into update\, each checked; one bad file stops it all
     *    before anything in the install changes. */
    clear_update_dir();
#ifdef _WIN32
    CreateDirectoryA(update_dir(), NULL);
#else
    mkdir(update_dir(), 0755);
#endif
    for (i = 0; i < n; i++) {
        u->file = i + 1;
        u->got = 0;
        u->total = -1;
        path_in(src, sizeof src, update_dir(), names[i]);
        if (gdl_update_download(&u->rel, sums, names[i], src, token, progress, u, why, (int)sizeof why) != 0) {
            free(sums);
            snprintf(u->err, sizeof u->err, "%s; nothing was changed", why);
            return fail(u, NULL);
        }
    }
    free(sums);

    /* 2. The old files aside (a running program's file can be renamed,
     *    not removed), then the new ones in; any failure puts it all back. */
    for (moved = 0; moved < n; moved++) {
        path_in(src, sizeof src, update_dir(), names[moved]);
        path_in(dst, sizeof dst, lc_exe_dir(), names[moved]);
        snprintf(old, sizeof old, "%s.old", dst);
        remove(old);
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
        remove(old); /* not the running launcher's: lc_update_cleanup on its next start */
        snprintf(u->applied + strlen(u->applied), sizeof u->applied - strlen(u->applied), "%s%s", i ? " " : "",
                 names[i]);
    }
    clear_update_dir();
    u->state = LU_DONE;
    return 0;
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
#else
    snprintf(err, (size_t)errsz, "Start the launcher again to use the new version.");
    return -1;
#endif
}
