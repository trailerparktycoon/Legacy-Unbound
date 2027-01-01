/* Building an HD texture pack (texpack_build.h, docs/hd-textures.md).
 *
 *   1. Read every texture from the disc (src/texpack/texpack_disc.c), bleed
 *      its colours into the see-through parts, so the upscaler never pulls
 *      junk into an edge, and give it a border (wrapped for solid textures,
 *      which tile, clamped for see-through ones). Alpha goes in a second,
 *      grey image. Textures up to 64x64 share sheets of up to 1024x1024,
 *      each with an 8-pixel border so no neighbour is within the model's
 *      reach; bigger ones are a PNG each with a 4-pixel border. Both go to
 *      <work>/prep/<model>/<chunk>/, chunks of 1,024 textures.
 *   2. Upscale each chunk 4x with one run of realesrgan-ncnn-vulkan into
 *      <work>/up/. While the GPU does chunk N+1, the cores cut chunk N's
 *      textures out of its sheets (or crop their borders off), put the
 *      alpha back, scale to 2x for a 2x pack, make the mips, compress them
 *      to BC7 and delete the chunk's images. The disk holds two chunks.
 *   3. Sort the index and put the pack in place.
 *
 * A smaller pack can also be cut from a bigger one (derive): the Switch's
 * 2x from the PC's 4x, by taking each texture's levels from the second.
 *
 * Everything written comes from the player's own disc and stays on their
 * PC. */
#include "texpack_build.h"

#include "gdl_texpack.h"
#include "gdl_replace.h" /* gdl_replace_close */
#include "texpack_disc.h"
#include "third_party/bc7enc.h"

#include <SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "third_party/stb_image_write.h"
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"

#define PAD 4 /* source pixels of border for the upscaler */
#define UP 4  /* the upscaler's factor */
/* Small textures share sheets: each image costs the upscaler 10-30 ms of
 * its own, whatever its size, and most of the disc is 64x64 or smaller. */
#define SMALL 64      /* largest side that goes on a sheet */
#define SHEET_PAD 8   /* each tile's border: no neighbour within the model's reach */
#define SHEET_W 1024  /* a sheet's size at most */
#define SHEET_H 1024

const TpModel tp_models[] = {
    {"ultrasharp-4x", "4x-UltraSharp: sharp, keeps the grain", "UltraSharp"},
    {"realesrgan-x4plus", "Real-ESRGAN: cleaner, a little soft", "Real-ESRGAN"},
    {"realesrgan-x4plus-anime", "Real-ESRGAN anime: flat, clean lines", "ESRGAN anime"},
    {"realesr-animevideov3", "AnimeVideo v3: quick, soft", "AnimeVideo v3"},
};
const int tp_nmodels = (int)(sizeof tp_models / sizeof tp_models[0]);

/* Classic is the shipped picks as they are. Detailed gives the heroes,
 * monsters, items, weapons and power-ups that the picks send to Real-ESRGAN
 * PBRify SPAN V4 instead (Kim2091, CC0; launcher/models/README.md): more
 * surface detail. Texture lines in the picks (soft effects, pixel fonts)
 * still win over these folder lines. */
const TpStyle tp_styles[] = {
    {"classic", "Classic", "", NULL},
    {"detailed", "Detailed",
     "PLAYERS/ pbrify-span-4x\n"
     "MONSTERS/ pbrify-span-4x\n"
     "ITEMS/ pbrify-span-4x\n"
     "WEAPONS/ pbrify-span-4x\n"
     "POWERUPS/ pbrify-span-4x\n",
     "pbrify-span-4x"},
};
const int tp_nstyles = (int)(sizeof tp_styles / sizeof tp_styles[0]);

int tp_style_index(const char *name)
{
    int i;
    for (i = 0; name && i < tp_nstyles; i++)
        if (!SDL_strcasecmp(tp_styles[i].name, name))
            return i;
    return 0;
}

/* The models the launcher carries, built in by embed_files.py. */
extern const unsigned char model_pbrify_span_param[], model_pbrify_span_bin[];
extern const size_t model_pbrify_span_param_size, model_pbrify_span_bin_size;
static const struct {
    const char *name;
    const unsigned char *param, *bin;
    const size_t *param_size, *bin_size;
} carried[] = {
    {"pbrify-span-4x", model_pbrify_span_param, model_pbrify_span_bin, &model_pbrify_span_param_size,
     &model_pbrify_span_bin_size},
};

#ifdef _WIN32
#define EXE_NAME "realesrgan-ncnn-vulkan.exe"
#else
#define EXE_NAME "realesrgan-ncnn-vulkan"
#endif

/* ---- files and folders ---- */

static int is_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

void tp_mkdirs(const char *path)
{
    char buf[1024];
    size_t i, n = strlen(path);

    if (n >= sizeof buf)
        return;
    memcpy(buf, path, n + 1);
    for (i = 1; i <= n; i++) {
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == 0) {
            char c = buf[i];
            buf[i] = 0;
#ifdef _WIN32
            CreateDirectoryA(buf, NULL);
#else
            mkdir(buf, 0777);
#endif
            buf[i] = c;
        }
    }
}

/* Calls fn for every file under dir (path, size). */
static void each_file(const char *dir, void (*fn)(void *u, const char *path, uint64_t size), void *u, int dirs_too)
{
#ifdef _WIN32
    char pat[1024];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    snprintf(pat, sizeof pat, "%s\\*", dir);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        char full[1024];
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
            continue;
        snprintf(full, sizeof full, "%s\\%s", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            each_file(full, fn, u, dirs_too);
            if (dirs_too)
                fn(u, full, (uint64_t)-1);
        } else {
            fn(u, full, ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    struct dirent *de;
    if (!d)
        return;
    while ((de = readdir(d)) != NULL) {
        char full[1024];
        struct stat sb;
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, ".."))
            continue;
        snprintf(full, sizeof full, "%s/%s", dir, de->d_name);
        if (stat(full, &sb) != 0)
            continue;
        if (S_ISDIR(sb.st_mode)) {
            each_file(full, fn, u, dirs_too);
            if (dirs_too)
                fn(u, full, (uint64_t)-1);
        } else {
            fn(u, full, (uint64_t)sb.st_size);
        }
    }
    closedir(d);
#endif
}

static void add_size(void *u, const char *path, uint64_t size)
{
    (void)path;
    *(uint64_t *)u += size;
}

static void count_file(void *u, const char *path, uint64_t size)
{
    (void)path;
    (void)size;
    (*(int *)u)++;
}

static void remove_one(void *u, const char *path, uint64_t size)
{
    (void)u;
#ifdef _WIN32
    if (size == (uint64_t)-1)
        RemoveDirectoryA(path);
    else
        DeleteFileA(path);
#else
    if (size == (uint64_t)-1)
        rmdir(path);
    else
        remove(path);
#endif
}

uint64_t tp_dir_bytes(const char *dir)
{
    uint64_t n = 0;
    each_file(dir, add_size, &n, 0);
    return n;
}

int tp_dir_delete(const char *dir)
{
    each_file(dir, remove_one, NULL, 1);
#ifdef _WIN32
    RemoveDirectoryA(dir);
#else
    rmdir(dir);
#endif
    return 0;
}

static int count_files(const char *dir)
{
    int n = 0;
    each_file(dir, count_file, &n, 0);
    return n;
}

int tp_count_files(const char *dir)
{
    return count_files(dir);
}

const char *tp_upscaler_exe(const char *dir)
{
    static char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, EXE_NAME);
    return is_file(path) ? path : "";
}

int tp_has_model(const char *dir, const char *model)
{
    char p[1024], b[1024];
    snprintf(p, sizeof p, "%s/models/%s.param", dir, model);
    snprintf(b, sizeof b, "%s/models/%s.bin", dir, model);
    if (is_file(p) && is_file(b))
        return 1;
    /* Models made for several scales carry it in their names (-x4). */
    snprintf(p, sizeof p, "%s/models/%s-x4.param", dir, model);
    snprintf(b, sizeof b, "%s/models/%s-x4.bin", dir, model);
    return is_file(p) && is_file(b);
}

int tp_pack_info(const char *path, int *count, int *scale, uint64_t *bytes)
{
    GdlTexPackHeader h;

    if (gdl_texpack_info(path, &h, bytes) != 0)
        return -1;
    *count = (int)h.count;
    *scale = (int)h.scale;
    return 0;
}

int tp_pack_style(const char *path)
{
    GdlTexPackHeader h;
    uint64_t bytes;

    return gdl_texpack_info(path, &h, &bytes) == 0 ? (int)(h.flags & TP_STYLE_MASK) : -1;
}

