/* Building an HD texture pack (launcher/texpack_build.c), and the choices
 * file and previews of the review page (launcher/texpack_review.c): which
 * upscaler draws which texture, a pack whose textures are the disc's own
 * pictures made bigger, the Switch's 2x pack out of the PC's, and the pack
 * the player has left alone by a build that fails or is stopped
 * (docs/hd-textures.md).
 *
 *     test_texpack_build <the stand-in upscaler's folder>
 *
 * The disc is made up here, and a stand-in for the upscaler repeats pixels
 * (fake_upscaler.c). Nothing is downloaded. texpack_build.c is built into
 * the test, for its own functions. */
#ifndef _WIN32
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
/* The launcher looks twice a second if the upscaler is done; the stand-in
 * takes a few milliseconds. */
static int look_sooner(unsigned us)
{
    return usleep(us < 2000 ? us : 2000);
}
#define usleep look_sooner

/* A computer without a gigabyte free in one piece, whatever this one has. */
static void *small_realloc(void *p, size_t n)
{
    return n > 0x40000000u ? NULL : realloc(p, n);
}
#define realloc small_realloc
#endif

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../../launcher/texpack_build.c"

#include "../../../launcher/launcher_core.h"
#include "../../../launcher/texpack_review.h"
#include "../../platform/xdk/xapi/tests/check.h"
#include "../../platform/xdk/xapi/tests/testfs.h"
#include "made_up_model.h"

/* bc7enc.h's functions are C99 inline ones, which have no body of their own
 * unless a file asks for it: with it an unoptimized build links too. */
extern void bc7enc_compress_block_params_init(bc7enc_compress_block_params *p);
extern void bc7enc_compress_block_params_init_perceptual_weights(bc7enc_compress_block_params *p);
extern void bc7enc_compress_block_params_init_linear_weights(bc7enc_compress_block_params *p);

/* What the launcher has built in (embed_files.py). */
const unsigned char model_pbrify_span_param[] = "span param";
const size_t model_pbrify_span_param_size = 10;
const unsigned char model_pbrify_span_bin[] = {1, 0, 2, 0, 3};
const size_t model_pbrify_span_bin_size = 5;
const unsigned char hd_choices_shipped[] = {'*', ' ', 'p', 'l', 'a', 'i', 'n', '\n', 'X'}; /* no 0 at its end */
const size_t hd_choices_shipped_size = 8;

const char *lc_root(void)
{
    return test_root;
}

const char *lc_user_dir(void)
{
    return test_root;
}

static char upscaler[1024], disc[GDL_PATH_MAX + 32], work[GDL_PATH_MAX + 32], out[GDL_PATH_MAX + 64];
static char out_tmp[GDL_PATH_MAX + 72], my_choices[GDL_PATH_MAX + 64];

static int there(const char *path)
{
    return gdl_host_is_file(path) || gdl_host_is_dir(path);
}

/* A file's bytes with a 0 after them, or NULL; the caller frees them. */
static char *file_bytes(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long len;

    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (char *)malloc((size_t)len + 1);
    if (!b || fread(b, 1, (size_t)len, f) != (size_t)len)
        exit(1);
    fclose(f);
    b[len] = 0;
    *n = (size_t)len;
    return b;
}

/* A text file's, with the line ends Windows gives them taken off. */
static char *file_text(const char *path)
{
    size_t n = 0;
    char *b = file_bytes(path, &n), *from, *to;

    for (from = to = b; b && *from; from++)
        if (*from != '\r')
            *to++ = *from;
    if (b)
        *to = 0;
    return b;
}

static int file_is(const char *path, const void *data, size_t n)
{
    size_t len = 0;
    char *b = file_bytes(path, &len);
    int same = b && len == n && !memcmp(b, data, n);

    if (b && !same)
        fprintf(stderr, "%s holds:\n%s\n", path, b);
    free(b);
    return same;
}

/* ---- which upscaler a texture gets ---- */

static TpBuildOpts opts;
static TpProgress pr;

/* The picks as a build reads them. */
static void picks(Build *b, const char *shipped, const char *style, const char *file)
{
    memset(b, 0, sizeof *b);
    memset(&opts, 0, sizeof opts);
    opts.choices_base = shipped;
    opts.style = tp_style_index(style);
    if (file) {
        test_write(my_choices, file, strlen(file));
        opts.choices = my_choices;
    }
    b->o = &opts;
    b->pr = &pr;
    model_index(b, "first-model");
    load_choices(b);
}

static const char *pick(Build *b, uint64_t key, const char *dir)
{
    int m = choose(b, key, dir);

    return m < 0 ? "original" : b->models[m];
}

/* The picks once more, for one texture. */
static int picked(const char *shipped, const char *style, const char *file, uint64_t key, const char *dir,
                  const char *want)
{
    Build b;
    const char *got;
    int ok;

    picks(&b, shipped, style, file);
    got = pick(&b, key, dir);
    ok = !strcmp(got, want);
    if (!ok)
        fprintf(stderr, "%016llx in %s goes to %s, not %s\n", (unsigned long long)key, dir, got, want);
    free(b.ch);
    return ok;
}

#define KEY 0x0123456789ABCDEFull
#define KEY_LINE "0123456789abcdef "

