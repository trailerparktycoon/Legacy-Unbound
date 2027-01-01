/* The Linux folder build's update (gdl_update.h, docs/updater.md): the
 * release's legacy-unbound-linux-x86_64.tar.gz, checked against
 * SHA256SUMS, unpacked into OWN_DIR in the install with the system's tar,
 * every entry checked, then the program's own names swapped in. The
 * player's disc/, gdl.iso, saves, settings and anything else in the folder
 * are never named, so never touched: the only folder ever deleted with
 * whatever is in it is OWN_DIR. */
#if defined(__linux__) && !defined(__SWITCH__)
#define _GNU_SOURCE
#include "gdl_update.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define TOP_DIR "legacy-unbound-linux-x86_64"
/* The update's own folder, deleted with all that is in it: hidden, and no
 * name a player would pick (the Mac's is the same). In it: the tarball,
 * stage/ (unpacked), old/ (what the swap moved aside; done/ once every new
 * file is in). */
#define OWN_DIR ".legacy-unbound-update"

/* What an update installs: tools/scripts/package_linux.py's list. lib/ is
 * swapped as a whole. A name the release adds later is left in stage/ and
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

/* A real folder, not a link to one. */
static int is_dir(const char *p)
{
    struct stat st;

    return lstat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static int is_there(const char *p)
{
    struct stat st;

    return lstat(p, &st) == 0;
}

/* A swap that didn't finish: every file it moved aside goes back, and the
 * new one in its place back to stage/, as do the names it added (a bit
 * each). Nothing is deleted. 0 when no old file is left without its place. */
static int undo_swap(const char *install_dir, const char *own, unsigned added)
{
    char was[1400], dst[1400], src[1400];
    int left = 0;

    for (int i = 0; files[i]; i++) {
        snprintf(was, sizeof was, "%s/old/%s", own, files[i]);
        snprintf(src, sizeof src, "%s/stage/" TOP_DIR "/%s", own, files[i]);
        join(dst, sizeof dst, install_dir, files[i]);
        if (!is_there(was) && !(added >> i & 1))
            continue;
        if (is_there(dst))
            rename(dst, src);
        if (is_there(was) && rename(was, dst) != 0 && !is_there(dst))
            left = 1;
    }
    return left ? -1 : 0;
}

/* What a player put in lib/ moves on to the new lib/. 0 when nothing of
 * theirs is left in the old one. */
static int keep_theirs(const char *from, const char *to)
{
    char a[1700], b[1700];
    struct dirent *e;
    int left = 0;
    DIR *d;

    if (!is_dir(from))
        return 0;
    if (!(d = opendir(from)))
        return -1;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || lib_name(e->d_name))
            continue;
        join(a, sizeof a, from, e->d_name);
        join(b, sizeof b, to, e->d_name);
        if (is_there(b) || rename(a, b) != 0)
            left = 1;
    }
    closedir(d);
    return left ? -1 : 0;
}

/* The libraries in a lib/ of ours, then the folder when that was all. */
static void rm_libs(const char *lib)
{
    char p[1700];
    struct dirent *e;
    DIR *d;

    if (!is_dir(lib) || !(d = opendir(lib)))
        return;
    while ((e = readdir(d)) != NULL)
        if (lib_name(e->d_name)) {
            join(p, sizeof p, lib, e->d_name);
            unlink(p);
        }
    closedir(d);
    rmdir(lib);
}

/* What a broken-off update of 0.9.8 or older left: update/ and .old names.
 * Those versions deleted any folder called update, a player's own too, so
 * here only the names they made go, and a folder with more in it stays.
 * They made update/stage/ first: without it nothing here is theirs. */
static void clear_older(const char *install_dir)
{
    char upd[1100], stage[1200], p[1400], old[1400];

    join(upd, sizeof upd, install_dir, "update");
    join(stage, sizeof stage, upd, "stage");
    if (!is_dir(upd) || !is_dir(stage))
        return;
    for (int i = 0; files[i]; i++) {
        join(p, sizeof p, install_dir, files[i]);
        snprintf(old, sizeof old, "%s.old", p);
        if (!is_there(p))
            rename(old, p); /* cut off between its two renames */
        else if (strcmp(files[i], "lib") != 0)
            unlink(old);
        else if (keep_theirs(old, p) == 0)
            rm_libs(old);
    }
    join(p, sizeof p, upd, GDL_UPDATE_LINUX_ASSET);
    unlink(p);
    join(p, sizeof p, upd, GDL_UPDATE_LINUX_ASSET ".part");
    unlink(p);
    join(old, sizeof old, stage, TOP_DIR);
    if (is_dir(old)) {
        for (int i = 0; files[i]; i++) {
            join(p, sizeof p, old, files[i]);
            if (strcmp(files[i], "lib") != 0)
                unlink(p);
            else
                rm_libs(p);
        }
        rmdir(old);
    }
    rmdir(stage);
    rmdir(upd);
}