/* Writes data to path unless a file of that size and content is there. */
static int put_file(const char *path, const unsigned char *data, size_t n)
{
    FILE *f = fopen(path, "rb");
    unsigned char buf[65536];
    size_t at = 0, got;
    int same = f != NULL;

    while (f && same && (got = fread(buf, 1, sizeof buf, f)) > 0) {
        same = at + got <= n && !memcmp(buf, data + at, got);
        at += got;
    }
    if (f)
        fclose(f);
    if (same && at == n)
        return 0;
    if (!(f = fopen(path, "wb")))
        return -1;
    got = fwrite(data, 1, n, f);
    return fclose(f) == 0 && got == n ? 0 : -1;
}

int tp_install_models(const char *dir)
{
    char path[1100];
    size_t i;
    int r = 0;

    snprintf(path, sizeof path, "%s/models", dir);
    tp_mkdirs(path);
    for (i = 0; i < sizeof carried / sizeof carried[0]; i++) {
        snprintf(path, sizeof path, "%s/models/%s.param", dir, carried[i].name);
        r |= put_file(path, carried[i].param, *carried[i].param_size);
        snprintf(path, sizeof path, "%s/models/%s.bin", dir, carried[i].name);
        r |= put_file(path, carried[i].bin, *carried[i].bin_size);
    }
    return r ? -1 : 0;
}

int tp_replace_file(const char *tmp, const char *path)
{
#ifdef _WIN32
    return MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
#else
    return rename(tmp, path);
#endif
}

/* from's bytes in the new file to, on the disk: 0, -1, or 1 when the disk
 * is full. */
static int copy_to(const char *from, const char *to)
{
#ifdef _WIN32
    if (CopyFileA(from, to, FALSE)) {
        FILE *f = fopen(to, "rb+");
        return f ? gdl_replace_close(f) : -1;
    }
    return GetLastError() == ERROR_DISK_FULL ? 1 : -1;
#else
    FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
    static char buf[1 << 16];
    size_t n;
    int ok = in && out, full = 0;

    while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) {
            ok = 0;
            full = errno == ENOSPC;
        }
    if (ok && ferror(in))
        ok = 0;
    if (out && gdl_replace_close(out) != 0) {
        full = full || (ok && errno == ENOSPC);
        ok = 0;
    }
    if (in)
        fclose(in);
    return ok ? 0 : full ? 1 : -1;
#endif
}

/* Beside the file it replaces, then in its place: a copy cut short (a full
 * card, one pulled out) leaves the one that was there. A card with no room
 * for both gives the old one's up. */
int tp_copy_file(const char *from, const char *to)
{
    char part[1100];
    int r;

    snprintf(part, sizeof part, "%s.part", to);
    r = copy_to(from, part);
    if (r > 0 && is_file(to)) {
        remove(part);
        remove(to);
        r = copy_to(from, part);
    }
    if (r != 0 || tp_replace_file(part, to) != 0) {
        remove(part);
        return -1;
    }
    return 0;
}

void tp_find_sd_card(char *out, int n)
{
    out[0] = 0;
#ifdef _WIN32
    {
        DWORD drives = GetLogicalDrives();
        char root[8], probe[32];
        int i;
        for (i = 3; i < 26; i++) {
            if (!(drives & (1u << i)))
                continue;
            snprintf(root, sizeof root, "%c:\\", 'A' + i);
            if (GetDriveTypeA(root) != DRIVE_REMOVABLE)
                continue;
            snprintf(probe, sizeof probe, "%c:\\switch", 'A' + i);
            if (GetFileAttributesA(probe) != INVALID_FILE_ATTRIBUTES) {
                snprintf(out, (size_t)n, "%c:", 'A' + i);
                return;
            }
        }
    }
#else
    {
        /* Where a card is mounted: a folder of one of these. */
        static const char *const at[] = {
#ifdef __APPLE__
            "/Volumes",
#else
            "/run/media/%s", "/media/%s", "/run/media",
#endif
        };
        const char *user = getenv("USER");
        char dir[256], path[512], probe[600];
        size_t i;

        for (i = 0; i < sizeof at / sizeof at[0]; i++) {
            struct dirent *e;
            struct stat s;
            DIR *d;
            snprintf(dir, sizeof dir, at[i], user && *user ? user : "deck");
            if (!(d = opendir(dir)))
                continue;
            while ((e = readdir(d)) != NULL) {
                if (e->d_name[0] == '.')
                    continue;
                snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
                snprintf(probe, sizeof probe, "%s/switch", path);
                if (strlen(path) < (size_t)n && stat(probe, &s) == 0 && S_ISDIR(s.st_mode)) {
                    snprintf(out, (size_t)n, "%s", path);
                    closedir(d);
                    return;
                }
            }
            closedir(d);
        }
    }
#endif
}

/* ---- running a program ---- */

/* Runs argv[0] in cwd with its output to log, until it ends or *cancel.
 * Calls tick about twice a second. Its exit code, or -1. */
static int run(const char *const *argv, const char *cwd, const char *log, volatile int *cancel,
               void (*tick)(void *u), void *u)
{
#ifdef _WIN32
    char cmd[4096];
    size_t n = 0;
    int i;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    SECURITY_ATTRIBUTES sa;
    HANDLE out = INVALID_HANDLE_VALUE;
    DWORD code = (DWORD)-1;

    for (i = 0; argv[i]; i++)
        n += (size_t)snprintf(cmd + n, sizeof cmd - n, "%s\"%s\"", i ? " " : "", argv[i]);
    memset(&sa, 0, sizeof sa);
    sa.nLength = sizeof sa;
    sa.bInheritHandle = TRUE;
    if (log)
        out = CreateFileA(log, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_ALWAYS,
                          FILE_ATTRIBUTE_NORMAL, NULL);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = out;
    si.hStdInput = INVALID_HANDLE_VALUE;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, cwd, &si, &pi)) {
        if (out != INVALID_HANDLE_VALUE)
            CloseHandle(out);
        return -1;
    }
    for (;;) {
        if (WaitForSingleObject(pi.hProcess, 500) == WAIT_OBJECT_0)
            break;
        if (cancel && *cancel) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
            break;
        }
        if (tick)
            tick(u);
    }
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    return (int)code;
#else
    pid_t pid = fork();
    int status = 0;
    if (pid < 0)
        return -1;
    if (pid == 0) {
        if (log && freopen(log, "a", stdout))
            dup2(fileno(stdout), 2);
        if (cwd && chdir(cwd) != 0)
            _exit(127);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    for (;;) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid)
            break;
        if (cancel && *cancel) {
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            break;
        }
        if (tick)
            tick(u);
        usleep(500000);
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

/* ---- the upscaler ---- */

#ifdef __APPLE__
/* Universal (arm64 and x86_64), MoltenVK inside: no Vulkan to install. */
#define ESRGAN_ZIP_NAME "realesrgan-ncnn-vulkan-20220424-macos.zip"
#elif defined(__linux__)
/* x86-64, Vulkan: the Steam Deck's RADV runs it. curl and unzip come with
 * SteamOS and most distributions. */
#define ESRGAN_ZIP_NAME "realesrgan-ncnn-vulkan-20220424-ubuntu.zip"
#else
#define ESRGAN_ZIP_NAME "realesrgan-ncnn-vulkan-20220424-windows.zip"
#endif
#define ESRGAN_ZIP "https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/" ESRGAN_ZIP_NAME
/* 4x-UltraSharp (Kim2091, CC BY-NC-SA 4.0) as ncnn files, from Upscayl's
 * repository at a fixed commit. */
#define ULTRASHARP_BASE                                                                              \
    "https://raw.githubusercontent.com/upscayl/upscayl/6cfaf45b2aae2847cba4f2313b57ca20a0ddd79c/"   \
    "resources/models/ultrasharp-4x"

/* The models the upscaler's release zip ships (models/ in it). One gone
 * from an upscaler folder (a cleanup, a half-copied cache) is fetched
 * again with the zip: the launcher only writes back the ones it carries. */
static const char *const release_models[] = {"realesrgan-x4plus", "realesrgan-x4plus-anime", "realesr-animevideov3"};

static int release_complete(const char *dir)
{
    size_t i;
    for (i = 0; i < sizeof release_models / sizeof release_models[0]; i++)
        if (!tp_has_model(dir, release_models[i]))
            return 0;
    return 1;
}