static void test_picks(void)
{
    static const char shipped[] = "# The shipped picks\n"
                                  "* everything\n"
                                  "\n"
                                  "LEVELS/ levels\n"
                                  "LEVELS/levelA1/ a1\n"
                                  "PLAYERS/ heroes\n"
                                  KEY_LINE "soft\n"
                                  "00000000000000f0 original\n";

    CHECK(tp_style_index("detailed") == 1 && tp_style_index("Detailed") == 1);
    CHECK(tp_style_index("classic") == 0 && tp_style_index("shiny") == 0 && tp_style_index("") == 0);
    CHECK(tp_style_index(NULL) == 0);

    CHECK(picked(NULL, "", NULL, 1, "ITEMS", "first-model"));
    CHECK(picked(shipped, "", NULL, 1, "ITEMS", "everything"));
    CHECK(picked(shipped, "", NULL, 1, "LEVELS/levelB", "levels"));
    CHECK(picked(shipped, "", NULL, 1, "LEVELS", "levels")); /* the folder itself */
    CHECK(picked(shipped, "", NULL, 1, "LEVELS2/levelB", "everything"));
    /* The longest folder, whichever line is first; and whole names only. */
    CHECK(picked(shipped, "", NULL, 1, "LEVELS/levelA1", "a1"));
    CHECK(picked(shipped, "", NULL, 1, "LEVELS/levelA1/sub", "a1"));
    CHECK(picked(shipped, "", NULL, 1, "LEVELS/levelA10", "levels"));
    CHECK(picked("LEVELS/levelA1/ a1\nLEVELS/ levels\n", "", NULL, 1, "LEVELS/levelA1", "a1"));
    /* A texture's own line over every folder's. */
    CHECK(picked(shipped, "", NULL, KEY, "LEVELS/levelA1", "soft"));
    CHECK(picked(KEY_LINE "soft\nLEVELS/levelA1/ a1\n", "", NULL, KEY, "LEVELS/levelA1", "soft"));
    CHECK(picked(shipped, "", NULL, 0xF0, "PLAYERS/WAR", "original"));
    /* The disc's folders are matched in any case and with either slash. */
    CHECK(picked("levels\\LEVELa1\\ a1\n", "", NULL, 1, "LEVELS/levelA1", "a1"));
    CHECK(picked("0123456789ABCDEF soft\n", "", NULL, KEY, "LEVELS", "soft"));

    /* A later line for the same thing wins, "*" too. */
    CHECK(picked("LEVELS/ one\nLEVELS/ two\n", "", NULL, 1, "LEVELS/x", "two"));
    CHECK(picked("* one\nLEVELS/ x\n* two\n", "", NULL, 1, "ITEMS", "two"));
    CHECK(picked(KEY_LINE "one\n" KEY_LINE "two\n", "", NULL, KEY, "ITEMS", "two"));
    /* So the player's own file wins over the shipped picks, line by line. */
    CHECK(picked(shipped, "", "LEVELS/levelA1/ mine\n", 1, "LEVELS/levelA1", "mine"));
    CHECK(picked(shipped, "", "LEVELS/levelA1/ mine\n", 1, "LEVELS/levelB", "levels"));
    CHECK(picked(shipped, "", "LEVELS/ mine\n", 1, "LEVELS/levelA1", "a1")); /* the longer one still */
    CHECK(picked(shipped, "", "* mine", 1, "ITEMS", "mine"));                /* no newline at its end */
    CHECK(picked(shipped, "", "00000000000000f0 mine\n", 0xF0, "ITEMS", "mine"));
    CHECK(picked(shipped, "", KEY_LINE "original\r\nITEMS/ mine\r\n", KEY, "LEVELS", "original")); /* Notepad's lines */
    CHECK(picked(shipped, "", KEY_LINE "original\r\nITEMS/ mine\r\n", 1, "ITEMS", "mine"));
    CHECK(picked(shipped, "", "* original\n", 1, "ITEMS", "original"));
    CHECK(picked(shipped, "", "* original\n", 1, "LEVELS", "levels"));
    /* However that file spells the folder or the key. */
    CHECK(picked(shipped, "", "levels/ mine\n", 1, "LEVELS/levelB", "mine"));
    CHECK(picked(shipped, "", "Levels\\LEVELa1\\ mine\n", 1, "LEVELS/levelA1", "mine"));
    CHECK(picked(shipped, "", "0123456789ABCDEF mine\n", KEY, "LEVELS", "mine"));
    CHECK(picked(shipped, "detailed", "players/ mine\n", 1, "PLAYERS/WAR", "mine"));
    /* Comments and lines that say nothing are passed over. */
    CHECK(picked(shipped, "", "# LEVELS/ no\n#LEVELS/ no\n\nLEVELS/\n   \nITEMS/ mine and more words\n", 1, "LEVELS",
                 "levels"));
    CHECK(picked(shipped, "", "# LEVELS/ no\n\nLEVELS/\n   \nITEMS/ mine and more words\n", 1, "ITEMS", "mine"));

    /* Detailed: its folders over the shipped ones, under a texture's own
     * line (soft effects look the same in every style) and the player's. */
    CHECK(picked(shipped, "detailed", NULL, 1, "PLAYERS/WAR", "pbrify-span-4x"));
    CHECK(picked(shipped, "detailed", NULL, 1, "ITEMS", "pbrify-span-4x"));
    CHECK(picked(shipped, "detailed", NULL, 1, "LEVELS/levelB", "levels"));
    CHECK(picked(shipped, "detailed", NULL, KEY, "PLAYERS/WAR", "soft"));
    CHECK(picked(shipped, "detailed", "PLAYERS/ mine\n", 1, "PLAYERS/WAR", "mine"));
    CHECK(picked(shipped, "classic", NULL, 1, "PLAYERS/WAR", "heroes"));
}

/* The review page's file, once saved. */
static int saved_is(const char *want)
{
    char *b;
    int same;

    if (tr_choices_save(my_choices) != 0)
        return 0;
    b = file_text(my_choices);
    same = b && !strcmp(b, want);
    if (b && !same)
        fprintf(stderr, "saved as:\n%s\n", b);
    free(b);
    return same;
}

/* A file that begins with a byte order mark, as Windows editors can save
 * one: its first line is one like the others. */
static void test_marked_file(void)
{
    static const char shipped[] = "* everything\nLEVELS/ levels\n";
    Build b;
    int i;

    CHECK(picked(shipped, "", "\xEF\xBB\xBF" "LEVELS/ mine\n", 1, "LEVELS", "mine"));
    /* A comment there named a model, "My", that no upscaler has. */
    picks(&b, shipped, "", "\xEF\xBB\xBF" "# My picks\nLEVELS/ mine\n");
    for (i = 0; i < b.nmodels; i++)
        CHECK(strcmp(b.models[i], "My") != 0);
    CHECK(strcmp(pick(&b, 1, "LEVELS"), "mine") == 0);
    free(b.ch);
    /* Shorter than the mark, and only a part of one. */
    CHECK(picked(shipped, "", "\n", 1, "LEVELS", "levels"));
    CHECK(picked(shipped, "", "\xEF\xBB" "LEVELS/ mine\nLEVELS/ two\n", 1, "LEVELS", "two"));

    test_write(my_choices, "\xEF\xBB\xBF" "LEVELS/ mine\n# mine\n", 23);
    tr_choices_load(my_choices, shipped);
    CHECK(strcmp(tr_choice_get("LEVELS/"), "mine") == 0);
    CHECK(saved_is("LEVELS/ mine\n# mine\n"));
}

/* Lines longer than the 255 characters read at a time. */
static void test_long_lines(void)
{
    char file[1200], want[1200];

    /* A long comment is a comment to its end: here the rest starts with
     * "ITEMS/ mine", which would be a pick. */
    snprintf(file, sizeof file, "#%0254dITEMS/ mine\nLEVELS/ mine\n", 0);
    CHECK(picked("ITEMS/ items\nLEVELS/ levels\n", "", file, 1, "ITEMS", "items"));
    CHECK(picked("ITEMS/ items\nLEVELS/ levels\n", "", file, 1, "LEVELS", "mine")); /* and the next line counts */
    /* So is what follows a pick. */
    snprintf(file, sizeof file, "LEVELS/ mine %0242dITEMS/ mine\n", 0);
    CHECK(picked("ITEMS/ items\nLEVELS/ levels\n", "", file, 1, "ITEMS", "items"));
    CHECK(picked("ITEMS/ items\nLEVELS/ levels\n", "", file, 1, "LEVELS", "mine"));

    /* The review page writes both back as they were, with the notes. */
    snprintf(file, sizeof file, "#%0600dITEMS/ no\nLEVELS/ mine %0242dITEMS/ no\nSHOP/ mine  # too sharp\n# end", 0, 0);
    test_write(my_choices, file, strlen(file));
    tr_choices_load(my_choices, NULL);
    CHECK(!tr_choice_get("ITEMS/") && strcmp(tr_choice_get("LEVELS/"), "mine") == 0);
    snprintf(want, sizeof want, "%s\n", file);
    CHECK(saved_is(want));
    tr_choice_set("SHOP/", "soft");
    snprintf(want, sizeof want, "#%0600dITEMS/ no\nLEVELS/ mine %0242dITEMS/ no\nSHOP/ soft  # too sharp\n# end\n", 0,
             0);
    CHECK(saved_is(want));
    /* A pick taken back goes with all of its note. */
    tr_choice_set("LEVELS/", NULL);
    snprintf(want, sizeof want, "#%0600dITEMS/ no\nSHOP/ soft  # too sharp\n# end\n", 0);
    CHECK(saved_is(want));
}

/* ---- the pictures the upscaler is given ---- */

static void test_borders(void)
{
    /* 3x2: red is 10 * y + x, alpha 100 more. */
    unsigned char px[3 * 2 * 4], *o;
    int x, y, wrap, alpha;

    for (y = 0; y < 2; y++)
        for (x = 0; x < 3; x++) {
            unsigned char *p = px + (y * 3 + x) * 4;
            p[0] = (unsigned char)(10 * y + x);
            p[1] = (unsigned char)(50 + p[0]);
            p[2] = 7;
            p[3] = (unsigned char)(100 + p[0]);
        }
    /* A solid texture tiles, so its border is its other side; a see-through
     * one's is its own edge, or what is on the far side would show at it.
     * The border is wider here than the texture. */
    for (wrap = 0; wrap < 2; wrap++)
        for (alpha = 0; alpha < 2; alpha++) {
            o = padded(px, 3, 2, wrap, alpha, 4);
            CHECK(o != NULL);
            if (!o)
                continue;
            for (y = 0; y < 2 + 8; y++)
                for (x = 0; x < 3 + 8; x++) {
                    static const char wraps[] = "20120120120", keeps[] = "00000122222";
                    int sx = (wrap ? wraps : keeps)[x] - '0', sy = wrap ? y % 2 : y < 5 ? 0 : 1;
                    const unsigned char *s = px + (sy * 3 + sx) * 4, *d = o + (y * 11 + x) * 3;
                    if (alpha)
                        CHECK(d[0] == s[3] && d[1] == s[3] && d[2] == s[3]);
                    else
                        CHECK(d[0] == s[0] && d[1] == s[1] && d[2] == s[2]);
                }
            free(o);
        }
}

