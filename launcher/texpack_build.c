/* Building an HD texture pack (texpack_build.h, docs/hd-textures.md).
 *
 *   1. Read every texture from the disc (src/texpack/texpack_disc.c) and
 *      write each to <work>/prep/<model>/<chunk>/ as a PNG: its colours bled
 *      into the see-through parts, so the upscaler never pulls junk into an
 *      edge, and a 4-pixel border around it (wrapped for solid textures,
 *      which tile, clamped for see-through ones). Alpha goes in a second,
 *      grey PNG.
 *   2. For each chunk of 1,024: upscale it 4x with realesrgan-ncnn-vulkan
 *      into <work>/up/, then crop the border off, put the alpha back, scale
 *      to 2x for a 2x pack, make the mips and compress them to BC7 on every
 *      core, and delete the chunk's images. The disk holds one chunk at a
 *      time.
 *   3. Sort the index and put the pack in place.
 *
 * A smaller pack can also be cut from a bigger one (derive): the Switch's
 * 2x from the PC's 4x, by taking each texture's levels from the second.
 *
 * Everything written comes from the player's own disc and stays on their
 * PC. */
#include "texpack_build.h"

#include "gdl_texpack.h"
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

const TpModel tp_models[] = {
    {"ultrasharp-4x", "4x-UltraSharp: sharp, keeps the grain", "UltraSharp"},
    {"realesrgan-x4plus", "Real-ESRGAN: cleaner, a little soft", "Real-ESRGAN"},
    {"realesrgan-x4plus-anime", "Real-ESRGAN anime: flat, clean lines", "ESRGAN anime"},
    {"realesr-animevideov3", "AnimeVideo v3: quick, soft", "AnimeVideo v3"},
};
const int tp_nmodels = (int)(sizeof tp_models / sizeof tp_models[0]);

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
    FILE *f = fopen(path, "rb");
    int ok;

    if (!f)
        return -1;
    ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, GDL_TEXPACK_MAGIC, 8) &&
         h.version == GDL_TEXPACK_VERSION;
#ifdef _WIN32
    _fseeki64(f, 0, SEEK_END);
    *bytes = (uint64_t)_ftelli64(f);
#else
    fseeko(f, 0, SEEK_END);
    *bytes = (uint64_t)ftello(f);
#endif
    fclose(f);
    if (!ok)
        return -1;
    *count = (int)h.count;
    *scale = (int)h.scale;
    return 0;
}

int tp_replace_file(const char *tmp, const char *path)
{
#ifdef _WIN32
    return MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
#else
    return rename(tmp, path);
#endif
}

int tp_copy_file(const char *from, const char *to)
{
#ifdef _WIN32
    return CopyFileA(from, to, FALSE) ? 0 : -1;
#else
    FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
    char buf[1 << 16];
    size_t n;
    int ok = in && out;
    while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0)
        ok = fwrite(buf, 1, n, out) == n;
    if (in)
        fclose(in);
    if (out && fclose(out) != 0)
        ok = 0;
    return ok ? 0 : -1;