int tp_fetch_upscaler(const char *dir, volatile int *cancel, char *err, int errsz)
{
#if defined(_WIN32) || defined(__APPLE__) || defined(__linux__)
    char zip[1024], models[1024], dst[1024], log[1024];
#ifdef _WIN32
    const char *curl = "curl.exe";
#elif defined(__APPLE__)
    const char *curl = "/usr/bin/curl";
#else
    const char *curl = "curl";
#endif
    const char *ext[2] = {".param", ".bin"};
    int i;

    tp_mkdirs(dir);
    snprintf(zip, sizeof zip, "%s/upscaler.zip", dir);
    snprintf(models, sizeof models, "%s/models", dir);
    snprintf(log, sizeof log, "%s/download.log", dir);
    /* The zip goes once it is unpacked: one still there means that was cut
     * short, and any file from it may be too. */
    if (!tp_upscaler_exe(dir)[0] || !release_complete(dir) || is_file(zip)) {
        /* GDL_UPSCALER_ZIP: another place for the zip (tests: a file:// URL). */
        const char *url = getenv("GDL_UPSCALER_ZIP") && getenv("GDL_UPSCALER_ZIP")[0] ? getenv("GDL_UPSCALER_ZIP")
                                                                                       : ESRGAN_ZIP;
        const char *a[] = {curl, "-sSfL", "--retry", "3", "-o", zip, url, NULL};
#ifdef _WIN32
        const char *x[] = {"tar.exe", "-xf", zip, "-C", dir, NULL};
#elif defined(__APPLE__)
        const char *x[] = {"/usr/bin/ditto", "-x", "-k", zip, dir, NULL};
#else
        const char *x[] = {"unzip", "-o", "-q", zip, "-d", dir, NULL};
#endif
        if (run(a, dir, log, cancel, NULL, NULL) != 0) {
            snprintf(err, (size_t)errsz, "The upscaler didn't download. Check the internet connection and the free space on "
                                         "the disk, then try again.");
            return -1;
        }
        if (run(x, dir, log, cancel, NULL, NULL) != 0 || !tp_upscaler_exe(dir)[0]) {
#ifdef _WIN32
            snprintf(err, (size_t)errsz, "The upscaler downloaded but didn't unpack. Free some space on the disk, then "
                                         "try again (it needs Windows 10 or later).");
#elif defined(__APPLE__)
            snprintf(err, (size_t)errsz, "The upscaler downloaded but didn't unpack. Free some space on the disk, then "
                                         "try again.");
#else
            snprintf(err, (size_t)errsz, "The upscaler downloaded but didn't unpack. Install unzip if it's missing, free "
                                         "some space on the disk, then try again.");
#endif
            return -1;
        }
#ifndef _WIN32
        /* The zip doesn't keep its execute bit. */
        chmod(tp_upscaler_exe(dir), 0755);
#endif
        remove(zip);
    }
    tp_mkdirs(models);
    for (i = 0; i < 2; i++) {
        char url[512];
        snprintf(url, sizeof url, "%s%s", ULTRASHARP_BASE, ext[i]);
        snprintf(dst, sizeof dst, "%s/ultrasharp-4x%s", models, ext[i]);
        if (!is_file(dst)) {
            /* Its name only once it is whole: a download the launcher was
             * closed in would pass for the model ever after. */
            char part[1040];
            const char *a[] = {curl, "-sSfL", "--retry", "3", "-o", part, url, NULL};
            snprintf(part, sizeof part, "%s.download", dst);
            if (run(a, dir, log, cancel, NULL, NULL) != 0 || tp_replace_file(part, dst) != 0) {
                remove(part);
                snprintf(err, (size_t)errsz, "The 4x-UltraSharp model didn't download. Check the internet connection and "
                                             "the free space on the disk, then try again.");
                return -1;
            }
        }
    }
    if (tp_install_models(dir) != 0) {
        snprintf(err, (size_t)errsz, "Couldn't write the upscaler's models to %s: is the disk full?", models);
        return -1;
    }
    return 0;
#else
    (void)dir;
    (void)cancel;
    snprintf(err, (size_t)errsz, "Fetch realesrgan-ncnn-vulkan for this system into %s by hand (docs/hd-textures.md).", dir);
    return -1;
#endif
}

/* ---- images ---- */

/* Bleeds colour into alpha-0 pixels from their visible neighbours, a ring
 * at a time, so filters and the upscaler see sensible colour there. */
static void bleed(unsigned char *px, int w, int h)
{
    unsigned char *known = (unsigned char *)malloc((size_t)w * h), *next;
    int pass, x, y, any = 0, missing = 0;

    if (!known)
        return;
    for (y = 0; y < w * h; y++) {
        known[y] = px[y * 4 + 3] != 0;
        any |= known[y];
        missing |= !known[y];
    }
    if (!any || !missing || !(next = (unsigned char *)malloc((size_t)w * h))) {
        free(known);
        return;
    }
    for (pass = 0; pass < 64 && missing; pass++) {
        memcpy(next, known, (size_t)w * h);
        missing = 0;
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++) {
                int i = y * w + x, dx, dy, n = 0, s[3] = {0, 0, 0};
                if (known[i])
                    continue;
                for (dy = -1; dy <= 1; dy++)
                    for (dx = -1; dx <= 1; dx++) {
                        int xx = (x + dx + w) % w, yy = (y + dy + h) % h, j = yy * w + xx;
                        if ((dx || dy) && known[j]) {
                            s[0] += px[j * 4];
                            s[1] += px[j * 4 + 1];
                            s[2] += px[j * 4 + 2];
                            n++;
                        }
                    }
                if (n) {
                    px[i * 4] = (unsigned char)((s[0] + n / 2) / n);
                    px[i * 4 + 1] = (unsigned char)((s[1] + n / 2) / n);
                    px[i * 4 + 2] = (unsigned char)((s[2] + n / 2) / n);
                    next[i] = 1;
                } else {
                    missing = 1;
                }
            }
        memcpy(known, next, (size_t)w * h);
    }
    free(next);
    free(known);
}

/* The image with a border of pad pixels, as RGB: its colour, or its alpha
 * as grey. */
static unsigned char *padded(const unsigned char *px, int w, int h, int wrap, int alpha, int pad)
{
    int pw = w + 2 * pad, ph = h + 2 * pad, x, y;
    unsigned char *o = (unsigned char *)malloc((size_t)pw * ph * 3);

    if (!o)
        return NULL;
    for (y = 0; y < ph; y++)
        for (x = 0; x < pw; x++) {
            int sx = x - pad, sy = y - pad;
            const unsigned char *s;
            unsigned char *d = o + ((size_t)y * pw + x) * 3;
            if (wrap) {
                sx = (sx % w + w) % w;
                sy = (sy % h + h) % h;
            } else {
                sx = sx < 0 ? 0 : sx >= w ? w - 1 : sx;
                sy = sy < 0 ? 0 : sy >= h ? h - 1 : sy;
            }
            s = px + ((size_t)sy * w + sx) * 4;
            if (alpha) {
                d[0] = d[1] = d[2] = s[3];
            } else {
                d[0] = s[0];
                d[1] = s[1];
                d[2] = s[2];
            }
        }
    return o;
}

/* Half size by 2x2 boxes, colour weighted by alpha so see-through pixels
 * don't darken the edges. */
static void half(const unsigned char *s, int w, int h, unsigned char *d, int opaque)
{
    int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1, x, y, k;

    for (y = 0; y < nh; y++)
        for (x = 0; x < nw; x++) {
            int sx[2], sy[2], i, j, a = 0, c[3] = {0, 0, 0}, plain[3] = {0, 0, 0};
            sx[0] = x * 2 < w ? x * 2 : w - 1;
            sx[1] = x * 2 + 1 < w ? x * 2 + 1 : w - 1;
            sy[0] = y * 2 < h ? y * 2 : h - 1;
            sy[1] = y * 2 + 1 < h ? y * 2 + 1 : h - 1;
            for (j = 0; j < 2; j++)
                for (i = 0; i < 2; i++) {
                    const unsigned char *p = s + ((size_t)sy[j] * w + sx[i]) * 4;
                    for (k = 0; k < 3; k++) {
                        c[k] += p[k] * p[3];
                        plain[k] += p[k];
                    }
                    a += p[3];
                }
            for (k = 0; k < 3; k++)
                d[((size_t)y * nw + x) * 4 + k] =
                    (unsigned char)(opaque || a == 0 ? (plain[k] + 2) / 4 : (c[k] + a / 2) / a);
            d[((size_t)y * nw + x) * 4 + 3] = (unsigned char)((a + 2) / 4);
        }
}