/* One pixel of a PNG (red), or -1. */
static int png_red(const char *path, int x, int y)
{
    int w = 0, h = 0, n, r = -1;
    unsigned char *px = stbi_load(path, &w, &h, &n, 3);

    if (px && x < w && y < h)
        r = px[((size_t)y * w + x) * 3];
    stbi_image_free(px);
    return r;
}

/* And in each image the upscaler gets, on a sheet or alone, in a build or a
 * review: the solid one's border is its other side, the see-through one's
 * its own edge. Red is the column here, and alpha 100 more. */
static void test_borders_written(void)
{
    enum { W = 16, H = 2 };
    unsigned char px[W * H * 4];
    char path[1100];
    Build b;
    Tex t[2];
    int i, opaque;

    memset(&b, 0, sizeof b);
    memset(&opts, 0, sizeof opts);
    opts.work_dir = work;
    b.o = &opts;
    model_index(&b, "plain");
    for (opaque = 0; opaque < 2; opaque++) {
        const int edge = opaque ? W - 1 : 0;
        for (i = 0; i < W * H; i++) {
            px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = (unsigned char)(i % W);
            px[i * 4 + 3] = (unsigned char)(opaque ? 255 : 100 + i % W);
        }
        /* Alone: a border of 4. */
        memset(t, 0, sizeof t);
        t[0].key = 0xAB;
        t[0].w = W;
        t[0].h = H;
        t[0].opaque = (uint8_t)opaque;
        CHECK(write_prep(&b, &t[0], px, 0) && write_prep(&b, &t[0], px, 1));
        snprintf(path, sizeof path, "%s/prep/plain/0/00000000000000ab.png", work);
        CHECK_EQ(png_red(path, 3, 4), edge);
        CHECK_EQ(png_red(path, 4 + 5, 4 + H), 5);
        snprintf(path, sizeof path, "%s/prep/plain/0/a-00000000000000ab.png", work);
        CHECK_EQ(png_red(path, 3, 4), opaque ? 255 : 100);
        /* On a sheet: a border of 8. */
        t[0].small = 1;
        t[0].px = (unsigned char *)malloc(sizeof px);
        if (!t[0].px)
            exit(1);
        memcpy(t[0].px, px, sizeof px);
        b.tex = t;
        b.ntex = 1;
        CHECK(write_sheets(&b, 0, 0));
        snprintf(path, sizeof path, "%s/prep/plain/0/sheet000.png", work);
        CHECK_EQ(png_red(path, 7, 8), edge);
        CHECK_EQ(png_red(path, 8 + 5, 8 + H), 5);
        snprintf(path, sizeof path, "%s/prep/plain/0/a-sheet000.png", work);
        CHECK_EQ(png_red(path, 7, 8), opaque ? -1 : 100); /* a solid one's alpha isn't drawn */
        tp_dir_delete(work);
        /* For the review. */
        CHECK(tp_write_prep(work, 0xAB, px, W, H, opaque) == 0);
        snprintf(path, sizeof path, "%s/rgb/00000000000000ab.png", work);
        CHECK_EQ(png_red(path, 3, 4), edge);
        snprintf(path, sizeof path, "%s/a/00000000000000ab.png", work);
        CHECK_EQ(png_red(path, 3, 4), opaque ? -1 : 100);
        tp_dir_delete(work);
    }
}

/* The colour under a see-through pixel is often junk (the discs' own is
 * black or bright green): the upscaler would pull it into the edge. */
static void test_bleed(void)
{
    unsigned char px[5 * 5 * 4], was[5 * 5 * 4];
    int i, ok = 1;

    for (i = 0; i < 25; i++) {
        px[i * 4] = px[i * 4 + 2] = 0;
        px[i * 4 + 1] = 255;
        px[i * 4 + 3] = 0;
    }
    memcpy(was, px, sizeof px);
    bleed(px, 5, 5); /* nothing visible to take a colour from: as it was */
    CHECK(memcmp(px, was, sizeof px) == 0);
    px[12 * 4] = 100; /* the middle one, all but invisible, counts */
    px[12 * 4 + 1] = 50;
    px[12 * 4 + 2] = 200;
    px[12 * 4 + 3] = 1;
    bleed(px, 5, 5);
    for (i = 0; i < 25; i++)
        ok &= px[i * 4] == 100 && px[i * 4 + 1] == 50 && px[i * 4 + 2] == 200 && px[i * 4 + 3] == (i == 12);
    CHECK(ok);
    /* Between two colours, the middle of them; the seen ones stay. */
    memset(px, 0, sizeof px);
    px[0] = 10;
    px[3] = 255;
    px[2 * 4] = 21;
    px[2 * 4 + 3] = 128;
    bleed(px, 5, 1);
    CHECK(px[0] == 10 && px[1 * 4] == 16 && px[2 * 4] == 21 && px[1 * 4 + 3] == 0);
    CHECK(px[3 * 4] == 21 && px[4 * 4] == 10); /* the last one's neighbour is the first: it tiles */
}

static void test_half(void)
{
    unsigned char px[4 * 3 * 4], h[2 * 4 * 4];
    int i;

    /* Left: one white pixel among invisible black ones stays white, a
     * quarter there. Right: four plain ones. */
    memset(px, 0, sizeof px);
    memset(px, 255, 4);
    for (i = 0; i < 4; i++) {
        unsigned char *p = px + ((i / 2) * 4 + 2 + i % 2) * 4;
        p[0] = (unsigned char)(10 * i);
        p[3] = 255;
    }
    half(px, 4, 2, h, 0);
    CHECK(h[0] == 255 && h[1] == 255 && h[2] == 255 && h[3] == 64);
    CHECK(h[4] == 15 && h[5] == 0 && h[7] == 255);
    half(px, 4, 2, h, 1);
    CHECK(h[0] == 64 && h[4] == 15);
    /* Sides of one and odd ones: 1x4 to 1x2, 3x3 to 1x1. */
    for (i = 0; i < 9; i++) {
        px[i * 4] = (unsigned char)(i * 20);
        px[i * 4 + 3] = 255;
    }
    half(px, 1, 4, h, 1);
    CHECK(h[0] == 10 && h[4] == 50);
    half(px, 3, 3, h, 1);
    CHECK(h[0] == 40);
}

/* Small textures share sheets. Every tile lies whole on a sheet, no two on
 * the same place, and a sheet that is full starts another. */
