/* The Linux folder build's update (gdl_update.h, docs/updater.md): the
 * release's legacy-unbound-linux-x86_64.tar.gz, checked against
 * SHA256SUMS, unpacked into update/ beside the install with the system's
 * tar, every entry checked, then the program's own names swapped in. The
 * player's disc/, gdl.iso, saves, settings and anything else in the folder
 * are never named, so never touched. */
#if defined(__linux__) && !defined(__SWITCH__)
#define _GNU_SOURCE
#include "gdl_update.h"

#include <dirent.h>
#include <errno.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define TOP_DIR "legacy-unbound-linux-x86_64"

/* What an update installs: tools/scripts/package_linux.py's list. lib/ is
 * swapped as a whole. A name the release adds later is left in update/ and
 * never installed by this version; one this list has and the release
 * hasn't stays as it is. */
static const char *const files[] = {"gdl", "gdl-launcher", "README-linux.txt", "LICENSE.txt", "NOTICE.md",
                                    "Lato-OFL.txt", "NewRocker-OFL.txt", "LICENSE-bc7enc.txt", "THIRD_PARTY.md",
                                    "FFmpeg-LGPL-2.1.txt", "SDL2-LICENSE.txt", "ffmpeg-7.1.5.tar.xz", "lib", NULL};

static int set_err(char *err, int errsz, const char *fmt, const char *a)
{
    snprintf(err, (size_t)errsz, fmt, a ? a : "");
    return -1;
}

static int rm_one(const char *p, const struct stat *st, int flag, struct FTW *f)
{
    (void)st;
    (void)f;
    return flag == FTW_DP ? rmdir(p) : unlink(p);
}

/* path and everything under it, symlinks not followed. */
static void rm_tree(const char *path)
{
    struct stat st;

    if (lstat(path, &st) != 0)
        return;
    if (S_ISDIR(st.st_mode))
        nftw(path, rm_one, 16, FTW_DEPTH | FTW_PHYS);
    else
        unlink(path);
}

static void join(char *out, size_t n, const char *a, const char *b)
{
    snprintf(out, n, "%s/%s", a, b);
}

/* lib/'s names: libNAME.so with dotted numbers after it. */
static int lib_name(const char *n)
{
    const char *so = strstr(n, ".so");

    if (strncmp(n, "lib", 3) != 0 || !so || so == n + 3)
        return 0;
    for (const char *p = n + 3; p < so; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_' ||
              *p == '+' || *p == '-'))
            return 0;
    for (const char *p = so + 3; *p; p++) {
        if (*p != '.')
            return 0;
        p++;
        if (*p < '0' || *p > '9')
            return 0;
        while (p[1] >= '0' && p[1] <= '9')
            p++;
    }
    return 1;
}

/* The unpacked folder: every installed name a regular file, lib/ only
 * libraries and links to a library beside them, gdl and gdl-launcher
 * there and executable. */
static int check_stage(const char *top, char *err, int errsz)
{
    char p[1400], lib[1300], target[300], bad[300] = "";
    struct stat st;
    DIR *d;
    struct dirent *e;

    for (int i = 0; files[i]; i++) {
        join(p, sizeof p, top, files[i]);
        if (lstat(p, &st) != 0)
            continue;
        if (!strcmp(files[i], "lib") ? !S_ISDIR(st.st_mode) : !S_ISREG(st.st_mode))
            return set_err(err, errsz, "the update's %s isn't what it should be; nothing was changed", files[i]);
    }
    for (int i = 0; i < 2; i++) {
        join(p, sizeof p, top, files[i]);
        if (stat(p, &st) != 0 || !S_ISREG(st.st_mode) || !(st.st_mode & S_IXUSR))
            return set_err(err, errsz, "the update has no %s; nothing was changed", files[i]);
    }
    join(lib, sizeof lib, top, "lib");
    d = opendir(lib);
    if (!d)
        return 0;
    while ((e = readdir(d)) != NULL) {
        ssize_t n;

        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        join(p, sizeof p, lib, e->d_name);
        snprintf(bad, sizeof bad, "%s", e->d_name);
        if (!lib_name(e->d_name) || lstat(p, &st) != 0)
            break;
        if (S_ISLNK(st.st_mode)) {
            n = readlink(p, target, sizeof target - 1);
            if (n <= 0)
                break;
            target[n] = 0;
            if (strchr(target, '/') || !lib_name(target))
                break;
        } else if (!S_ISREG(st.st_mode)) {
            break;
        }
        bad[0] = 0;
    }
    closedir(d);
    if (bad[0])
        return set_err(err, errsz, "the update's lib/%s isn't a library; nothing was changed", bad);
    return 0;
}