static void bc7_level(const unsigned char *px, int w, int h, unsigned char *out,
                      const bc7enc_compress_block_params *bp)
{
    int bx, by, x, y;
    unsigned char blk[16 * 4];

    for (by = 0; by < (h + 3) / 4; by++)
        for (bx = 0; bx < (w + 3) / 4; bx++) {
            for (y = 0; y < 4; y++)
                for (x = 0; x < 4; x++) {
                    int sx = bx * 4 + x, sy = by * 4 + y;
                    sx = sx < w ? sx : w - 1;
                    sy = sy < h ? sy : h - 1;
                    memcpy(blk + (y * 4 + x) * 4, px + ((size_t)sy * w + sx) * 4, 4);
                }
            bc7enc_compress_block(out, blk, bp);
            out += 16;
        }
}

/* ---- the build ---- */

#define CHUNK 1024 /* textures per upscaler run: what's on disk at once */

typedef struct {
    uint64_t key;
    uint16_t w, h;
    uint8_t opaque, model; /* model: index into the build's list */
    uint8_t small, bad;    /* small: on sheets; bad: its upscaled tile is missing */
    int chunk;
    /* small: the bled RGBA until its chunk's sheets are written, then the
     * 4x RGBA cut from the upscaled sheets until it's packed */
    unsigned char *px;
    int16_t sheet[2], sx[2], sy[2]; /* small: its tile per pass (rgb, a) */
} Tex;

struct Choice {
    char what[64];
    int is_key;
    uint64_t key;
    int model;
};

typedef struct Build {
    const TpBuildOpts *o;
    TpProgress *pr;
    Tex *tex;
    int ntex, cap;
    /* models in use: the default first, then any the choices name */
    char models[8][64];
    int nmodels;
    int count[8]; /* textures per model, for its chunks */
    int prep_failed;
    struct Choice *ch;
    int nch, def; /* def: the model for textures no line names */
    /* upscaling, on its own thread while the chunk before is packed */
    char watch_dir[1024];
    volatile int watch_in, up_n; /* images in, textures in the chunk */
    volatile int up_done;        /* textures upscaled, chunks before this */
    volatile int up_part;        /* and in this one, from its images out */
    volatile int stop;           /* ends the upscaler: Stop, or the packing failed */
    /* packing: the chunk's textures, taken by the workers in turn */
    int *todo;
    int ntodo;
    int nsheets[2]; /* the chunk's sheets per pass */
    SDL_atomic_t next;
    void (*job)(struct Build *b, int i);
    int njobs;
    FILE *out;
    uint64_t offset;
    GdlTexPackEntry *entries;
    int nentries;
    SDL_mutex *lock;
    bc7enc_compress_block_params bp;
    int failed;
    int packed; /* textures done, for the progress */
} Build;

static int model_index(Build *b, const char *name)
{
    int i;
    for (i = 0; i < b->nmodels; i++)
        if (!strcmp(b->models[i], name))
            return i;
    if (b->nmodels == 8)
        return 0;
    snprintf(b->models[b->nmodels], sizeof b->models[0], "%s", name);
    return b->nmodels++;
}

static int prefix_ieq(const char *dir, const char *pre)
{
    for (; *pre; pre++, dir++) {
        char a = *dir == '\\' ? '/' : *dir, c = *pre == '\\' ? '/' : *pre;
        if (a >= 'a' && a <= 'z') a = (char)(a - 32);
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (a != c)
            return 0;
    }
    return 1;
}

/* The same folder or key, in any case and with either slash, as choose()
 * takes them. */
static int same_what(const char *a, const char *b)
{
    return prefix_ieq(a, b) && strlen(a) == strlen(b);
}

/* The choices file: "<folder>/ <model>" or "<16 hex digits> <model>" per
 * line, # for comments, and "* <model>" for every other texture; the model
 * "original" leaves textures out of the pack. A texture's own line wins over its folder's; the longest folder
 * wins over shorter ones. */
static void add_choice(Build *b, const char *line)
{
    char what[128], model[64];
    struct Choice *nc;
    int i;

    if (line[0] == '#' || sscanf(line, "%127s %63s", what, model) != 2)
        return;
    /* A later line for the same folder or texture replaces the earlier. */
    for (i = 0; i < b->nch; i++)
        if (same_what(b->ch[i].what, what)) {
            b->ch[i].model = !strcmp(model, "original") ? -1 : model_index(b, model);
            return;
        }
    {
        nc = (struct Choice *)realloc(b->ch, sizeof(*nc) * (size_t)(b->nch + 1));
        if (!nc)
            return;
        b->ch = nc;
        memset(&b->ch[b->nch], 0, sizeof(*nc));
        snprintf(b->ch[b->nch].what, sizeof b->ch[0].what, "%s", what);
        b->ch[b->nch].is_key = strlen(what) == 16 && strspn(what, "0123456789abcdefABCDEF") == 16;
        if (b->ch[b->nch].is_key)
            b->ch[b->nch].key = strtoull(what, NULL, 16);
        b->ch[b->nch].model = !strcmp(model, "original") ? -1 : model_index(b, model);
        if (!strcmp(what, "*"))
            b->def = b->ch[b->nch].model;
        else
            b->nch++;
    }
}

static void add_lines(Build *b, const char *p)
{
    char line[256];

    while (p && *p) {
        size_t n = strcspn(p, "\n");
        snprintf(line, sizeof line, "%.*s", (int)(n < sizeof line - 1 ? n : sizeof line - 1), p);
        add_choice(b, line);
        p += n;
        if (*p)
            p++;
    }
}

FILE *tp_open_choices(const char *path)
{
    static const unsigned char mark[3] = {0xEF, 0xBB, 0xBF};
    unsigned char start[3];
    FILE *f = fopen(path, "r");

    if (f && (fread(start, 1, sizeof start, f) != sizeof start || memcmp(start, mark, sizeof start) != 0))
        rewind(f);
    return f;
}

/* The shipped picks (choices_base), the style's lines over them, then the
 * file's lines over those. */
static void load_choices(Build *b)
{
    FILE *f;
    char line[256];
    int start = 1; /* a line longer than that comes in parts: only the first can be a pick */

    add_lines(b, b->o->choices_base);
    if (b->o->style > 0 && b->o->style < tp_nstyles)
        add_lines(b, tp_styles[b->o->style].lines);
    if (!b->o->choices || !(f = tp_open_choices(b->o->choices)))
        return;
    while (fgets(line, sizeof line, f)) {
        if (start)
            add_choice(b, line);
        start = strchr(line, '\n') != NULL;
    }
    fclose(f);
}

static int choose(Build *b, uint64_t key, const char *dir)
{
    int i, best = b->def, bestlen = -1;
    char d[512];

    snprintf(d, sizeof d, "%s/", dir); /* so "STATIC/" names STATIC itself */
    dir = d;
    for (i = 0; i < b->nch; i++) {
        if (b->ch[i].is_key) {
            if (b->ch[i].key == key)
                return b->ch[i].model;
        } else if ((int)strlen(b->ch[i].what) > bestlen && prefix_ieq(dir, b->ch[i].what)) {
            best = b->ch[i].model;
            bestlen = (int)strlen(b->ch[i].what);
        }
    }
    return best;
}

typedef struct {
    FILE *f;
    int ok;
} PngOut;

static void png_out(void *u, void *data, int n)
{
    PngOut *o = (PngOut *)u;
    if (fwrite(data, 1, (size_t)n, o->f) != (size_t)n)
        o->ok = 0;
}

/* w x h RGB to path; 1 when all of it is in the file (stb's own writer
 * doesn't notice a full disk). */
static int write_png(const char *path, int w, int h, const unsigned char *px)
{
    PngOut o;

    o.ok = 1;
    if (!(o.f = fopen(path, "wb")))
        return 0;
    if (!stbi_write_png_to_func(png_out, &o, w, h, 3, px, w * 3))
        o.ok = 0;
    if (fclose(o.f) != 0)
        o.ok = 0;
    return o.ok;
}

/* <work>/<kind>/<model>/<chunk>[/<key>.png]: a chunk's images share one
 * folder, so one run of the upscaler (3 s to start) takes them all. Alpha
 * images start "a-". */
static void work_path(Build *b, char *out, size_t n, const char *kind, int model, int chunk, int alpha,
                      uint64_t key)
{
    if (key)
        snprintf(out, n, "%s/%s/%s/%d/%s%016llx.png", b->o->work_dir, kind, b->models[model], chunk,
                 alpha ? "a-" : "", (unsigned long long)key);
    else
        snprintf(out, n, "%s/%s/%s/%d", b->o->work_dir, kind, b->models[model], chunk);
}