static void test_sheets(void)
{
    enum { N = 200 };
    Build b;
    char path[1024];
    int i, k, pass, clash = 0, off = 0, last[2] = {0, 0}, w, h, comp;

    memset(&b, 0, sizeof b);
    memset(&opts, 0, sizeof opts);
    opts.work_dir = work;
    b.o = &opts;
    model_index(&b, "plain");
    b.tex = (Tex *)calloc(N, sizeof(Tex));
    if (!b.tex)
        exit(1);
    b.ntex = N;
    for (i = 0; i < N; i++) {
        Tex *t = &b.tex[i];
        t->w = (uint16_t)(i % 5 ? 64 : 8 + i % 7);
        t->h = (uint16_t)(i % 5 ? 64 : 1 + i % 9);
        t->small = 1;
        t->opaque = (uint8_t)(i % 40 != 0);
        t->px = (unsigned char *)calloc((size_t)t->w * t->h, 4);
    }
    CHECK(write_sheets(&b, 0, 0));
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < N; i++) {
            const Tex *t = &b.tex[i];
            CHECK(t->px == NULL); /* let go: a disc of these is 300 MB */
            if (pass && t->opaque)
                continue; /* no alpha to upscale */
            off += t->sx[pass] < 0 || t->sy[pass] < 0 || t->sx[pass] + t->w + 16 > 1024 ||
                   t->sy[pass] + t->h + 16 > 1024;
            last[pass] = t->sheet[pass] > last[pass] ? t->sheet[pass] : last[pass];
            for (k = 0; k < i; k++) {
                const Tex *o = &b.tex[k];
                clash += !(pass && o->opaque) && o->sheet[pass] == t->sheet[pass] &&
                         o->sx[pass] < t->sx[pass] + t->w + 16 && t->sx[pass] < o->sx[pass] + o->w + 16 &&
                         o->sy[pass] < t->sy[pass] + t->h + 16 && t->sy[pass] < o->sy[pass] + o->h + 16;
            }
        }
    CHECK_EQ(clash, 0);
    CHECK_EQ(off, 0);
    /* A sheet has room for 144 of 64x64, and there are 160. */
    CHECK_EQ(last[0], 1);
    CHECK_EQ(last[1], 0);
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i <= last[pass]; i++) {
            sheet_path(&b, path, sizeof path, "prep", 0, 0, pass, i);
            CHECK(stbi_info(path, &w, &h, &comp) && w <= 1024 && h <= 1024);
        }
    sheet_path(&b, path, sizeof path, "prep", 0, 0, 0, last[0] + 1);
    CHECK(!there(path));
    free(b.tex);
    tp_dir_delete(work);
}

/* ---- the pack's file ---- */

/* Two textures written last key first: the file byte by byte, as
 * test_texpack.c reads it. */
static void test_pack_file(void)
{
    static const unsigned char want[] = {
        'G', 'D', 'L', 'H', 'D', 'T', 'X', '1', 1, 0, 0, 0, 2, 0, 0, 0, 4, 0, 0, 0, 1, 0, 0, 0, /* style 1 */
        0x40, 0, 0, 0, 0, 0, 0, 0,                                                             /* the index */
        9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
        5, 0, 0, 0, 0, 0, 0, 0, 3, 0, 2, 0, 1, 1, 0, 0, 0x30, 0, 0, 0, 0, 0, 0, 0, 16, 0, 0, 0, 0, 0, 0, 0,
        9, 0, 0, 0, 0, 0, 0, 0x80, 4, 0, 4, 0, 1, 1, 1, 0, 0x20, 0, 0, 0, 0, 0, 0, 0, 16, 0, 0, 0, 0, 0, 0, 0,
    };
    static const char old[] = "the pack the player has";
    char tmp[1100], path[GDL_PATH_MAX + 64];
    GdlTexPackEntry e[2];
    unsigned char data[16];
    int how, count = 0, scale = 0;
    uint64_t bytes = 0;
    Build b;

    memset(&opts, 0, sizeof opts);
    opts.out_path = out;
    for (how = 0; how < 5; how++) {
        memset(&b, 0, sizeof b);
        memset(&pr, 0, sizeof pr);
        b.o = &opts;
        b.pr = &pr;
        b.entries = (GdlTexPackEntry *)calloc(3, sizeof(GdlTexPackEntry));
        test_write(out, old, sizeof old);
        CHECK(open_pack(&b, tmp, sizeof tmp) == 0);
        CHECK(there(tmp) && file_is(out, old, sizeof old)); /* built beside it */
        memset(e, 0, sizeof e);
        e[0].key = 0x8000000000000009ull;
        e[0].width = e[0].height = 4;
        e[0].opaque = 1;
        e[1].key = 5;
        e[1].width = 3;
        e[1].height = 2;
        e[0].levels = e[1].levels = 1;
        e[0].format = e[1].format = GDL_TEXPACK_BC7;
        e[0].size = e[1].size = 16;
        if (how != 1) {
            memset(data, 9, sizeof data);
            CHECK(write_entry(&b, &e[0], data) == 0);
            memset(data, 5, sizeof data);
            CHECK(write_entry(&b, &e[1], data) == 0);
        }
        switch (how) {
        case 0: /* stopped */
            pr.cancel = 1;
            CHECK(close_pack(&b, tmp, 1, 4, 0) == 1);
            break;
        case 1: /* no texture came out */
            CHECK(close_pack(&b, tmp, 1, 4, 0) == -1 && pr.err[0]);
            break;
        case 2: /* a write failed */
            b.failed = 1;
            CHECK(close_pack(&b, tmp, 1, 4, 0) == -1 && strstr(pr.err, "disk full"));
            break;
        case 3: /* the upscaler failed, and said why */
            snprintf(pr.err, sizeof pr.err, "why");
            CHECK(close_pack(&b, tmp, 0, 4, 0) == -1 && !strcmp(pr.err, "why"));
            break;
        default:
            CHECK(close_pack(&b, tmp, 1, 4, 1) == 0 && !pr.err[0]);
            CHECK(pr.textures == 2 && pr.bytes == sizeof want);
        }
        CHECK(!there(tmp));
        CHECK(how < 4 ? file_is(out, old, sizeof old) : file_is(out, want, sizeof want));
        free(b.entries);
    }
    /* What the launcher's page says of it. */
    CHECK(tp_pack_info(out, &count, &scale, &bytes) == 0 && count == 2 && scale == 4 && bytes == sizeof want);
    CHECK(tp_pack_style(out) == 1);
    snprintf(path, sizeof path, "%s/other.gtp", test_root);
    CHECK(tp_pack_info(path, &count, &scale, &bytes) == -1 && tp_pack_style(path) == -1);
    test_write(path, want, 31);
    CHECK(tp_pack_info(path, &count, &scale, &bytes) == -1 && tp_pack_style(path) == -1);
    {
        unsigned char b2[sizeof want];
        memcpy(b2, want, sizeof want);
        b2[8] = 2; /* a later version, as the game sees it */
        test_write(path, b2, sizeof b2);
        CHECK(tp_pack_info(path, &count, &scale, &bytes) == -1 && tp_pack_style(path) == -1);
    }
    /* Putting a file in another's place, and leaving that alone when there
     * is nothing to put. */
    test_write(path, "new", 3);
    CHECK(tp_replace_file(path, out) == 0 && file_is(out, "new", 3) && !there(path));
    CHECK(tp_replace_file(path, out) != 0 && file_is(out, "new", 3));
    CHECK(tp_copy_file(out, path) == 0 && file_is(path, "new", 3) && file_is(out, "new", 3));
    /* Nowhere to write. */
    memset(&b, 0, sizeof b);
    memset(&pr, 0, sizeof pr);
    snprintf(path, sizeof path, "%s/no such folder/hd-textures.gtp", test_root);
    opts.out_path = path;
    b.o = &opts;
    b.pr = &pr;
    CHECK(open_pack(&b, tmp, sizeof tmp) == -1 && strstr(pr.err, "Couldn't write"));
}

#ifdef __linux__
/* The number the next file opened gets: the same again once all are closed. */
static int next_file(void)
{
    int fd = open("/dev/null", O_RDONLY);

    close(fd);
    return fd;
}

/* The disk full only when the last of the pack goes out. The unfinished
 * file has to be closed before it is removed: Windows refuses to remove an
 * open one, and gigabytes would stay on a disk that is already full. */