/* OWN_DIR locked for this process: its descriptor, -1 when there is no
 * such folder, -2 when another process is updating right now. */
static int lock_own(const char *own)
{
    int fd = open(own, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);

    if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK) {
        close(fd);
        return -2;
    }
    return fd;
}

/* Ends an update, finished or not, and deletes its folder, unless a file
 * in it is the only one there is. */
static void end_update(const char *install_dir, const char *own, unsigned added)
{
    char done[1200], lib[1200];

    join(done, sizeof done, own, "done/lib");
    join(lib, sizeof lib, install_dir, "lib");
    if (is_dir(own) && (undo_swap(install_dir, own, added) != 0 || keep_theirs(done, lib) != 0))
        return;
    rm_tree(own);
}

void gdl_update_linux_cleanup(const char *install_dir)
{
    char own[1100];
    int fd;

    join(own, sizeof own, install_dir, OWN_DIR);
    fd = lock_own(own);
    if (fd == -2)
        return; /* the launcher or the game is updating: its folder stays */
    end_update(install_dir, own, 0);
    if (fd >= 0)
        close(fd);
    clear_older(install_dir);
}

int gdl_update_linux_apply(const GdlRelease *r, const char *install_dir, const char *token,
                           GdlHttpProgress progress, void *user, char *applied, int appliedsz, char *err, int errsz)
{
    char own[1100], tarball[1200], stage[1200], top[1300], old[1200], done[1200], src[1400], dst[1400], was[1400],
        why[512];
    unsigned added = 0;
    char *sums;
    int fd, i, ok = 0;

    if (applied && appliedsz > 0)
        applied[0] = 0;
    if (!gdl_release_asset(r, GDL_UPDATE_LINUX_ASSET))
        return set_err(err, errsz, "the release has no %s", GDL_UPDATE_LINUX_ASSET);
    sums = gdl_update_fetch_sums(r, token, err, errsz);
    if (!sums)
        return -1;

    /* 1. The tarball into OWN_DIR, checked; unpacked there; every entry
     *    checked. Nothing in the install changes until all of it passes.
     *    The lock keeps a game or launcher started meanwhile from clearing
     *    the folder. */
    gdl_update_linux_cleanup(install_dir);
    join(own, sizeof own, install_dir, OWN_DIR);
    join(tarball, sizeof tarball, own, GDL_UPDATE_LINUX_ASSET);
    join(stage, sizeof stage, own, "stage");
    join(top, sizeof top, stage, TOP_DIR);
    join(old, sizeof old, own, "old");
    join(done, sizeof done, own, "done");
    if (mkdir(own, 0755) != 0 || (fd = lock_own(own)) == -2) {
        free(sums);
        return set_err(err, errsz, "couldn't make %s; nothing was changed", own);
    }
    if (mkdir(stage, 0755) != 0 || mkdir(old, 0755) != 0) {
        free(sums);
        set_err(err, errsz, "couldn't make %s; nothing was changed", own);
        goto end;
    }
    i = gdl_update_download(r, sums, GDL_UPDATE_LINUX_ASSET, tarball, token, progress, user, why, (int)sizeof why);
    free(sums);
    if (i != 0) {
        snprintf(err, (size_t)errsz, "%s; nothing was changed", why);
        goto end;
    }
    if (untar(tarball, stage) != 0 || !is_dir(top)) {
        set_err(err, errsz, "couldn't unpack the update (is tar installed?); nothing was changed", NULL);
        goto end;
    }
    if (check_stage(top, err, errsz) != 0)
        goto end;
    /* The new files on the disk before the old ones go, so a power cut
     * right after can't leave empty ones. */
    if (fd >= 0)
        syncfs(fd);

    /* 2. Each name the update has: the old one into old/, the new one in.
     *    A running program's file may be renamed on Linux; it keeps its
     *    own copy until it exits. Until old/ becomes done/, any failure
     *    puts it all back (undo_swap), at the next start if need be. */
    for (i = 0; files[i]; i++) {
        join(src, sizeof src, top, files[i]);
        if (!is_there(src))
            continue;
        join(dst, sizeof dst, install_dir, files[i]);
        join(was, sizeof was, old, files[i]);
        if (!is_there(dst))
            added |= 1u << i;
        else if (rename(dst, was) != 0)
            break;
        if (rename(src, dst) != 0)
            break;
        if (applied && appliedsz > 0)
            snprintf(applied + strlen(applied), (size_t)appliedsz - strlen(applied), "%s%s", applied[0] ? " " : "",
                     files[i]);
    }
    if (files[i])
        snprintf(err, (size_t)errsz, "couldn't replace %s; the old files were put back", dst);
    else if (rename(old, done) != 0)
        set_err(err, errsz, "couldn't finish in %s; the old files were put back", own);
    else
        ok = 1;
end:
    if (!ok && applied && appliedsz > 0)
        applied[0] = 0;
    end_update(install_dir, own, ok ? 0 : added);
    if (fd >= 0)
        close(fd);
    return ok ? 0 : -1;
}
#endif