static int write_prep(Build *b, const Tex *t, unsigned char *px, int alpha)
{
    char path[1024];
    unsigned char *p = padded(px, t->w, t->h, !alpha && t->opaque, alpha, PAD);
    int ok;

    work_path(b, path, sizeof path, "prep", t->model, t->chunk, alpha, 0);
    tp_mkdirs(path);
    work_path(b, path, sizeof path, "prep", t->model, t->chunk, alpha, t->key);
    ok = p && write_png(path, t->w + 2 * PAD, t->h + 2 * PAD, p);
    free(p);
    return ok;
}

/* <work>/<kind>/<model>/<chunk>/[a-]sheet<n>.png */
static void sheet_path(Build *b, char *out, size_t n, const char *kind, int m, int c, int pass, int sheet)
{
    snprintf(out, n, "%s/%s/%s/%d/%ssheet%03d.png", b->o->work_dir, kind, b->models[m], c, pass ? "a-" : "",
             sheet);
}

typedef struct {
    int w, h, i;
} Tile;

static int cmp_tile(const void *x, const void *y)
{
    const Tile *a = (const Tile *)x, *c = (const Tile *)y;
    if (a->h != c->h)
        return c->h - a->h;
    if (a->w != c->w)
        return c->w - a->w;
    return a->i - c->i;
}

/* Writes one sheet: tiles[0..n) at their places, the sheet cut down to
 * what they cover. */
static int write_sheet(Build *b, const Tile *tiles, int n, int pass, int sheet, int sw, int sh)
{
    char path[1024];
    unsigned char *img = (unsigned char *)calloc((size_t)sw * sh, 3);
    int k, ok;

    if (!img)
        return 0;
    for (k = 0; k < n; k++) {
        const Tex *t = &b->tex[tiles[k].i];
        int tw = tiles[k].w, th = tiles[k].h, y;
        unsigned char *p = padded(t->px, t->w, t->h, !pass && t->opaque, pass, SHEET_PAD);
        if (!p) {
            free(img);
            return 0;
        }
        for (y = 0; y < th; y++)
            memcpy(img + ((size_t)(t->sy[pass] + y) * sw + t->sx[pass]) * 3, p + (size_t)y * tw * 3,
                   (size_t)tw * 3);
        free(p);
    }
    {
        const Tex *t = &b->tex[tiles[0].i];
        work_path(b, path, sizeof path, "prep", t->model, t->chunk, 0, 0);
        tp_mkdirs(path);
        sheet_path(b, path, sizeof path, "prep", t->model, t->chunk, pass, sheet);
    }
    ok = write_png(path, sw, sh, img);
    free(img);
    return ok;
}

/* Lays the chunk's small textures out on sheets, in rows tallest first,
 * once for colour and once for the alpha of the see-through ones, and
 * writes them. Their own pixels are then let go. */
static int write_sheets(Build *b, int m, int c)
{
    Tile *tiles = (Tile *)malloc(sizeof(Tile) * CHUNK);
    int i, n, pass, ok = 1;

    if (!tiles)
        return 0;
    for (pass = 0; pass < 2 && ok; pass++) {
        int x = 0, y = 0, row = 0, sheet = 0, first = 0, sw = 0, k;
        n = 0;
        for (i = 0; i < b->ntex && n < CHUNK; i++) {
            Tex *t = &b->tex[i];
            if (t->model == m && t->chunk == c && t->small && t->px && (!pass || !t->opaque)) {
                tiles[n].w = t->w + 2 * SHEET_PAD;
                tiles[n].h = t->h + 2 * SHEET_PAD;
                tiles[n++].i = i;
            }
        }
        qsort(tiles, (size_t)n, sizeof(Tile), cmp_tile);
        for (k = 0; k <= n && ok; k++) {
            Tex *t;
            if (k < n && x + tiles[k].w > SHEET_W) {
                y += row;
                x = row = 0;
            }
            if (k == n || y + tiles[k].h > SHEET_H) {
                if (k > first)
                    ok = write_sheet(b, tiles + first, k - first, pass, sheet++, sw, y + row);
                first = k;
                x = y = row = sw = 0;
                if (k == n)
                    break;
            }
            t = &b->tex[tiles[k].i];
            t->sheet[pass] = (int16_t)sheet;
            t->sx[pass] = (int16_t)x;
            t->sy[pass] = (int16_t)y;
            x += tiles[k].w;
            row = tiles[k].h > row ? tiles[k].h : row;
            sw = x > sw ? x : sw;
        }
    }
    for (i = 0; i < b->ntex; i++)
        if (b->tex[i].model == m && b->tex[i].chunk == c && b->tex[i].small) {
            free(b->tex[i].px);
            b->tex[i].px = NULL;
        }
    free(tiles);
    return ok;
}

static int on_texture(void *u, uint64_t key, int w, int h, const unsigned char *rgba, const char *dir)
{
    Build *b = (Build *)u;
    unsigned char *copy;
    int i, opaque = 1, m;
    Tex *t;

    if (b->pr->cancel)
        return 1;
    m = choose(b, key, dir);
    if (m < 0 || w > 1024 || h > 1024)
        return 0;
    for (i = 0; i < w * h; i++)
        if (rgba[i * 4 + 3] != 255) {
            opaque = 0;
            break;
        }
    if (b->ntex == b->cap) {
        int nc = b->cap ? b->cap * 2 : 4096;
        Tex *nt = (Tex *)realloc(b->tex, sizeof(Tex) * (size_t)nc);
        if (!nt)
            return 1;
        b->tex = nt;
        b->cap = nc;
    }
    t = &b->tex[b->ntex++];
    memset(t, 0, sizeof *t);
    t->key = key;
    t->w = (uint16_t)w;
    t->h = (uint16_t)h;
    t->opaque = (uint8_t)opaque;
    t->model = (uint8_t)m;
    t->small = w <= SMALL && h <= SMALL;
    t->chunk = b->count[m]++ / CHUNK;
    b->pr->done = b->ntex;
    copy = (unsigned char *)malloc((size_t)w * h * 4);
    if (!copy)
        return 1;
    memcpy(copy, rgba, (size_t)w * h * 4);
    bleed(copy, w, h);
    if (t->small) {
        /* Kept until the chunk is full, then written on its sheets. */
        t->px = copy;
    } else {
        if (!write_prep(b, t, copy, 0) || (!opaque && !write_prep(b, t, copy, 1)))
            b->prep_failed = 1;
        free(copy);
    }
    if (b->count[m] % CHUNK == 0 && !write_sheets(b, m, t->chunk))
        b->prep_failed = 1;
    return b->prep_failed;
}

/* The build's progress: a texture is half done once it's upscaled. */
static void progress(Build *b)
{
    b->pr->done = (b->up_done + b->up_part + b->packed) / 2;
}

static void up_tick(void *u)
{
    Build *b = (Build *)u;
    if (b->pr->cancel)
        b->stop = 1;
    if (b->watch_dir[0] && b->watch_in > 0)
        b->up_part = (int)((int64_t)b->up_n * count_files(b->watch_dir) / b->watch_in);
    progress(b);
}

/* Counts a picture without its end: what a full disk leaves, though the
 * upscaler says all went well. */
static void count_cut(void *u, const char *path, uint64_t size)
{
    static const unsigned char iend[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xAE, 0x42, 0x60, 0x82};
    unsigned char b[12];
    FILE *f = fopen(path, "rb");

    if (!f || size < sizeof b || fseek(f, -(long)sizeof b, SEEK_END) != 0 || fread(b, 1, sizeof b, f) != sizeof b ||
        memcmp(b, iend, sizeof b) != 0)
        ++*(int *)u;
    if (f)
        fclose(f);
}

static int cut_pictures(const char *dir)
{
    int n = 0;
    each_file(dir, count_cut, &n, 0);
    return n;
}

/* Upscales one chunk: prep/<model>/<chunk> to up/<model>/<chunk>. */
static int upscale_chunk(Build *b, int m, int c)
{
    const char *exe = tp_upscaler_exe(b->o->upscaler_dir);
    char exe_copy[1024], log[1024], in[1024], out[1024];
    /* Two loaders, four GPU workers, four savers: 10% faster than its
     * default (1:2:2) on level chunks, a quarter on effects (RTX 5080). */
    const char *argv[] = {exe_copy, "-i", in, "-o", out, "-n", b->models[m], "-s", "4", "-f", "png",
                          "-j", "2:4:4", NULL};
    int code;

    snprintf(exe_copy, sizeof exe_copy, "%s", exe);
    snprintf(log, sizeof log, "%s/upscaler.log", b->o->work_dir);
    work_path(b, in, sizeof in, "prep", m, c, 0, 0);
    work_path(b, out, sizeof out, "up", m, c, 0, 0);
    b->watch_in = count_files(in);
    if (!b->watch_in)
        return 0;
    tp_mkdirs(out);
    snprintf(b->watch_dir, sizeof b->watch_dir, "%s", out);
    code = run(argv, b->o->upscaler_dir, log, &b->stop, up_tick, b);
    if (!b->stop && (code != 0 || cut_pictures(out))) {
        /* A card short of memory may manage with its own default, and a disk
         * that was full may have room again (the chunk before is gone). */
        argv[11] = NULL;
        code = run(argv, b->o->upscaler_dir, log, &b->stop, up_tick, b);
    }
    b->watch_dir[0] = 0;
    if (b->stop)
        return 1;
    if (code != 0) {
        snprintf(b->pr->err, sizeof b->pr->err,
                 "The upscaler stopped with code %d. It needs a graphics card with Vulkan; its log is %s.", code,
                 log);
        return -1;
    }
    if (cut_pictures(out)) {
        snprintf(b->pr->err, sizeof b->pr->err,
                 "The disk filled up while upscaling (%s). Free some space there, then build again.", b->o->work_dir);
        return -1;
    }
    return 0;
}