static void test_disk_full(void)
{
    static const char old[] = "the pack the player has";
    unsigned char data[16] = {0};
    GdlTexPackEntry e, room[2];
    char tmp[1100];
    int before;
    Build b;

    if (access("/dev/full", W_OK) != 0)
        return;
    memset(&opts, 0, sizeof opts);
    memset(&pr, 0, sizeof pr);
    memset(&b, 0, sizeof b);
    memset(&e, 0, sizeof e);
    opts.out_path = out;
    b.o = &opts;
    b.pr = &pr;
    b.entries = room;
    e.width = e.height = 4;
    e.levels = 1;
    e.size = sizeof data;
    test_write(out, old, sizeof old);
    CHECK(symlink("/dev/full", out_tmp) == 0); /* what is written there fails, once it leaves the buffer */
    before = next_file();
    CHECK(open_pack(&b, tmp, sizeof tmp) == 0 && write_entry(&b, &e, data) == 0);
    CHECK(close_pack(&b, tmp, 1, 4, 0) == -1 && strstr(pr.err, "disk full"));
    CHECK(!there(out_tmp) && file_is(out, old, sizeof old));
    CHECK_EQ(next_file(), before);
}
#endif

/* ---- whole builds ---- */

/* A texture of the made-up disc: four plain quarters, or, see-through, a
 * left half to see and a right half of bright green under alpha 0. */
typedef struct {
    int w, h, opaque;
    uint64_t key;
    unsigned char *px;
} Pic;
static Pic pics[8];

static void pic_new(Model *m, int i, int w, int h, int opaque)
{
    Pic *p = &pics[i];
    unsigned char *ps2 = (unsigned char *)malloc((size_t)w * h * 4);
    int x, y;

    p->w = w;
    p->h = h;
    p->opaque = opaque;
    p->px = (unsigned char *)malloc((size_t)w * h * 4);
    if (!ps2 || !p->px)
        exit(1);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            unsigned char *d = p->px + (y * w + x) * 4;
            int q = (y >= h / 2) * 2 + (x >= w / 2);
            d[0] = (unsigned char)(20 + i * 30);
            d[1] = (unsigned char)(q * 60);
            d[2] = (unsigned char)(200 - i * 25);
            d[3] = 255;
            if (!opaque && x >= w / 2) {
                d[0] = d[2] = d[3] = 0;
                d[1] = 255;
            }
            memcpy(ps2 + (y * w + x) * 4, d, 4);
            ps2[(y * w + x) * 4 + 3] = d[3] ? 0x80 : 0;
        }
    p->key = gdl_texpack_key(p->px, w, h);
    model_add(m, 0x02, w, h, ps2, (size_t)w * h * 4);
    free(ps2);
}

static void write_model(const char *root, const char *dir, Model *m)
{
    char path[GDL_PATH_MAX + 128];

    snprintf(path, sizeof path, "%s/%s", root, dir);
    gdl_host_mkdirs(path);
    snprintf(path, sizeof path, "%s/%s/OBJECTS.PS2", root, dir);
    test_write(path, m->objs, m->objs_n);
    snprintf(path, sizeof path, "%s/%s/TEXTURES.PS2", root, dir);
    test_write(path, m->tex, m->tex_n);
    model_free(m);
}

/* 0, 1, 3, 4 and 6 go on sheets; 2 and 5, over 64 wide, go alone. */
static void make_disc(void)
{
    Model m;
    unsigned char *again;
    int i;

    model_new(&m);
    pic_new(&m, 0, 16, 16, 1);
    pic_new(&m, 1, 16, 8, 0);
    pic_new(&m, 2, 72, 8, 1);
    write_model(disc, "LEVELS/levelA1", &m);
    model_new(&m);
    pic_new(&m, 3, 64, 8, 1);
    pic_new(&m, 4, 4, 4, 1);
    pic_new(&m, 5, 128, 8, 0);
    pic_new(&m, 6, 32, 4, 1);
    /* 1 is here too, as a level's textures are on the disc many times. */
    again = (unsigned char *)malloc(16 * 8 * 4);
    if (!again)
        exit(1);
    for (i = 0; i < 16 * 8 * 4; i++)
        again[i] = i % 4 == 3 ? (unsigned char)(pics[1].px[i] ? 0x80 : 0) : pics[1].px[i];
    model_add(&m, 0x02, 16, 8, again, 16 * 8 * 4);
    free(again);
    write_model(disc, "PLAYERS/WAR", &m);
}

static int near_to(int a, int b)
{
    return a - b <= 6 && b - a <= 6;
}

/* The pack has the picture, scale times as big, in its own colours (or
 * inverted ones: which upscaler drew it), and down to 1x1. */
static void check_pic(GdlTexPack *p, int i, int scale, int inverted)
{
    const Pic *pic = &pics[i];
    const GdlTexPackEntry *e = gdl_texpack_find(p, pic->key);
    int w = pic->w * scale, h = pic->h * scale, x, y, k, bad = 0, green = 0, lw, lh, l;
    unsigned char *data, *px, *last;
    uint32_t size = 0;

    CHECK(e != NULL);
    if (!e)
        return;
    CHECK(e->width == w && e->height == h && e->format == GDL_TEXPACK_BC7 && e->opaque == pic->opaque);
    CHECK_EQ(e->levels, gdl_texpack_level_count(w, h));
    for (l = 0, lw = w, lh = h; l < e->levels; l++) {
        size += gdl_texpack_level_size(GDL_TEXPACK_BC7, lw, lh);
        lw = lw > 1 ? lw / 2 : 1;
        lh = lh > 1 ? lh / 2 : 1;
    }
    CHECK_EQ(e->size, size);
    data = (unsigned char *)malloc(e->size);
    px = (unsigned char *)malloc((size_t)w * h * 4);
    if (!data || !px)
        exit(1);
    CHECK(gdl_texpack_read(p, e, data) == 0);
    gdl_texpack_bc7_to_rgba(data, w, h, px);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const unsigned char *d = px + (y * w + x) * 4, *s = pic->px + (y / scale * pic->w + x / scale) * 4;
            bad += !near_to(d[3], s[3]);
            for (k = 0; k < 3 && s[3]; k++)
                bad += !near_to(d[k], inverted ? 255 - s[k] : s[k]);
            green += !s[3] && !inverted && d[1] > 200; /* the junk under the see-through part */
        }
    CHECK_EQ(bad, 0);
    CHECK_EQ(green, 0);
    /* Its smallest level: the average of what is seen, half there when half
     * is see-through, and not darkened by it. */
    last = data + e->size - 16;
    gdl_texpack_bc7_to_rgba(last, 1, 1, px);
    CHECK(near_to(px[0], inverted ? 255 - pic->px[0] : pic->px[0]));
    CHECK(near_to(px[3], pic->opaque ? 255 : 128));
    k = pic->opaque ? 90 : 60;
    CHECK(near_to(px[1], inverted ? 255 - k : k));
    free(data);
    free(px);
}

static int build(void)
{
    int cancel = pr.cancel;

    memset(&pr, 0, sizeof pr);
    pr.cancel = cancel;
    return tp_build(&opts, &pr);
}

static void new_opts(void)
{
    memset(&opts, 0, sizeof opts);
    memset(&pr, 0, sizeof pr);
    opts.disc_dir = disc;
    opts.out_path = out;
    opts.work_dir = work;
    opts.upscaler_dir = upscaler;
    opts.model = "plain";
    opts.scale = 4;
}

/* Nothing half made is left on the player's disk. */
static int cleaned_up(void)
{
    char p[GDL_PATH_MAX + 64];

    if (there(out_tmp))
        return 0;
    snprintf(p, sizeof p, "%s/prep", work);
    if (there(p))
        return 0;
    snprintf(p, sizeof p, "%s/up", work);
    return !there(p);
}

/* A build that must fail (-1) or stop (1): the player's pack is untouched. */
static void no_build(int want, const char *why)
{
    static const char old[] = "the pack the player has";

    test_write(out, old, sizeof old);
    CHECK_EQ(build(), want);
    CHECK(pr.finished && pr.result == want);
    if (!strstr(pr.err, why)) {
        fprintf(stderr, "it says: %s\n", pr.err);
        CHECK(!"the message names the reason");
    }
    CHECK(file_is(out, old, sizeof old));
    CHECK(cleaned_up());
}