static int untar(const char *tarball, const char *into)
{
    pid_t pid = fork();
    int status = 0;

    if (pid < 0)
        return -1;
    if (pid == 0) {
        /* GNU tar and bsdtar both refuse members with "..", and neither
         * restores an owner when not run as root. */
        execlp("tar", "tar", "-xzf", tarball, "-C", into, "--no-same-owner", (char *)NULL);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR)
            return -1;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : -1;
}

void gdl_update_linux_cleanup(const char *install_dir)
{
    char p[1300];

    join(p, sizeof p, install_dir, "update");
    rm_tree(p);
    for (int i = 0; files[i]; i++) {
        snprintf(p, sizeof p, "%s/%s.old", install_dir, files[i]);
        rm_tree(p);
    }
}

int gdl_update_linux_apply(const GdlRelease *r, const char *install_dir, const char *token,
                           GdlHttpProgress progress, void *user, char *applied, int appliedsz, char *err, int errsz)
{
    char upd[1100], tarball[1200], stage[1200], top[1300], src[1400], dst[1400], old[1400], why[512];
    const char *moved[16];
    struct stat st;
    char *sums;
    int n = 0, i, ok = 1;

    if (applied && appliedsz > 0)
        applied[0] = 0;
    if (!gdl_release_asset(r, GDL_UPDATE_LINUX_ASSET))
        return set_err(err, errsz, "the release has no %s", GDL_UPDATE_LINUX_ASSET);
    sums = gdl_update_fetch_sums(r, token, err, errsz);
    if (!sums)
        return -1;

    /* 1. The tarball into update/, checked; unpacked there; every entry
     *    checked. Nothing in the install changes until all of it passes. */
    gdl_update_linux_cleanup(install_dir);
    join(upd, sizeof upd, install_dir, "update");
    join(tarball, sizeof tarball, upd, GDL_UPDATE_LINUX_ASSET);
    join(stage, sizeof stage, upd, "stage");
    join(top, sizeof top, stage, TOP_DIR);
    if (mkdir(upd, 0755) != 0 || mkdir(stage, 0755) != 0) {
        free(sums);
        gdl_update_linux_cleanup(install_dir);
        return set_err(err, errsz, "couldn't make %s; nothing was changed", upd);
    }
    if (gdl_update_download(r, sums, GDL_UPDATE_LINUX_ASSET, tarball, token, progress, user, why,
                            (int)sizeof why) != 0) {
        free(sums);
        gdl_update_linux_cleanup(install_dir);
        snprintf(err, (size_t)errsz, "%s; nothing was changed", why);
        return -1;
    }
    free(sums);
    if (untar(tarball, stage) != 0 || lstat(top, &st) != 0 || !S_ISDIR(st.st_mode)) {
        gdl_update_linux_cleanup(install_dir);
        return set_err(err, errsz, "couldn't unpack the update (is tar installed?); nothing was changed", NULL);
    }
    if (check_stage(top, err, errsz) != 0) {
        gdl_update_linux_cleanup(install_dir);
        return -1;
    }

    /* 2. Each name the update has: the old one to .old, the new one in.
     *    A running program's file may be renamed on Linux; it keeps its
     *    own copy until it exits. Any failure puts it all back. */
    for (i = 0; files[i]; i++) {
        join(src, sizeof src, top, files[i]);
        if (lstat(src, &st) != 0)
            continue;
        join(dst, sizeof dst, install_dir, files[i]);
        snprintf(old, sizeof old, "%s.old", dst);
        if ((lstat(dst, &st) == 0 && rename(dst, old) != 0) || rename(src, dst) != 0) {
            if (lstat(dst, &st) != 0)
                rename(old, dst);
            snprintf(err, (size_t)errsz, "couldn't replace %s; the old files were put back", dst);
            ok = 0;
            break;
        }
        moved[n++] = files[i];
    }
    if (!ok) {
        while (n-- > 0) {
            join(dst, sizeof dst, install_dir, moved[n]);
            snprintf(old, sizeof old, "%s.old", dst);
            rm_tree(dst);
            rename(old, dst); /* nothing to put back when the update added it */
        }
        gdl_update_linux_cleanup(install_dir);
        return -1;
    }
    for (i = 0; i < n; i++)
        if (applied && appliedsz > 0)
            snprintf(applied + strlen(applied), (size_t)appliedsz - strlen(applied), "%s%s", i ? " " : "",
                     moved[i]);
    gdl_update_linux_cleanup(install_dir);
    return 0;
}
#endif