static unsigned char *load_up(Build *b, const Tex *t, int alpha, int *ok)
{
    char path[1024];
    int w, h, n;
    unsigned char *px;

    work_path(b, path, sizeof path, "up", t->model, t->chunk, alpha, t->key);
    px = stbi_load(path, &w, &h, &n, 3);
    *ok = px && w == (t->w + 2 * PAD) * UP && h == (t->h + 2 * PAD) * UP;
    return px;
}

/* A texture's 4x RGBA: cut from its sheets already, or from its own
 * images with their border cropped off. */
static unsigned char *upscaled(Build *b, Tex *t)
{
    int ok, ok_a = 1, W = t->w * UP, H = t->h * UP, x, y, sw = (t->w + 2 * PAD) * UP;
    unsigned char *rgb, *a = NULL, *px;

    if (t->small) {
        px = t->px;
        t->px = NULL;
        return t->bad ? (free(px), NULL) : px;
    }
    rgb = load_up(b, t, 0, &ok);
    if (!t->opaque)
        a = load_up(b, t, 1, &ok_a);
    px = (unsigned char *)malloc((size_t)W * H * 4);
    if (!ok || !ok_a || !px) {
        stbi_image_free(rgb);
        stbi_image_free(a);
        free(px);
        return NULL;
    }
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            size_t s = ((size_t)(y + PAD * UP) * sw + x + PAD * UP) * 3;
            unsigned char *d = px + ((size_t)y * W + x) * 4;
            d[0] = rgb[s];
            d[1] = rgb[s + 1];
            d[2] = rgb[s + 2];
            d[3] = t->opaque ? 255 : a[s];
        }
    stbi_image_free(rgb);
    stbi_image_free(a);
    return px;
}

/* One texture: the pack's levels, BC7, in a new buffer. */
static unsigned char *pack_one(Build *b, Tex *t, GdlTexPackEntry *e)
{
    int scale = b->o->scale, levels, l, w = t->w * UP, h = t->h * UP;
    unsigned char *px = upscaled(b, t), *nx, *out, *o;
    uint32_t size = 0;

    if (!px)
        return NULL;
    nx = (unsigned char *)malloc((size_t)(w / 2 + 1) * (h / 2 + 1) * 4);
    while (w > t->w * scale && nx) {
        half(px, w, h, nx, t->opaque);
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        memcpy(px, nx, (size_t)w * h * 4);
    }
    levels = gdl_texpack_level_count(w, h);
    {
        int lw = w, lh = h;
        for (l = 0; l < levels; l++) {
            size += gdl_texpack_level_size(GDL_TEXPACK_BC7, lw, lh);
            lw = lw > 1 ? lw / 2 : 1;
            lh = lh > 1 ? lh / 2 : 1;
        }
    }
    out = (unsigned char *)malloc(size);
    if (!out || !nx) {
        free(out);
        free(nx);
        free(px);
        return NULL;
    }
    e->key = t->key;
    e->width = (uint16_t)w;
    e->height = (uint16_t)h;
    e->levels = (uint8_t)levels;
    e->format = GDL_TEXPACK_BC7;
    e->opaque = t->opaque;
    e->size = size;
    o = out;
    for (l = 0; l < levels; l++) {
        bc7_level(px, w, h, o, &b->bp);
        o += gdl_texpack_level_size(GDL_TEXPACK_BC7, w, h);
        if (l + 1 < levels) {
            half(px, w, h, nx, t->opaque);
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
            memcpy(px, nx, (size_t)w * h * 4);
        }
    }
    free(nx);
    free(px);
    return out;
}

static int write_entry(Build *b, GdlTexPackEntry *e, const unsigned char *data)
{
    e->offset = b->offset;
    if (fwrite(data, 1, e->size, b->out) != e->size)
        return -1;
    b->offset += e->size;
    b->entries[b->nentries++] = *e;
    return 0;
}

/* Runs b->job(b, 0..njobs) on threads threads, each taking the next. */
static int SDLCALL pool_worker(void *u)
{
    Build *b = (Build *)u;
    int i;

    while (!b->pr->cancel && !b->failed && (i = SDL_AtomicAdd(&b->next, 1)) < b->njobs)
        b->job(b, i);
    return 0;
}

static void pool_run(Build *b, void (*job)(Build *b, int i), int njobs, int threads)
{
    SDL_Thread *th[64];
    int i;

    b->job = job;
    b->njobs = njobs;
    SDL_AtomicSet(&b->next, 0);
    threads = threads < 1 ? 1 : threads > 64 ? 64 : threads;
    for (i = 0; i < threads; i++)
        th[i] = SDL_CreateThread(pool_worker, "texpack", b);
    for (i = 0; i < threads; i++)
        if (th[i])
            SDL_WaitThread(th[i], NULL);
        else
            pool_worker(b);
}

/* Cuts the tiles of one upscaled sheet (job i: rgb sheets, then alpha)
 * into their textures' 4x RGBA. */
static void cut_job(Build *b, int i)
{
    int pass = i >= b->nsheets[0], sheet = pass ? i - b->nsheets[0] : i, iw = 0, ih = 0, n, k, x, y;
    char path[1024];
    unsigned char *img;
    const Tex *t0 = &b->tex[b->todo[0]];

    sheet_path(b, path, sizeof path, "up", t0->model, t0->chunk, pass, sheet);
    img = stbi_load(path, &iw, &ih, &n, 3);
    for (k = 0; k < b->ntodo; k++) {
        Tex *t = &b->tex[b->todo[k]];
        int W = t->w * UP, H = t->h * UP, x0, y0;
        if (!t->small || !t->px || t->sheet[pass] != sheet || (pass && t->opaque))
            continue;
        x0 = (t->sx[pass] + SHEET_PAD) * UP;
        y0 = (t->sy[pass] + SHEET_PAD) * UP;
        if (!img || x0 + W > iw || y0 + H > ih) {
            t->bad = 1;
            continue;
        }
        for (y = 0; y < H; y++)
            for (x = 0; x < W; x++) {
                const unsigned char *s = img + ((size_t)(y0 + y) * iw + x0 + x) * 3;
                unsigned char *d = t->px + ((size_t)y * W + x) * 4;
                if (pass) {
                    d[3] = s[0];
                } else {
                    d[0] = s[0];
                    d[1] = s[1];
                    d[2] = s[2];
                }
            }
    }
    stbi_image_free(img);
}

static void pack_job(Build *b, int i)
{
    GdlTexPackEntry e;
    unsigned char *data;

    memset(&e, 0, sizeof e);
    data = pack_one(b, &b->tex[b->todo[i]], &e);
    SDL_LockMutex(b->lock);
    if (data && write_entry(b, &e, data) != 0)
        b->failed = 1;
    b->packed++;
    progress(b);
    SDL_UnlockMutex(b->lock);
    free(data);
}

/* Packs one upscaled chunk: its sheets cut up, then every texture. */
static void pack_chunk(Build *b, int m, int c, int threads)
{
    int i;

    b->ntodo = 0;
    b->nsheets[0] = b->nsheets[1] = 0;
    for (i = 0; i < b->ntex; i++) {
        Tex *t = &b->tex[i];
        if (t->model != m || t->chunk != c)
            continue;
        b->todo[b->ntodo++] = i;
        if (t->small) {
            /* Its 4x RGBA, for the sheets' tiles to be cut into. */
            t->px = (unsigned char *)malloc((size_t)t->w * UP * t->h * UP * 4);
            t->bad = !t->px;
            if (t->px)
                memset(t->px, 255, (size_t)t->w * UP * t->h * UP * 4);
            if (t->sheet[0] >= b->nsheets[0])
                b->nsheets[0] = t->sheet[0] + 1;
            if (!t->opaque && t->sheet[1] >= b->nsheets[1])
                b->nsheets[1] = t->sheet[1] + 1;
        }
    }
    if (!b->ntodo)
        return;
    /* Each sheet decodes to 48 MB: a few at a time. */
    pool_run(b, cut_job, b->nsheets[0] + b->nsheets[1], threads < 8 ? threads : 8);
    pool_run(b, pack_job, b->ntodo, threads);
    for (i = 0; i < b->ntodo; i++) {
        Tex *t = &b->tex[b->todo[i]];
        free(t->px);
        t->px = NULL;
    }
}