/* Where a field of a texture's index entry is, for spoil(). */
#define ENTRY(i, field) (sizeof(GdlTexPackHeader) + (i) * sizeof(GdlTexPackEntry) + (field))

/* The pack at from once more at to, with four bytes changed: in the header,
 * or counted on from its end, in the index. */
static void spoil(const char *from, const char *to, size_t at, uint32_t value)
{
    size_t n;
    char *b = file_bytes(from, &n);
    GdlTexPackHeader h;

    memcpy(&h, b, sizeof h);
    put32((unsigned char *)b + (at < sizeof h ? at : (size_t)h.index_offset + at - sizeof h), value);
    test_write(to, b, n);
    free(b);
}

static void test_build(void)
{
    char shipped[128], file[64], nx_pack[GDL_PATH_MAX + 64], path[GDL_PATH_MAX + 64], gone[GDL_PATH_MAX + 64];
    char bad[GDL_PATH_MAX + 64];
    GdlTexPack *p, *q;
    uint32_t i;
    char *log;

    make_disc();
    new_opts();
    /* Detailed: the heroes go through the upscaler the launcher carries,
     * all but the one the player's file names; and one texture stays as
     * the game has it. */
    snprintf(shipped, sizeof shipped, "* plain\nPLAYERS/ plain\n%016llx original\n", (unsigned long long)pics[6].key);
    snprintf(file, sizeof file, "%016llx plain\n", (unsigned long long)pics[4].key);
    test_write(my_choices, file, strlen(file));
    opts.choices_base = shipped;
    opts.choices = my_choices;
    opts.style = 1;
    test_write(out, "old", 3);
    CHECK_EQ(build(), 0);
    CHECK(pr.finished && pr.result == 0 && !pr.err[0] && pr.textures == 6 && cleaned_up());
    CHECK(pr.total == 6 && pr.done == 6 && pr.stage == TP_DONE); /* the page's bar, full */
    p = gdl_texpack_open(out);
    CHECK(p != NULL);
    if (!p)
        return;
    CHECK(gdl_texpack_header(p)->count == 6 && gdl_texpack_header(p)->scale == 4 && tp_pack_style(out) == 1);
    for (i = 1; i < gdl_texpack_header(p)->count; i++)
        CHECK(gdl_texpack_entry_at(p, i - 1)->key < gdl_texpack_entry_at(p, i)->key);
    check_pic(p, 0, 4, 0);
    check_pic(p, 1, 4, 0);
    check_pic(p, 2, 4, 0);
    check_pic(p, 3, 4, 1);
    check_pic(p, 4, 4, 0);
    check_pic(p, 5, 4, 1);
    CHECK(gdl_texpack_find(p, pics[6].key) == NULL);

    /* The Switch's 2x pack, from this one: the same textures without their
     * largest level, and the same style. */
    snprintf(nx_pack, sizeof nx_pack, "%s/switch.gtp", test_root);
    opts.from_pack = out;
    opts.out_path = nx_pack;
    opts.scale = 2;
    opts.style = 0;
    opts.upscaler_dir = "none"; /* nothing to upscale */
    CHECK_EQ(build(), 0);
    CHECK(pr.textures == 6);
    q = gdl_texpack_open(nx_pack);
    CHECK(q != NULL);
    if (q) {
        CHECK(gdl_texpack_header(q)->count == 6 && gdl_texpack_header(q)->scale == 2 && tp_pack_style(nx_pack) == 1);
        for (i = 0; i < 6; i++) {
            const GdlTexPackEntry *a = gdl_texpack_entry_at(p, i), *c = gdl_texpack_entry_at(q, i);
            uint32_t top = gdl_texpack_level_size(GDL_TEXPACK_BC7, a->width, a->height);
            unsigned char *x = (unsigned char *)malloc(a->size), *y = (unsigned char *)malloc(c->size);
            if (!x || !y)
                exit(1);
            CHECK(c->key == a->key && c->levels == a->levels - 1 && c->size == a->size - top);
            CHECK(gdl_texpack_read(p, a, x) == 0 && gdl_texpack_read(q, c, y) == 0);
            CHECK(c->size + top == a->size && memcmp(x + top, y, c->size) == 0);
            free(x);
            free(y);
        }
        check_pic(q, 1, 2, 0);
        check_pic(q, 3, 2, 1);
        check_pic(q, 4, 2, 0);
        gdl_texpack_close(q);
    }
    gdl_texpack_close(p);

    /* No pack to make it from: a 2x one can't give 4x, a cut one and
     * another file nothing. The pack that is there stays. */
    snprintf(path, sizeof path, "%s/pc.gtp", test_root);
    CHECK(tp_copy_file(out, path) == 0);
    opts.out_path = out;
    opts.from_pack = nx_pack;
    opts.scale = 4;
    no_build(-1, "is damaged or isn't a pack");
    opts.scale = 2;
    snprintf(gone, sizeof gone, "%s/none.gtp", test_root);
    opts.from_pack = gone;
    no_build(-1, "is damaged or isn't a pack");
    opts.from_pack = path;
    pr.cancel = 1;
    no_build(1, "");
    pr.cancel = 0;
    /* Damaged ones: a texture past the end, and a scale no pack has. */
    snprintf(bad, sizeof bad, "%s/damaged.gtp", test_root);
    opts.from_pack = bad;
    spoil(path, bad, ENTRY(0, 16), 0x7FFFFFF0u);
    no_build(-1, "");
    spoil(path, bad, 16, 0x80000001u);
    no_build(-1, "is damaged or isn't a pack");
#ifndef _WIN32
    /* The second texture too large for the memory there is: no pack, rather
     * than one with only the first. */
    spoil(path, bad, ENTRY(1, 24), 0x7FFFFFF0u);
    no_build(-1, "");
#endif
    /* The first cut short: a pack without it would be short of a texture. */
    spoil(path, bad, ENTRY(0, 24), 16);
    no_build(-1, "is damaged or isn't a pack");

    /* A 2x pack straight from the upscaler, and a card that is short of
     * memory unless left to its own number of threads. */
    new_opts();
    opts.scale = 2;
    opts.model = "needs-default";
    CHECK_EQ(build(), 0);
    p = gdl_texpack_open(out);
    CHECK(p != NULL && gdl_texpack_header(p)->count == 7 && gdl_texpack_header(p)->scale == 2);
    if (p) {
        check_pic(p, 0, 2, 0);
        check_pic(p, 5, 2, 0);
        gdl_texpack_close(p);
    }
    snprintf(path, sizeof path, "%s/upscaler.log", work);
    log = file_text(path);
    CHECK(log && strstr(log, "model needs-default, told its threads") && strstr(log, "model needs-default\n"));
    free(log);
}

static void test_build_fails(void)
{
    GdlTexPack *p;
    char nowhere[GDL_PATH_MAX + 32];

    /* No graphics card for it. */
    new_opts();
    opts.model = "fails";
    no_build(-1, "stopped with code 3");
    CHECK(strstr(pr.err, "upscaler.log") != NULL);
    /* It says it worked, and there is nothing. */
    opts.model = "draws-nothing";
    no_build(-1, "No texture came out of the upscaler");
    /* A second model fails after the first worked. */
    opts.model = "plain";
    opts.choices_base = "PLAYERS/ fails\n";
    no_build(-1, "stopped with code 3");
    opts.choices_base = NULL;
    /* Stopped from the page. */
    pr.cancel = 1;
    no_build(1, "");
    pr.cancel = 0;
    /* A pick for a model there is none of; all the known ones are there,
     * so there is nothing to download. */
    opts.choices_base = "LEVELS/ no-such-model\n";
    no_build(-1, "no model called no-such-model");
    opts.choices_base = NULL;
    opts.upscaler_dir = test_root;
    no_build(-1, "The upscaler isn't in");
    opts.upscaler_dir = upscaler;
    snprintf(nowhere, sizeof nowhere, "%s/nowhere", test_root);
    opts.disc_dir = nowhere;
    no_build(-1, "No game textures in");
    opts.disc_dir = disc;
    /* Textures whose alpha got lost are left to the game, not drawn solid;
     * the others are in the pack. */
    opts.model = "loses-alpha";
    CHECK_EQ(build(), 0);
    p = gdl_texpack_open(out);
    CHECK(p != NULL && gdl_texpack_header(p)->count == 5);
    if (p) {
        CHECK(!gdl_texpack_find(p, pics[1].key) && !gdl_texpack_find(p, pics[5].key));
        check_pic(p, 0, 4, 0);
        check_pic(p, 2, 4, 0);
        gdl_texpack_close(p);
    }
}