#endif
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
    (void)n;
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
    if (!tp_upscaler_exe(dir)[0]) {
        const char *a[] = {curl, "-sSfL", "--retry", "3", "-o", zip, ESRGAN_ZIP, NULL};
#ifdef _WIN32
        const char *x[] = {"tar.exe", "-xf", zip, "-C", dir, NULL};
#elif defined(__APPLE__)
        const char *x[] = {"/usr/bin/ditto", "-x", "-k", zip, dir, NULL};
#else
        const char *x[] = {"unzip", "-o", "-q", zip, "-d", dir, NULL};
#endif
        if (run(a, dir, log, cancel, NULL, NULL) != 0) {
            snprintf(err, (size_t)errsz, "The upscaler didn't download. Check the internet connection, then try again.");
            return -1;
        }
        if (run(x, dir, log, cancel, NULL, NULL) != 0 || !tp_upscaler_exe(dir)[0]) {
#ifdef _WIN32
            snprintf(err, (size_t)errsz, "The upscaler downloaded but didn't unpack (tar.exe needs Windows 10 or later).");
#elif defined(__APPLE__)
            snprintf(err, (size_t)errsz, "The upscaler downloaded but didn't unpack.");
#else
            snprintf(err, (size_t)errsz, "The upscaler downloaded but didn't unpack (it needs unzip).");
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
            const char *a[] = {curl, "-sSfL", "--retry", "3", "-o", dst, url, NULL};
            if (run(a, dir, log, cancel, NULL, NULL) != 0) {
                remove(dst);
                snprintf(err, (size_t)errsz, "The 4x-UltraSharp model didn't download. Check the internet connection.");
                return -1;
            }
        }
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

/* The padded image: channel c (0-2 RGB as RGB, 3 alpha as grey RGB). */
static unsigned char *padded(const unsigned char *px, int w, int h, int wrap, int alpha)
{
    int pw = w + 2 * PAD, ph = h + 2 * PAD, x, y;
    unsigned char *o = (unsigned char *)malloc((size_t)pw * ph * 3);

    if (!o)
        return NULL;
    for (y = 0; y < ph; y++)
        for (x = 0; x < pw; x++) {
            int sx = x - PAD, sy = y - PAD;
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
    int chunk;
} Tex;

struct Choice {
    char what[64];
    int is_key;
    uint64_t key;
    int model;
};

typedef struct {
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
    /* upscaling */
    const char *watch_dir;
    int watch_base;
    /* packing: the chunk's textures, taken by the workers in turn */
    int *todo;
    int ntodo;
    SDL_atomic_t next;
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
        if (!strcmp(b->ch[i].what, what)) {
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

/* The shipped picks (choices_base), then the file's lines over them. */
static void load_choices(Build *b)
{
    FILE *f;
    char line[256];
    const char *p = b->o->choices_base;

    while (p && *p) {
        size_t n = strcspn(p, "\n");
        snprintf(line, sizeof line, "%.*s", (int)(n < sizeof line - 1 ? n : sizeof line - 1), p);
        add_choice(b, line);
        p += n;
        if (*p)
            p++;
    }
    if (!b->o->choices || !(f = fopen(b->o->choices, "r")))
        return;
    while (fgets(line, sizeof line, f))
        add_choice(b, line);
    fclose(f);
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

/* <work>/<kind>/<model>/<chunk>/<sub>[/<key>.png] */
static void work_path(Build *b, char *out, size_t n, const char *kind, int model, int chunk, const char *sub,
                      uint64_t key)
{
    if (key)
        snprintf(out, n, "%s/%s/%s/%d/%s/%016llx.png", b->o->work_dir, kind, b->models[model], chunk, sub,
                 (unsigned long long)key);
    else
        snprintf(out, n, "%s/%s/%s/%d/%s", b->o->work_dir, kind, b->models[model], chunk, sub);
}

static int write_prep(Build *b, const Tex *t, unsigned char *px, int alpha)
{
    char path[1024];
    unsigned char *p = padded(px, t->w, t->h, !alpha && t->opaque, alpha);
    int ok;

    work_path(b, path, sizeof path, "prep", t->model, t->chunk, alpha ? "a" : "rgb", 0);
    tp_mkdirs(path);
    work_path(b, path, sizeof path, "prep", t->model, t->chunk, alpha ? "a" : "rgb", t->key);
    ok = p && stbi_write_png(path, t->w + 2 * PAD, t->h + 2 * PAD, 3, p, (t->w + 2 * PAD) * 3);
    free(p);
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
    t->key = key;
    t->w = (uint16_t)w;
    t->h = (uint16_t)h;
    t->opaque = (uint8_t)opaque;
    t->model = (uint8_t)m;
    t->chunk = b->count[m]++ / CHUNK;
    b->pr->done = b->ntex;
    copy = (unsigned char *)malloc((size_t)w * h * 4);
    if (!copy)
        return 1;
    memcpy(copy, rgba, (size_t)w * h * 4);
    bleed(copy, w, h);
    if (!write_prep(b, t, copy, 0) || (!opaque && !write_prep(b, t, copy, 1)))
        b->prep_failed = 1;
    free(copy);
    return b->prep_failed;
}

static void up_tick(void *u)
{
    Build *b = (Build *)u;
    int n = count_files(b->watch_dir);
    /* Upscaled images count half a texture until they're packed. */
    b->pr->done = b->watch_base + n / 2;
}

/* Upscales one chunk: prep/<model>/<chunk> to up/<model>/<chunk>. */
static int upscale_chunk(Build *b, int m, int c)
{
    const char *exe = tp_upscaler_exe(b->o->upscaler_dir);
    char exe_copy[1024], log[1024];
    int s;

    snprintf(exe_copy, sizeof exe_copy, "%s", exe);
    snprintf(log, sizeof log, "%s/upscaler.log", b->o->work_dir);
    for (s = 0; s < 2; s++) {
        const char *sub = s ? "a" : "rgb";
        char in[1024], out[1024];
        int code;
        const char *argv[] = {exe_copy, "-i", in, "-o", out, "-n", b->models[m], "-s", "4", "-f", "png", NULL};
        work_path(b, in, sizeof in, "prep", m, c, sub, 0);
        work_path(b, out, sizeof out, "up", m, c, sub, 0);
        if (!count_files(in))
            continue;
        tp_mkdirs(out);
        b->watch_dir = out;
        b->watch_base = b->packed;
        code = run(argv, b->o->upscaler_dir, log, &b->pr->cancel, s ? NULL : up_tick, b);
        if (b->pr->cancel)
            return 1;
        if (code != 0) {
            snprintf(b->pr->err, sizeof b->pr->err,
                     "The upscaler stopped with code %d. It needs a graphics card with Vulkan; its log is %s.",
                     code, log);
            return -1;
        }
    }
    return 0;
}

static unsigned char *load_up(Build *b, const Tex *t, const char *sub, int *ok)
{
    char path[1024];
    int w, h, n;
    unsigned char *px;

    work_path(b, path, sizeof path, "up", t->model, t->chunk, sub, t->key);
    px = stbi_load(path, &w, &h, &n, 3);
    *ok = px && w == (t->w + 2 * PAD) * UP && h == (t->h + 2 * PAD) * UP;
    return px;
}

/* One texture: the pack's levels, BC7, in a new buffer. */
static unsigned char *pack_one(Build *b, const Tex *t, GdlTexPackEntry *e)
{
    int ok, ok_a = 1, W = t->w * UP, H = t->h * UP, x, y, scale = b->o->scale, levels, l, w, h;
    unsigned char *rgb = load_up(b, t, "rgb", &ok), *a = NULL, *px, *nx, *out, *o;
    uint32_t size = 0;
    int sw = (t->w + 2 * PAD) * UP;

    if (!t->opaque)
        a = load_up(b, t, "a", &ok_a);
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
    w = W;
    h = H;
    nx = (unsigned char *)malloc((size_t)(W / 2 + 1) * (H / 2 + 1) * 4);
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

static int SDLCALL pack_worker(void *u)
{
    Build *b = (Build *)u;
    int i;

    while (!b->pr->cancel && !b->failed && (i = SDL_AtomicAdd(&b->next, 1)) < b->ntodo) {
        GdlTexPackEntry e;
        unsigned char *data;
        memset(&e, 0, sizeof e);
        data = pack_one(b, &b->tex[b->todo[i]], &e);
        SDL_LockMutex(b->lock);
        if (data && write_entry(b, &e, data) != 0)
            b->failed = 1;
        b->packed++;
        b->pr->done = b->packed;
        SDL_UnlockMutex(b->lock);
        free(data);
    }
    return 0;
}

static void pack_chunk(Build *b, int m, int c)
{
    SDL_Thread *th[64];
    int n = SDL_GetCPUCount(), i;

    b->ntodo = 0;
    for (i = 0; i < b->ntex; i++)
        if (b->tex[i].model == m && b->tex[i].chunk == c)
            b->todo[b->ntodo++] = i;
    SDL_AtomicSet(&b->next, 0);
    if (n < 1)
        n = 1;
    if (n > 64)
        n = 64;
    for (i = 0; i < n; i++)
        th[i] = SDL_CreateThread(pack_worker, "texpack", b);
    for (i = 0; i < n; i++)
        if (th[i])
            SDL_WaitThread(th[i], NULL);
        else
            pack_worker(b);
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
    fwrite(&h, sizeof h, 1, b->out);
    b->offset = sizeof h;
    b->lock = SDL_CreateMutex();
    return 0;
}

/* Writes the index and the header, and puts the pack in place. */
static int close_pack(Build *b, const char *tmp, int ok, int scale)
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
                     b->failed ? "Writing the pack failed: is the disk full?" : "No texture came out of the upscaler.");
        return -1;
    }
    qsort(b->entries, (size_t)b->nentries, sizeof(GdlTexPackEntry), cmp_entry);
    memset(&h, 0, sizeof h);
    memcpy(h.magic, GDL_TEXPACK_MAGIC, 8);
    h.version = GDL_TEXPACK_VERSION;
    h.count = (uint32_t)b->nentries;
    h.scale = (uint32_t)scale;
    h.index_offset = b->offset;
    if (fwrite(b->entries, sizeof(GdlTexPackEntry), (size_t)b->nentries, b->out) != (size_t)b->nentries ||
        fseek(b->out, 0, SEEK_SET) != 0 || fwrite(&h, sizeof h, 1, b->out) != 1 || fclose(b->out) != 0) {
        remove(tmp);
        snprintf(b->pr->err, sizeof b->pr->err, "Writing the pack failed: is the disk full?");
        return -1;
    }
#ifdef _WIN32
    if (!MoveFileExA(tmp, b->o->out_path, MOVEFILE_REPLACE_EXISTING)) {
#else
    if (rename(tmp, b->o->out_path) != 0) {
#endif
        remove(tmp);
        snprintf(b->pr->err, sizeof b->pr->err, "Couldn't replace %s: is the game running?", b->o->out_path);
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
    const GdlTexPackHeader *sh;
    char tmp[1100];
    unsigned char *buf = NULL;
    size_t cap = 0;
    uint32_t i;
    int drop = 0, r = 0;

    if (!src)
        return -1;
    sh = gdl_texpack_header(src);
    for (i = (uint32_t)b->o->scale; i < sh->scale; i *= 2)
        drop++;
    if ((uint32_t)b->o->scale << drop != sh->scale || open_pack(b, tmp, sizeof tmp) != 0) {
        gdl_texpack_close(src);
        return -1;
    }
    b->entries = (GdlTexPackEntry *)calloc(sh->count + 1, sizeof(GdlTexPackEntry));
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
            if (!nb)
                break;
            buf = nb;
            cap = e->size;
        }
        if (gdl_texpack_read(src, e, buf) != 0) {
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
    gdl_texpack_close(src);
    return close_pack(b, tmp, r == 0, b->o->scale);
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
        p = padded(copy, w, h, !s && opaque, s);
        ok = p && stbi_write_png(path, w + 2 * PAD, h + 2 * PAD, 3, p, (w + 2 * PAD) * 3);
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
    }
    for (m = 0; r == 0 && m < b.nmodels; m++)
        if (!tp_has_model(o->upscaler_dir, b.models[m])) {
            snprintf(pr->err, sizeof pr->err, "The upscaler has no model called %s.", b.models[m]);
            r = -1;
        }
    if (r == 0) {
        found = tp_disc_walk(o->disc_dir, on_texture, &b);
        if (pr->cancel) {
            r = 1;
        } else if (found < 0) {
            snprintf(pr->err, sizeof pr->err, "No game textures in %s: is the disc extracted there?", o->disc_dir);
            r = -1;
        } else if (b.prep_failed) {
            snprintf(pr->err, sizeof pr->err, "Couldn't write to %s: is the disk full?", o->work_dir);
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
                snprintf(pr->err, sizeof pr->err, "Out of memory.");
            r = -1;
        } else {
            for (m = 0; r == 0 && m < b.nmodels; m++)
                for (c = 0; r == 0 && c * CHUNK < b.count[m]; c++) {
                    pr->stage = TP_UPSCALING;
                    r = upscale_chunk(&b, m, c);
                    if (r == 0) {
                        pr->stage = TP_PACKING;
                        pack_chunk(&b, m, c);
                        if (b.failed)
                            r = -1;
                        else if (pr->cancel)
                            r = 1;
                    }
                    snprintf(dir, sizeof dir, "%s/up/%s/%d", o->work_dir, b.models[m], c);
                    tp_dir_delete(dir);
                    snprintf(dir, sizeof dir, "%s/prep/%s/%d", o->work_dir, b.models[m], c);
                    tp_dir_delete(dir);
                }
            r = close_pack(&b, tmp, r == 0, o->scale) != 0 && r == 0 ? -1 : r;
        }
    }
    snprintf(dir, sizeof dir, "%s/prep", o->work_dir);
    tp_dir_delete(dir);
    snprintf(dir, sizeof dir, "%s/up", o->work_dir);
    tp_dir_delete(dir);
    free(b.tex);
    free(b.ch);
    free(b.entries);
    free(b.todo);
    pr->stage = TP_DONE;
    pr->result = r;
    pr->finished = 1;
    return r;
}