static int cmp_entry(const void *x, const void *y)
{
    uint64_t a = ((const GdlTexPackEntry *)x)->key, c = ((const GdlTexPackEntry *)y)->key;
    return a < c ? -1 : a > c;
}

static int open_pack(Build *b, char *tmp, size_t n)
{
    GdlTexPackHeader h;

    snprintf(tmp, n, "%s.tmp", b->o->out_path);
    b->out = fopen(tmp, "wb");
    if (!b->out) {
        snprintf(b->pr->err, sizeof b->pr->err, "Couldn't write %s (%s).", tmp, strerror(errno));
        return -1;
    }
    memset(&h, 0, sizeof h);
    if (fwrite(&h, sizeof h, 1, b->out) != 1)
        b->failed = 1;
    b->offset = sizeof h;
    b->lock = SDL_CreateMutex();
    return 0;
}

#define PACK_DISK_FULL "Writing the pack failed: is the disk full? Free some space, then build again."

/* Writes the index and the header, and puts the pack in place. */
static int close_pack(Build *b, const char *tmp, int ok, int scale, uint32_t flags)
{
    GdlTexPackHeader h;

    if (b->lock)
        SDL_DestroyMutex(b->lock);
    b->lock = NULL;
    if (!ok || b->pr->cancel || b->failed || !b->nentries) {
        fclose(b->out);
        remove(tmp);
        if (b->pr->cancel)
            return 1;
        if (!b->pr->err[0])
            snprintf(b->pr->err, sizeof b->pr->err,
                     b->failed ? PACK_DISK_FULL : "No texture came out of the upscaler.");
        return -1;
    }
    qsort(b->entries, (size_t)b->nentries, sizeof(GdlTexPackEntry), cmp_entry);
    memset(&h, 0, sizeof h);
    memcpy(h.magic, GDL_TEXPACK_MAGIC, 8);
    h.version = GDL_TEXPACK_VERSION;
    h.count = (uint32_t)b->nentries;
    h.scale = (uint32_t)scale;
    h.flags = flags; /* the style (TP_STYLE_MASK); 0, Classic, in older packs */
    h.index_offset = b->offset;
    /* On the disk before it takes the old pack's place: a power cut soon
     * after must not leave neither. */
    ok = fwrite(b->entries, sizeof(GdlTexPackEntry), (size_t)b->nentries, b->out) == (size_t)b->nentries &&
         fseek(b->out, 0, SEEK_SET) == 0 && fwrite(&h, sizeof h, 1, b->out) == 1;
    if (gdl_replace_close(b->out) != 0 || !ok) {
        remove(tmp);
        snprintf(b->pr->err, sizeof b->pr->err, PACK_DISK_FULL);
        return -1;
    }
    if (tp_replace_file(tmp, b->o->out_path) != 0) {
        remove(tmp);
        snprintf(b->pr->err, sizeof b->pr->err, "Couldn't replace %s. Close the game, then build again.",
                 b->o->out_path);
        return -1;
    }
    b->pr->textures = b->nentries;
    b->pr->bytes = b->offset + (uint64_t)b->nentries * sizeof(GdlTexPackEntry);
    return 0;
}

/* A smaller pack from a bigger one: each texture's levels from the one
 * that size down, as they are. The Switch's 2x pack comes from the PC's 4x
 * in seconds, with no upscaling. */
static int derive(Build *b, const char *from)
{
    GdlTexPack *src = gdl_texpack_open(from);
    const GdlTexPackHeader *sh = NULL;
    char tmp[1100];
    unsigned char *buf = NULL;
    size_t cap = 0;
    uint32_t i;
    int drop = 0, r = 0;

    if (src) {
        sh = gdl_texpack_header(src);
        while (drop < 8 && (uint32_t)b->o->scale << drop < sh->scale)
            drop++;
    }
    if (!src || gdl_texpack_left_out(src) || (uint32_t)b->o->scale << drop != sh->scale) {
        /* A smaller pack from what is left of it would lack textures too. */
        snprintf(b->pr->err, sizeof b->pr->err, "%s is damaged or isn't a pack. Build it again, then this one.", from);
        gdl_texpack_close(src);
        return -1;
    }
    if (open_pack(b, tmp, sizeof tmp) != 0) {
        gdl_texpack_close(src);
        return -1;
    }
    b->entries = (GdlTexPackEntry *)calloc(sh->count + 1, sizeof(GdlTexPackEntry));
    if (!b->entries)
        r = -1;
    b->pr->stage = TP_PACKING;
    b->pr->total = (int)sh->count;
    for (i = 0; i < sh->count && b->entries && !b->pr->cancel; i++) {
        const GdlTexPackEntry *e = gdl_texpack_entry_at(src, i);
        GdlTexPackEntry ne;
        uint32_t skip = 0;
        int l, w, h;
        if (!e || e->format != GDL_TEXPACK_BC7 || e->levels <= drop)
            continue;
        if (e->size > cap) {
            unsigned char *nb = (unsigned char *)realloc(buf, e->size);
            if (!nb) {
                r = -1;
                break;
            }
            buf = nb;
            cap = e->size;
        }
        if (gdl_texpack_read(src, e, buf) != 0) {
            snprintf(b->pr->err, sizeof b->pr->err, "Couldn't read all of %s. Build it again, then this one.", from);
            r = -1;
            break;
        }
        w = e->width;
        h = e->height;
        for (l = 0; l < drop; l++) {
            skip += gdl_texpack_level_size(GDL_TEXPACK_BC7, w, h);
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
        }
        if (e->size <= skip) /* cut short, in a damaged pack: the game shows its own there */
            continue;
        ne = *e;
        ne.width = (uint16_t)w;
        ne.height = (uint16_t)h;
        ne.levels = (uint8_t)(e->levels - drop);
        ne.size = e->size - skip;
        if (write_entry(b, &ne, buf + skip) != 0) {
            b->failed = 1;
            break;
        }
        b->pr->done = (int)i + 1;
    }
    free(buf);
    {
        /* The smaller pack keeps the bigger one's style. */
        uint32_t flags = sh->flags;
        gdl_texpack_close(src);
        if (r != 0 && !b->pr->err[0])
            snprintf(b->pr->err, sizeof b->pr->err, "Out of memory. Close other programs, then build again.");
        return close_pack(b, tmp, r == 0, b->o->scale, flags);
    }
}

/* ---- for the review screen (texpack_review.c) ---- */

int tp_write_prep(const char *dir, uint64_t key, const unsigned char *rgba, int w, int h, int opaque)
{
    char path[1100];
    unsigned char *copy = (unsigned char *)malloc((size_t)w * h * 4), *p;
    int ok = copy != NULL, s;

    if (!copy)
        return -1;
    memcpy(copy, rgba, (size_t)w * h * 4);
    bleed(copy, w, h);
    for (s = 0; s < 2 && ok; s++) {
        if (s && opaque)
            break;
        snprintf(path, sizeof path, "%s/%s", dir, s ? "a" : "rgb");
        tp_mkdirs(path);
        snprintf(path, sizeof path, "%s/%s/%016llx.png", dir, s ? "a" : "rgb", (unsigned long long)key);
        p = padded(copy, w, h, !s && opaque, s, PAD);
        ok = p && write_png(path, w + 2 * PAD, h + 2 * PAD, p);
        free(p);
    }
    free(copy);
    return ok ? 0 : -1;
}

int tp_upscale_dir(const char *upscaler_dir, const char *model, const char *in, const char *out,
                   const char *log, volatile int *cancel)
{
    char exe[1024], src[1100], dst[1100];
    int s, code;

    snprintf(exe, sizeof exe, "%s", tp_upscaler_exe(upscaler_dir));
    if (!exe[0] || !tp_has_model(upscaler_dir, model))
        return -1;
    for (s = 0; s < 2; s++) {
        const char *argv[] = {exe, "-i", src, "-o", dst, "-n", model, "-s", "4", "-f", "png", NULL};
        snprintf(src, sizeof src, "%s/%s", in, s ? "a" : "rgb");
        snprintf(dst, sizeof dst, "%s/%s", out, s ? "a" : "rgb");
        if (!count_files(src))
            continue;
        tp_mkdirs(dst);
        code = run(argv, upscaler_dir, log, cancel, NULL, NULL);
        if (cancel && *cancel)
            return 1;
        if (code != 0)
            return -1;
    }
    return 0;
}