/* The disc has 22,068 textures and goes through the upscaler 1,024 at a
 * time, one lot being packed while the next is drawn: with a few more than
 * one lot, each comes out once and as itself. */
static void test_two_lots(void)
{
    enum { N = 1030 };
    char many[GDL_PATH_MAX + 32];
    unsigned char px[4], out_px[4 * 4 * 4], data[64];
    uint64_t key[N];
    GdlTexPack *p;
    Model m;
    int i, k, bad = 0, missing = 0;

    model_new(&m);
    for (i = 0; i < N; i++) {
        px[0] = (unsigned char)(i % 32 * 8);
        px[1] = (unsigned char)(i / 32 * 7);
        px[2] = 50;
        px[3] = 0x80;
        model_add(&m, 0x02, 1, 1, px, 4);
        px[3] = 255;
        key[i] = gdl_texpack_key(px, 1, 1);
    }
    snprintf(many, sizeof many, "%s/many", test_root);
    write_model(many, "STATIC", &m);
    new_opts();
    opts.disc_dir = many;
    CHECK_EQ(build(), 0);
    CHECK_EQ(pr.textures, N);
    p = gdl_texpack_open(out);
    CHECK(p != NULL && gdl_texpack_header(p)->count == N);
    for (i = 0; p && i < N; i++) {
        const GdlTexPackEntry *e = gdl_texpack_find(p, key[i]);
        if (!e || e->width != 4 || e->height != 4 || e->size != 48 || gdl_texpack_read(p, e, data) != 0) {
            missing++;
            continue;
        }
        gdl_texpack_bc7_to_rgba(data, 4, 4, out_px);
        for (k = 0; k < 16; k++)
            bad += !near_to(out_px[k * 4], i % 32 * 8) || !near_to(out_px[k * 4 + 1], i / 32 * 7);
    }
    CHECK_EQ(missing, 0);
    CHECK_EQ(bad, 0);
    gdl_texpack_close(p);
}

/* ---- the review page ---- */

static void test_review_choices(void)
{
    static const char shipped[] = "# shipped\n* everything\nLEVELS/ levels\n" KEY_LINE "soft\n";
    static const char mine[] = "# My picks, as I wrote them\n"
                               "\n"
                               "PLAYERS/ heroes\n"
                               "ITEMS/\n"
                               "  \n"
                               "00000000000000bb original\n"
                               "# the end\n";
    char path[GDL_PATH_MAX + 64];
    int from = -1, is_shipped = -1;

    CHECK(strcmp(tr_shipped(), "* plain\n") == 0);
    CHECK(strstr(tr_choices_target(0, &is_shipped), "/hd-textures-choices.txt") && is_shipped == 0);
    CHECK(strcmp(tr_choices_target(1, &is_shipped), my_choices) == 0 && is_shipped == 0); /* no checkout here */
    snprintf(path, sizeof path, "%s/launcher", test_root);
    gdl_host_mkdirs(path);
    snprintf(path, sizeof path, "%s/launcher/hd-textures-choices.txt", test_root);
    test_write(path, shipped, sizeof shipped - 1);
    CHECK(strcmp(tr_choices_target(0, &is_shipped), my_choices) == 0 && is_shipped == 0);
    CHECK(strcmp(tr_choices_target(1, &is_shipped), path) == 0 && is_shipped == 1);

    /* Saved with nothing changed: the very same file. */
    test_write(my_choices, mine, sizeof mine - 1);
    tr_choices_load(my_choices, shipped);
    CHECK(saved_is(mine));
    /* One pick more: at the end, and the rest as it was. */
    tr_choice_set("00000000000000cc", "sharp");
    CHECK(saved_is("# My picks, as I wrote them\n\nPLAYERS/ heroes\nITEMS/\n  \n00000000000000bb original\n# the end\n"
                   "00000000000000cc sharp\n"));
    /* Another for a folder there already, and one taken back. */
    tr_choice_set("PLAYERS/", "sharp");
    tr_choice_set("00000000000000bb", NULL);
    CHECK(saved_is("# My picks, as I wrote them\n\nPLAYERS/ sharp\nITEMS/\n  \n# the end\n00000000000000cc sharp\n"));
    /* A shipped pick changed is a line of the player's; taken back, the
     * shipped one is there again. */
    CHECK(strcmp(tr_choice_get("LEVELS/"), "levels") == 0);
    tr_choice_set("LEVELS/", "sharp");
    CHECK(strcmp(tr_choice_get("LEVELS/"), "sharp") == 0);
    CHECK(saved_is("# My picks, as I wrote them\n\nPLAYERS/ sharp\nITEMS/\n  \n# the end\n00000000000000cc sharp\n"
                   "LEVELS/ sharp\n"));
    tr_choice_set("LEVELS/", NULL);
    CHECK(tr_choice_get("LEVELS/") && strcmp(tr_choice_get("LEVELS/"), "levels") == 0);
    tr_choice_set("LEVELS/", NULL); /* nothing to take back: the shipped one stays */
    CHECK(tr_choice_get("LEVELS/") != NULL && tr_choice_get("SHOP/") == NULL);
    /* Read back: the same picks. */
    CHECK(tr_choices_save(my_choices) == 0);
    tr_choices_load(my_choices, shipped);
    CHECK(strcmp(tr_choice_get("PLAYERS/"), "sharp") == 0 && !tr_choice_get("00000000000000bb"));

    /* What a texture gets, and from which kind of line. */
    CHECK(strcmp(tr_choice_for(KEY, "PLAYERS", &from), "soft") == 0 && from == 1);
    CHECK(strcmp(tr_choice_for(1, "PLAYERS/WAR", &from), "sharp") == 0 && from == 2);
    CHECK(strcmp(tr_choice_for(1, "SHOP", &from), "everything") == 0 && from == 0);

    /* No file yet: the first pick makes one, with none of the shipped picks
     * in it, or a new launcher's better ones would never be used. */
    remove(my_choices);
    tr_choices_load(my_choices, shipped);
    CHECK(strcmp(tr_choice_get("*"), "everything") == 0);
    tr_choice_set("*", "sharp");
    CHECK(strcmp(tr_choice_get("*"), "sharp") == 0);
    CHECK(tr_choices_save(my_choices) == 0);
    tr_choices_load(my_choices, NULL);
    CHECK(tr_choice_get("*") && strcmp(tr_choice_get("*"), "sharp") == 0 && !tr_choice_get("LEVELS/"));
    snprintf(path, sizeof path, "%s/no such folder/choices.txt", test_root);
    CHECK(tr_choices_save(path) == -1);

    /* Lines of the player's spelled another way, and one said twice, where
     * the later counts: changed there, and all taken back at once. */
    test_write(my_choices, "levels\\ one\n0123456789ABCDEF one\nLEVELS/ two\n", 45);
    tr_choices_load(my_choices, shipped);
    CHECK(strcmp(tr_choice_get("LEVELS/"), "two") == 0 && strcmp(tr_choice_get("0123456789abcdef"), "one") == 0);
    tr_choice_set("LEVELS/", "sharp");
    tr_choice_set("0123456789abcdef", "sharp");
    CHECK(strcmp(tr_choice_get("LEVELS/"), "sharp") == 0);
    CHECK(saved_is("levels\\ one\n0123456789ABCDEF sharp\nLEVELS/ sharp\n"));
    tr_choice_set("LEVELS/", NULL);
    CHECK(strcmp(tr_choice_get("LEVELS/"), "levels") == 0);
    CHECK(saved_is("0123456789ABCDEF sharp\n"));
}

