/* The HD texture pack builder (launcher/texpack_build.c, docs/hd-textures.md)
 * when things go wrong: a full disk, pictures the upscaler left unfinished, a
 * damaged pack to take the Switch's from. A build must end with a whole pack
 * or with a message and the pack from before, never with a pack that quietly
 * lacks textures.
 *
 *     test_texpack_whole DIR
 *
 * No disc, graphics card or download: tp_disc_walk here gives made-up
 * textures, and a copy of this program stands in for the upscaler (run as
 * "<upscaler> -i <in> -o <out> ...", as the builder runs it). FAKE_UP says
 * how that one behaves. */
#include "gdl_texpack.h"
#include "texpack_build.h"
#include "texpack_disc.h"
#include "third_party/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "third_party/stb_image_write.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#undef small /* rpcndr.h has it as char */
#else
#include <dirent.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#endif

static int failures;
#define CHECK(c, what)                                                                       \
    do {                                                                                     \
        if (!(c)) {                                                                          \
            fprintf(stderr, "%s:%d: CHECK failed: %s (%s)\n", __FILE__, __LINE__, #c, what); \
            failures++;                                                                      \
        }                                                                                    \
    } while (0)

/* ---- the upscaler's stand-in ---- */

static void set_env(const char *name, const char *value)
{
#ifdef _WIN32
    char buf[1400];
    snprintf(buf, sizeof buf, "%s=%s", name, value);
    _putenv(buf);
#else
    setenv(name, value, 1);
#endif
}

static long size_of(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n = -1;

    if (f) {
        fseek(f, 0, SEEK_END);
        n = ftell(f);
        fclose(f);
    }
    return n;
}

static void write_bytes(const char *path, const void *p, size_t n)
{
    FILE *f = fopen(path, "wb");

    if (!f || fwrite(p, 1, n, f) != n || fclose(f) != 0) {
        fprintf(stderr, "can't write %s\n", path);
        exit(2);
    }
}

static void *read_bytes(const char *path, size_t *n)
{
    long size = size_of(path);
    char *p = (char *)malloc(size > 0 ? (size_t)size : 1);
    FILE *f = fopen(path, "rb");

    *n = f && p ? fread(p, 1, size > 0 ? (size_t)size : 0, f) : 0;
    if (f)
        fclose(f);
    return p;
}

static void upscale_one(const char *in, const char *out, int cut)
{
    int w, h, n, x, y;
    unsigned char *s = stbi_load(in, &w, &h, &n, 3), *d;

    if (!s)
        return; /* the real one says so in its log, and goes on */
    d = (unsigned char *)malloc((size_t)w * 4 * h * 4 * 3);
    for (y = 0; y < h * 4; y++)
        for (x = 0; x < w * 4; x++)
            memcpy(d + ((size_t)y * w * 4 + x) * 3, s + ((size_t)(y / 4) * w + x / 4) * 3, 3);
    stbi_write_png(out, w * 4, h * 4, 3, d, w * 4 * 3);
    if (cut) { /* what a full disk leaves */
        size_t size;
        void *p = read_bytes(out, &size);
        write_bytes(out, p, size / 2);
        free(p);
    }
    free(d);
    stbi_image_free(s);
}

static int fake_upscaler(const char *in, const char *out)
{
    const char *how = getenv("FAKE_UP"), *mark = getenv("FAKE_UP_MARK");
    int cut = how && !strcmp(how, "cut"), n = 0;
    char a[1100], b[1100];

    if (how && !strcmp(how, "cut-once") && size_of(mark) < 0) {
        write_bytes(mark, "1", 1);
        cut = 1;
    }
#ifdef _WIN32
    {
        WIN32_FIND_DATAA fd;
        HANDLE h;
        snprintf(a, sizeof a, "%s\\*.png", in);
        h = FindFirstFileA(a, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                snprintf(a, sizeof a, "%s\\%s", in, fd.cFileName);
                snprintf(b, sizeof b, "%s\\%s", out, fd.cFileName);
                upscale_one(a, b, cut && n++ % 2 == 0);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
    }
#else
    {
        DIR *d = opendir(in);
        struct dirent *e;
        while (d && (e = readdir(d)) != NULL)
            if (strstr(e->d_name, ".png")) {
                snprintf(a, sizeof a, "%s/%s", in, e->d_name);
                snprintf(b, sizeof b, "%s/%s", out, e->d_name);
                upscale_one(a, b, cut && n++ % 2 == 0);
            }
        if (d)
            closedir(d);
    }
#endif
    return 0;
}

/* ---- the made-up disc ---- */

static const struct {
    int w, h, see_through;
} texs[] = {{64, 64, 0}, {16, 32, 1}, {128, 64, 0}, {96, 96, 1}, {256, 128, 0}, {8, 8, 0}};
#define NTEX ((int)(sizeof texs / sizeof texs[0]))

static uint64_t keys[NTEX];

int tp_disc_walk(const char *disc, TpDiscFn fn, void *u)
{
    int i, k;

    (void)disc;
    for (i = 0; i < NTEX; i++) {
        int n = texs[i].w * texs[i].h;
        unsigned char *px = (unsigned char *)malloc((size_t)n * 4);
        uint32_t r = 12345u + (uint32_t)i;
        for (k = 0; k < n; k++) {
            r = r * 1103515245u + 12345u;
            px[k * 4] = (unsigned char)(r >> 16);
            px[k * 4 + 1] = (unsigned char)(r >> 20);
            px[k * 4 + 2] = (unsigned char)(r >> 24);
            px[k * 4 + 3] = texs[i].see_through && k % 7 == 0 ? 40 : 255;
        }
        keys[i] = gdl_texpack_key(px, texs[i].w, texs[i].h);
        k = fn(u, keys[i], texs[i].w, texs[i].h, px, "LEVELS/levelX");
        free(px);
        if (k)
            break;
    }
    return NTEX;
}

/* ---- the builds ---- */

static char root[700], up_dir[800], work[800], pack[800], small[800];

static int build(const char *from, const char *out, int scale, TpProgress *pr)
{
    TpBuildOpts o;

    memset(&o, 0, sizeof o);
    memset(pr, 0, sizeof *pr);
    o.disc_dir = root;
    o.out_path = out;
    o.work_dir = work;
    o.upscaler_dir = up_dir;
    o.model = "realesr-animevideov3";
    o.scale = scale;
    o.from_pack = from;
    return tp_build(&o, pr);
}

/* The textures of the made-up disc in the pack at path that can be read. */
static int whole(const char *path, int scale)
{
    GdlTexPack *p = gdl_texpack_open(path);
    int i, n = 0;

    for (i = 0; p && i < NTEX; i++) {
        const GdlTexPackEntry *e = gdl_texpack_find(p, keys[i]);
        void *b = e ? malloc(e->size) : NULL;
        if (b && e->width == texs[i].w * scale && e->height == texs[i].h * scale && gdl_texpack_read(p, e, b) == 0)
            n++;
        free(b);
    }
    gdl_texpack_close(p);
    return n;
}

static int no_tmp(const char *path)
{
    char t[900];

    snprintf(t, sizeof t, "%s.tmp", path);
    return size_of(t) < 0;
}

static void test_builds(void)
{
    TpProgress pr;
    size_t n;
    char *before, *now;
    size_t n2;

    set_env("FAKE_UP", "ok");
    CHECK(build(NULL, pack, 4, &pr) == 0, pr.err);
    CHECK(pr.textures == NTEX && whole(pack, 4) == NTEX, "every texture is in the pack");
    CHECK(no_tmp(pack), "nothing half-made is left");
    before = (char *)read_bytes(pack, &n);

    /* Pictures cut short once (the disk was full for a moment): made again. */
    set_env("FAKE_UP", "cut-once");
    CHECK(build(NULL, pack, 4, &pr) == 0, pr.err);
    CHECK(pr.textures == NTEX && whole(pack, 4) == NTEX, "pictures cut short are made again");

    /* Always cut short: a message, and the pack from before. */
    write_bytes(pack, before, n);
    set_env("FAKE_UP", "cut");
    CHECK(build(NULL, pack, 4, &pr) == -1, "a pack without some of its textures isn't finished");
    CHECK(strstr(pr.err, "ree some space") != NULL, pr.err);
    now = (char *)read_bytes(pack, &n2);
    CHECK(n2 == n && !memcmp(now, before, n), "the pack from before is still there");
    CHECK(no_tmp(pack), "nothing half-made is left");
    free(now);
    set_env("FAKE_UP", "ok");

#ifndef _WIN32
    /* The disk full (files can't grow past a size here): the upscaler's
     * input, then the pack itself. */
    {
        static const long at[] = {30000, 200000};
        struct rlimit was, lim;
        int i;
        signal(SIGXFSZ, SIG_IGN);
        getrlimit(RLIMIT_FSIZE, &was);
        for (i = 0; i < 2; i++) {
            lim = was;
            lim.rlim_cur = (rlim_t)at[i];
            setrlimit(RLIMIT_FSIZE, &lim);
            CHECK(build(NULL, pack, 4, &pr) == -1, "a build with the disk full");
            setrlimit(RLIMIT_FSIZE, &was);
            CHECK(strstr(pr.err, "ree some space") != NULL, pr.err);
            now = (char *)read_bytes(pack, &n2);
            CHECK(n2 == n && !memcmp(now, before, n), "the pack from before is still there");
            CHECK(no_tmp(pack), "nothing half-made is left");
            free(now);
        }
    }
#endif
    free(before);
}

static void test_smaller(void)
{
    TpProgress pr;
    GdlTexPackHeader h;
    uint64_t bytes;
    size_t n;
    char *p = (char *)read_bytes(pack, &n), *q = (char *)malloc(n), bad[900];
    int count, scale;

    snprintf(bad, sizeof bad, "%s/bad.gtp", root);
    CHECK(build(pack, small, 2, &pr) == 0, pr.err);
    CHECK(pr.textures == NTEX && whole(small, 2) == NTEX, "the Switch's pack from the PC's");
    CHECK(tp_pack_info(small, &count, &scale, &bytes) == 0 && count == NTEX && scale == 2, "its header");

    /* From a damaged one: a message that says what to do, and the Switch's
     * pack from before still there. */
#define FROM_BAD(what)                                                           \
    do {                                                                         \
        CHECK(build(bad, small, 2, &pr) == -1, what);                            \
        CHECK(strstr(pr.err, "uild it again") != NULL, pr.err);                  \
        CHECK(whole(small, 2) == NTEX && no_tmp(small), what);                   \
    } while (0)
    memcpy(&h, p, sizeof h);
    write_bytes(bad, p, n - 40);
    CHECK(tp_pack_info(bad, &count, &scale, &bytes) == -1, "a pack cut short isn't built");
    CHECK(tp_pack_style(bad) == -1, "a pack cut short isn't built");
    FROM_BAD("a pack cut short");
    memcpy(q, p, n);
    q[h.index_offset + 20] ^= 0x55; /* the first entry's offset */
    q[h.index_offset + 10] ^= 0x7F; /* and its height */
    write_bytes(bad, q, n);
    FROM_BAD("one bad entry");
    memcpy(q, p, n);
    h.scale = 0xFFFFFFFFu;
    memcpy(q, &h, sizeof h);
    write_bytes(bad, q, n);
    FROM_BAD("a scale of four billion");
    remove(bad);
    free(p);
    free(q);
}

static void test_copy(void)
{
    char to[900], part[910];

    snprintf(to, sizeof to, "%s/card.gtp", root);
    snprintf(part, sizeof part, "%s.part", to);
    remove(to);
    CHECK(tp_copy_file(pack, to) == 0 && whole(to, 4) == NTEX && size_of(part) < 0, "the pack to the card");
    CHECK(tp_copy_file(small, to) == 0 && whole(to, 2) == NTEX && size_of(part) < 0, "over the one there");
#ifndef _WIN32
    {
        struct rlimit was, lim;
        getrlimit(RLIMIT_FSIZE, &was);
        lim = was;
        lim.rlim_cur = 100000;
        setrlimit(RLIMIT_FSIZE, &lim);
        CHECK(tp_copy_file(pack, to) == -1, "a full card");
        setrlimit(RLIMIT_FSIZE, &was);
        CHECK(whole(to, 2) == NTEX && size_of(part) < 0, "a full card keeps the pack it has");
    }
#endif
    CHECK(tp_copy_file("/nowhere/at/all", to) == -1 && whole(to, 2) == NTEX, "nothing to copy");
}

int main(int argc, char **argv)
{
    char exe[1000], mark[900], model[1000];
    size_t n;
    void *p;
    int i;

    if (argc > 4 && !strcmp(argv[1], "-i"))
        return fake_upscaler(argv[2], argv[4]);
    SDL_SetMainReady();
    snprintf(root, sizeof root, "%s", argc > 1 ? argv[1] : "test_texpack_whole_data");
    tp_dir_delete(root);
    snprintf(up_dir, sizeof up_dir, "%s/upscaler", root);
    snprintf(work, sizeof work, "%s/work", root);
    snprintf(pack, sizeof pack, "%s/hd-textures.gtp", root);
    snprintf(small, sizeof small, "%s/switch.gtp", root);
    snprintf(mark, sizeof mark, "%s/cut-once", root);
    set_env("FAKE_UP_MARK", mark);
    snprintf(exe, sizeof exe, "%s/models", up_dir);
    tp_mkdirs(exe);
#ifdef _WIN32
    snprintf(exe, sizeof exe, "%s/realesrgan-ncnn-vulkan.exe", up_dir);
#else
    snprintf(exe, sizeof exe, "%s/realesrgan-ncnn-vulkan", up_dir);
#endif
    p = read_bytes(argv[0], &n);
    write_bytes(exe, p, n);
    free(p);
#ifndef _WIN32
    chmod(exe, 0755);
#endif
    for (i = 0; i < 2; i++) {
        snprintf(model, sizeof model, "%s/models/realesr-animevideov3-x4.%s", up_dir, i ? "bin" : "param");
        write_bytes(model, "made up", 7);
    }
    test_builds();
    test_smaller();
    test_copy();
    tp_dir_delete(root);
    if (failures) {
        fprintf(stderr, "test_texpack_whole: %d failures\n", failures);
        return 1;
    }
    printf("test_texpack_whole: ok\n");
    return 0;
}