unsigned char *tp_load_upscaled(const char *dir, uint64_t key, int w, int h, int opaque)
{
    char path[1100];
    int iw, ih, n, x, y, W = w * UP, H = h * UP, sw = (w + 2 * PAD) * UP;
    unsigned char *rgb, *a = NULL, *px;

    snprintf(path, sizeof path, "%s/rgb/%016llx.png", dir, (unsigned long long)key);
    rgb = stbi_load(path, &iw, &ih, &n, 3);
    if (!rgb || iw != sw || ih != (h + 2 * PAD) * UP) {
        stbi_image_free(rgb);
        return NULL;
    }
    if (!opaque) {
        snprintf(path, sizeof path, "%s/a/%016llx.png", dir, (unsigned long long)key);
        a = stbi_load(path, &iw, &ih, &n, 3);
        if (!a || iw != sw) {
            stbi_image_free(rgb);
            stbi_image_free(a);
            return NULL;
        }
    }
    px = (unsigned char *)malloc((size_t)W * H * 4);
    for (y = 0; px && y < H; y++)
        for (x = 0; x < W; x++) {
            size_t s = ((size_t)(y + PAD * UP) * sw + x + PAD * UP) * 3;
            unsigned char *d = px + ((size_t)y * W + x) * 4;
            d[0] = rgb[s];
            d[1] = rgb[s + 1];
            d[2] = rgb[s + 2];
            d[3] = opaque ? 255 : a[s];
        }
    stbi_image_free(rgb);
    stbi_image_free(a);
    return px;
}

typedef struct {
    Build *b;
    int m, c, r;
} UpJob;

static int SDLCALL up_thread(void *u)
{
    UpJob *j = (UpJob *)u;
    j->r = upscale_chunk(j->b, j->m, j->c);
    return 0;
}

int tp_build(const TpBuildOpts *o, TpProgress *pr)
{
    Build b;
    int m, c, r = 0, found;
    char dir[1100], tmp[1100];

    memset(&b, 0, sizeof b);
    b.o = o;
    b.pr = pr;
    pr->err[0] = 0;
    pr->stage = TP_READING;
    pr->done = pr->total = 0;
    if (o->from_pack && o->from_pack[0]) {
        r = derive(&b, o->from_pack);
        free(b.entries);
        if (r < 0 && !pr->err[0])
            snprintf(pr->err, sizeof pr->err, "%s isn't a pack this one can be made from.", o->from_pack);
        pr->stage = TP_DONE;
        pr->result = r;
        pr->finished = 1;
        return r;
    }
    model_index(&b, o->model);
    load_choices(&b);
    snprintf(dir, sizeof dir, "%s/prep", o->work_dir);
    tp_dir_delete(dir);
    snprintf(dir, sizeof dir, "%s/up", o->work_dir);
    tp_dir_delete(dir);
    tp_mkdirs(o->work_dir);
    if (!tp_upscaler_exe(o->upscaler_dir)[0]) {
        snprintf(pr->err, sizeof pr->err, "The upscaler isn't in %s. Get it first.", o->upscaler_dir);
        r = -1;
    } else if (tp_install_models(o->upscaler_dir) != 0) {
        /* An upscaler fetched by an older launcher lacks the ones it carries. */
        snprintf(pr->err, sizeof pr->err, "Couldn't write the upscaler's models to %s.", o->upscaler_dir);
        r = -1;
    }
    for (m = 0; r == 0 && m < b.nmodels; m++)
        if (!tp_has_model(o->upscaler_dir, b.models[m])) {
            /* Gone from the folder: fetched again (the release zip for its
             * models, UltraSharp by itself), then looked for once more. */
            char ferr[256];
            if (tp_fetch_upscaler(o->upscaler_dir, &pr->cancel, ferr, sizeof ferr) == 0 &&
                tp_has_model(o->upscaler_dir, b.models[m]))
                continue;
            snprintf(pr->err, sizeof pr->err, "The upscaler has no model called %s.", b.models[m]);
            r = -1;
        }
    if (r == 0) {
        found = tp_disc_walk(o->disc_dir, on_texture, &b);
        /* The last chunk of each model, not full, has its sheets still to write. */
        for (m = 0; found >= 0 && !pr->cancel && !b.prep_failed && m < b.nmodels; m++)
            if (b.count[m] % CHUNK && !write_sheets(&b, m, (b.count[m] - 1) / CHUNK))
                b.prep_failed = 1;
        if (pr->cancel) {
            r = 1;
        } else if (found < 0) {
            snprintf(pr->err, sizeof pr->err, "No game textures in %s: is it the US Xbox disc?", o->disc_dir);
            r = -1;
        } else if (b.prep_failed) {
            snprintf(pr->err, sizeof pr->err,
                     "Couldn't write to %s: is the disk full? Free some space, then build again.", o->work_dir);
            r = -1;
        }
    }
    if (r == 0) {
        b.todo = (int *)malloc(sizeof(int) * (size_t)(b.ntex + 1));
        b.entries = (GdlTexPackEntry *)calloc((size_t)b.ntex + 1, sizeof(GdlTexPackEntry));
        bc7enc_compress_block_init();
        bc7enc_compress_block_params_init(&b.bp);
        pr->total = b.ntex;
        pr->done = 0;
        if (!b.todo || !b.entries || open_pack(&b, tmp, sizeof tmp) != 0) {
            if (!pr->err[0])
                snprintf(pr->err, sizeof pr->err, "Out of memory. Close other programs, then build again.");
            r = -1;
        } else {
            /* Chunk k+1 upscales on the GPU while chunk k is cut up and
             * packed on the cores: the disk holds two chunks at most. */
            int jm[64 * 8], jc[64 * 8], nj = 0, k, cores = SDL_GetCPUCount();
            UpJob up;
            for (m = 0; m < b.nmodels; m++)
                for (c = 0; c * CHUNK < b.count[m] && nj < 64 * 8; c++) {
                    jm[nj] = m;
                    jc[nj++] = c;
                }
            for (k = 0; r == 0 && k <= nj; k++) {
                SDL_Thread *th = NULL;
                if (k < nj) {
                    up.b = &b;
                    up.m = jm[k];
                    up.c = jc[k];
                    up.r = 0;
                    b.up_n = b.count[jm[k]] - jc[k] * CHUNK < CHUNK ? b.count[jm[k]] - jc[k] * CHUNK : CHUNK;
                    b.up_part = 0;
                    pr->stage = TP_UPSCALING;
                    th = SDL_CreateThread(up_thread, "upscale", &up);
                    if (!th)
                        up_thread(&up);
                }
                if (k > 0) {
                    /* A core stays free for the upscaler's own PNG work. */
                    pack_chunk(&b, jm[k - 1], jc[k - 1], k < nj && cores > 2 ? cores - 1 : cores);
                    if (b.failed || pr->cancel)
                        b.stop = 1;
                    snprintf(dir, sizeof dir, "%s/up/%s/%d", o->work_dir, b.models[jm[k - 1]], jc[k - 1]);
                    tp_dir_delete(dir);
                    snprintf(dir, sizeof dir, "%s/prep/%s/%d", o->work_dir, b.models[jm[k - 1]], jc[k - 1]);
                    tp_dir_delete(dir);
                }
                if (th)
                    SDL_WaitThread(th, NULL);
                if (b.failed)
                    r = -1;
                else if (pr->cancel)
                    r = 1;
                else if (k < nj)
                    r = up.r;
                if (k < nj) {
                    b.up_done += b.up_n;
                    b.up_part = 0;
                    pr->stage = TP_PACKING;
                }
            }
            r = close_pack(&b, tmp, r == 0, o->scale,
                           (uint32_t)(o->style > 0 && o->style < tp_nstyles ? o->style : 0)) != 0 && r == 0
                    ? -1
                    : r;
        }
    }
    snprintf(dir, sizeof dir, "%s/prep", o->work_dir);
    tp_dir_delete(dir);
    snprintf(dir, sizeof dir, "%s/up", o->work_dir);
    tp_dir_delete(dir);
    for (m = 0; m < b.ntex; m++)
        free(b.tex[m].px);
    free(b.tex);
    free(b.ch);
    free(b.entries);
    free(b.todo);
    pr->stage = TP_DONE;
    pr->result = r;
    pr->finished = 1;
    return r;
}