/* The page shows, for each texture, the upscaler the build will use. */
static void test_review_agrees(void)
{
    static const char shipped[] = "* everything\nLEVELS/ levels\nLEVELS/levelA1/ a1\n" KEY_LINE "soft\n"
                                  "00000000000000f0 original\nPLAYERS/ heroes\n";
    static const char *const mine[] = {
        "", "* mine\n", "LEVELS/ mine\n", "LEVELS/levelA1/ mine\nITEMS/ original\n",
        KEY_LINE "mine\n00000000000000f0 mine\n", "LEVELS/levelA1/sub/ deep\nlevels/levelb/ b\n",
        "levels/ mine\nLEVELS\\LEVELA1\\ soft\nitems\\ a1\n0123456789ABCDEF heroes\n",
        "LEVELS/ one\nLEVELS/ two\n" KEY_LINE "one\n" KEY_LINE "two\n* one\n* two\n"};
    static const char *const dirs[] = {"", "LEVELS", "LEVELS/levelA1", "LEVELS/levelA1/sub", "LEVELS/levelB", "ITEMS",
                                       "PLAYERS/WAR", "LEVELS2"};
    static const uint64_t keys[] = {1, KEY, 0xF0};
    size_t f, d, k;
    int from;
    Build b;

    for (f = 0; f < sizeof mine / sizeof mine[0]; f++) {
        picks(&b, shipped, "", mine[f]);
        tr_choices_load(my_choices, shipped);
        for (d = 0; d < sizeof dirs / sizeof dirs[0]; d++)
            for (k = 0; k < sizeof keys / sizeof keys[0]; k++) {
                const char *does = pick(&b, keys[k], dirs[d]), *shows = tr_choice_for(keys[k], dirs[d], &from);
                if (strcmp(does, shows)) {
                    fprintf(stderr, "%llx in \"%s\" is shown as %s and built with %s\n", (unsigned long long)keys[k],
                            dirs[d], shows, does);
                    CHECK(!"the review shows what the build does");
                }
            }
        free(b.ch);
    }
}

/* One folder's textures and what each upscaler makes of them; kept, so the
 * page opens at once the next time. */
static void test_review_folder(void)
{
    static const char *const models[] = {"plain", "inverts"};
    volatile int done = 0, cancel = 0, step = 0, steps = 0;
    char err[256] = "";
    const unsigned char *px;
    int i, t = -1;

    CHECK(tr_index_build(disc, work, &done, &cancel) == 0 && tr_index_ready() && done == 7);
    CHECK(tr_folder_count() == 2);
    CHECK(!strcmp(tr_folder_at(0)->dir, "LEVELS/levelA1") && tr_folder_at(0)->count == 3);
    CHECK(!strcmp(tr_folder_at(1)->dir, "PLAYERS/WAR") && tr_folder_at(1)->count == 4);
    CHECK(tr_folder_load(1, disc, work, upscaler, models, 2, &step, &steps, &cancel, err, sizeof err) == 0);
    /* The one LEVELS has too is that folder's, not shown here again. */
    CHECK(tr_loaded_folder() == 1 && tr_tex_count() == 4);
    for (i = 0; i < tr_tex_count(); i++)
        if (tr_tex_at(i)->key == pics[5].key)
            t = i;
    CHECK(t >= 0 && !tr_tex_at(t)->opaque && tr_tex_at(t)->w == 128);
    for (i = 0; i < 2; i++) {
        px = tr_preview(t, models[i], work);
        CHECK(px != NULL);
        if (px) {
            const unsigned char *right = px + (512 - 1) * 4;
            CHECK(px[0] == (i ? 255 - pics[5].px[0] : pics[5].px[0]) && px[3] == 255);
            CHECK(right[0] == px[0] && right[3] == 0);
            CHECK((i ? 255 - right[1] : right[1]) < 200); /* its bright green is gone */
        }
    }
    /* Again, with neither the upscaler nor, for the list, the disc. */
    CHECK(tr_folder_load(0, disc, work, "none", models, 2, &step, &steps, &cancel, err, sizeof err) == -1 && err[0]);
    CHECK(tr_index_build("none", work, &done, &cancel) == 0 && tr_folder_count() == 2);
    CHECK(tr_folder_load(1, disc, work, "none", models, 2, &step, &steps, &cancel, err, sizeof err) == 0);
    CHECK(tr_tex_count() == 4 && tr_preview(0, "inverts", work) != NULL);
    tr_folder_free();
    CHECK(tr_tex_count() == 0 && tr_preview(0, "inverts", work) == NULL);
}

/* The upscaler's folder with every model the launcher knows, so a build has
 * nothing to download, and the stand-in's. */
static void make_models(void)
{
    static const char *const names[] = {"realesrgan-x4plus", "realesrgan-x4plus-anime", "realesr-animevideov3-x4",
                                        "ultrasharp-4x", "plain", "inverts", "fails", "needs-default",
                                        "draws-nothing", "loses-alpha"};
    char path[1200];
    size_t i;

    CHECK(tp_install_models(upscaler) == 0); /* the one the launcher carries */
    snprintf(path, sizeof path, "%s/models/pbrify-span-4x.bin", upscaler);
    CHECK(file_is(path, model_pbrify_span_bin, model_pbrify_span_bin_size));
    test_write(path, "an older one", 12); /* an update of the launcher brings its own */
    CHECK(tp_install_models(upscaler) == 0 && file_is(path, model_pbrify_span_bin, model_pbrify_span_bin_size));
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        snprintf(path, sizeof path, "%s/models/%s.param", upscaler, names[i]);
        test_write(path, "x", 1);
        snprintf(path, sizeof path, "%s/models/%s.bin", upscaler, names[i]);
        test_write(path, "x", 1);
    }
    CHECK(tp_upscaler_exe(upscaler)[0] && tp_upscaler_exe(test_root)[0] == 0);
    CHECK(tp_has_model(upscaler, "plain") && tp_has_model(upscaler, "realesr-animevideov3"));
    CHECK(!tp_has_model(upscaler, "no-such-model") && release_complete(upscaler));
}

int main(int argc, char **argv)
{
    int i;

    if (argc < 2) {
        fprintf(stderr, "usage: test_texpack_build <the stand-in upscaler's folder>\n");
        return 2;
    }
    snprintf(upscaler, sizeof upscaler, "%s", argv[1]);
    test_make_root("texpack-build");
    test_setenv("GDL_USER_DIR", test_root);                    /* never the real one */
    test_setenv("GDL_UPSCALER_ZIP", "file:///nothing/to/get"); /* nor the network */
    snprintf(disc, sizeof disc, "%s/disc", test_root);
    snprintf(work, sizeof work, "%s/work", test_root);
    snprintf(out, sizeof out, "%s/hd-textures.gtp", test_root);
    snprintf(out_tmp, sizeof out_tmp, "%s.tmp", out);
    snprintf(my_choices, sizeof my_choices, "%s/hd-textures-choices.txt", test_root);
    stbi_write_png_compression_level = 1;
    stbi_write_force_png_filter = 0;

    make_models();
    test_picks();
    test_marked_file();
    test_long_lines();
    test_borders();
    test_borders_written();
    test_bleed();
    test_half();
    test_sheets();
    test_pack_file();
#ifdef __linux__
    test_disk_full();
#endif
    test_build();
    test_build_fails();
    test_two_lots();
    test_review_choices();
    test_review_agrees();
    test_review_folder();

    for (i = 0; i < 8; i++)
        free(pics[i].px);
    gdl_host_remove_tree(test_root);
    return check_result("texpack_build");
}
