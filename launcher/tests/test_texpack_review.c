/* The HD texture review's picks (texpack_review.c, docs/hd-textures.md):
 * a player picks a model for a picture or a whole folder, and the next
 * build uses it. Picks survive closing the launcher, a file edited by hand
 * and a save that fails; the player's win over the built-in ones; the
 * review shows the model the build will really use (texpack_build.c is
 * included below to ask its own reader of the file); and a folder shows
 * its own pictures, each with its own previews.
 *
 * Made up here: the disc (tp_disc_walk, tp_disc_folder), a few folders of
 * tiny coloured pictures; the upscaler (tp_upscale_dir), which enlarges
 * without smoothing and marks the picture with its model; the picks built
 * into the launcher; and the launcher's folders (lc_root, lc_user_dir).
 * texpack_review.c is included too, so that every file it opens, writes or
 * deletes is checked first to be in the test's own folder (inside). */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define tp_upscale_dir real_upscale_dir /* starts a program: never here */
#include "../texpack_build.c"
#undef tp_upscale_dir
int tp_upscale_dir(const char *upscaler_dir, const char *model, const char *in, const char *out,
                   const char *log, volatile int *cancel);

#include "launcher_core.h"
#include "texpack_review.h"

#include "lc_test.h"

/* ---- the review's files: only in the test's folder ---- */

/* The path, or the end of the test when it is anywhere else, so that no
 * broken line can reach a real picks file: a checkout has one, and so may
 * the player. */
static const char *inside(const char *path)
{
    size_t n = strlen(lt_root);

    if (!n || strncmp(path, lt_root, n) != 0 || path[n] != '/' || strstr(path + n, "..")) {
        fprintf(stderr, "CHECK failed: the review went for \"%s\", outside the test's folder\n", path);
        exit(1);
    }
    return path;
}

static FILE *inside_fopen(const char *path, const char *mode)
{
    return fopen(inside(path), mode);
}

static int inside_remove(const char *path)
{
    return remove(inside(path));
}

static void inside_mkdirs(const char *path)
{
    tp_mkdirs(inside(path));
}

static int inside_replace(const char *tmp, const char *path)
{
    return tp_replace_file(inside(tmp), inside(path));
}

static int inside_delete(const char *dir)
{
    return tp_dir_delete(inside(dir));
}

static int inside_prep(const char *dir, uint64_t key, const unsigned char *rgba, int w, int h, int opaque)
{
    return tp_write_prep(inside(dir), key, rgba, w, h, opaque);
}

#define fopen inside_fopen
#define remove inside_remove
#define tp_mkdirs inside_mkdirs
#define tp_replace_file inside_replace
#define tp_dir_delete inside_delete
#define tp_write_prep inside_prep
#define prefix_ieq review_prefix_ieq /* texpack_build.c has one too */
#include "../texpack_review.c"
#undef fopen
#undef remove
#undef tp_mkdirs
#undef tp_replace_file
#undef tp_dir_delete
#undef tp_write_prep
#undef prefix_ieq

#define SHARP "ultrasharp-4x"
#define CLEAN "realesrgan-x4plus"
#define ANIME "realesrgan-x4plus-anime"
#define SOFT "realesr-animevideov3"

/* The made-up pictures' keys. */
#define BARK 0x00000000000000a1ull
#define MOSS 0x00000000000000b2ull
#define GLOW 0x00000000000000c3ull /* see-through */
#define LEAF 0x0123456789abcdefull
#define SIGN 0xfedcba9876543210ull /* at the disc's top, in no folder */
#define ROCK 0x5000000000000000ull /* and the 9 after it */
#define GONE 0xffffffffffffffffull /* not on this disc */
#define ROCKS 10

/* ---- what the launcher has built in ---- */

const unsigned char hd_choices_shipped[] = "# Made-up picks.\n"
                                           "* " CLEAN "\n"
                                           "\n"
                                           "WOODS/ " SHARP "\n"
                                           "00000000000000c3 " SOFT "\n"
                                           "00000000000000b2 original\n";
const size_t hd_choices_shipped_size = sizeof hd_choices_shipped - 1;
const unsigned char model_pbrify_span_param[] = "x", model_pbrify_span_bin[] = "x";
const size_t model_pbrify_span_param_size = 1, model_pbrify_span_bin_size = 1;

static char checkout[LT_PATH], user[LT_PATH], work[LT_PATH];

const char *lc_root(void)
{
    return inside(checkout);
}

const char *lc_user_dir(void)
{
    return inside(user);
}

/* ---- the disc ---- */

static struct Pic {
    const char *dir;
    uint64_t key;
    int w, h, clear; /* clear: its left half is see-through */
    unsigned char *px;
} pics[32];
static int npics, walks, stop_after;
static volatile int cancel;

static void add_pic(const char *dir, uint64_t key, int w, int h, int clear)
{
    struct Pic *p = &pics[npics++];
    int x, y, c = (int)(key % 23);

    p->dir = dir;
    p->key = key;
    p->w = w;
    p->h = h;
    p->clear = clear;
    p->px = (unsigned char *)malloc((size_t)w * h * 4);
    if (!p->px)
        exit(1);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            unsigned char *d = p->px + (y * w + x) * 4;
            d[0] = (unsigned char)(c * 9 + x);
            d[1] = (unsigned char)(200 - c * 7 - y);
            d[2] = 0;
            d[3] = (unsigned char)(clear && x < w / 2 ? 0 : 255);
        }
}

static void make_disc(void)
{
    int i;

    add_pic("", SIGN, 8, 8, 0);
    add_pic("WOODS/path1", BARK, 8, 8, 0);
    add_pic("WOODS/path1", MOSS, 16, 8, 0);
    add_pic("WOODS/path1", BARK, 8, 8, 0); /* used twice there */
    add_pic("WOODS/path1", GLOW, 8, 8, 1);
    add_pic("WOODS/path2", MOSS, 16, 8, 0); /* path1's */
    add_pic("WOODS/path2", LEAF, 8, 16, 0);
    add_pic("CAVES/old", LEAF, 8, 16, 0); /* nothing of its own */
    for (i = 0; i < ROCKS; i++)
        add_pic("CAVES/deep", ROCK + (uint64_t)i, 8, 8, 0);
}

int tp_disc_walk(const char *disc, TpDiscFn fn, void *u)
{
    int i, k, n = 0;

    walks++;
    if (strcmp(disc, "disc") != 0)
        return -1;
    for (i = 0; i < npics; i++) {
        for (k = 0; k < i && pics[k].key != pics[i].key; k++)
            ;
        if (k < i)
            continue;
        n++;
        if (n == stop_after)
            cancel = 1;
        if (fn(u, pics[i].key, pics[i].w, pics[i].h, pics[i].px, pics[i].dir))
            break;
    }
    return n;
}

int tp_disc_folder(const char *disc, const char *dir, TpDiscFn fn, void *u)
{
    int i, n = 0;

    if (strcmp(disc, "disc") != 0)
        return -1;
    for (i = 0; i < npics; i++)
        if (!strcmp(pics[i].dir, dir)) {
            n++;
            if (fn(u, pics[i].key, pics[i].w, pics[i].h, pics[i].px, dir))
                break;
        }
    return n ? n : -1;
}

/* ---- the upscaler ---- */

static const char *const models[] = {SHARP, CLEAN, SOFT};
#define NMODELS 3

static int runs, up_fails, up_stops; /* the run that fails or is stopped after one picture, from 1 */
static uint64_t up_loses;            /* a picture that doesn't come out */

static int mark_of(const char *model)
{
    int i;
    for (i = 0; i < NMODELS && strcmp(models[i], model) != 0; i++)
        ;
    return 60 + i * 50;
}

int tp_upscale_dir(const char *upscaler_dir, const char *model, const char *in, const char *out,
                   const char *log, volatile int *stop)
{
    int i, pass;

    (void)upscaler_dir;
    (void)log;
    runs++;
    for (pass = 0; pass < 2; pass++)
        for (i = 0; i < npics; i++) {
            char from[LT_PATH], to[LT_PATH];
            unsigned char *s, *d;
            int w, h, n, x, y;

            snprintf(from, sizeof from, "%.900s/%s/%016llx.png", in, pass ? "a" : "rgb",
                     (unsigned long long)pics[i].key);
            if (pics[i].key == up_loses || (s = stbi_load(from, &w, &h, &n, 3)) == NULL)
                continue;
            d = (unsigned char *)malloc((size_t)w * h * 16 * 3);
            for (y = 0; d && y < h * 4; y++)
                for (x = 0; x < w * 4; x++) {
                    memcpy(d + (y * w * 4 + x) * 3, s + (y / 4 * w + x / 4) * 3, 3);
                    if (!pass)
                        d[(y * w * 4 + x) * 3 + 2] = (unsigned char)mark_of(model);
                }
            snprintf(to, sizeof to, "%.900s/%s", inside(out), pass ? "a" : "rgb");
            lt_mkdirs(to);
            snprintf(to, sizeof to, "%.900s/%s/%016llx.png", out, pass ? "a" : "rgb",
                     (unsigned long long)pics[i].key);
            CHECK(d && stbi_write_png(to, w * 4, h * 4, 3, d, w * 4 * 3));
            free(d);
            stbi_image_free(s);
            if (runs == up_fails)
                return -1;
            if (runs == up_stops) {
                *stop = 1;
                return 1;
            }
        }
    return 0;
}

/* ---- the picks ---- */

static char picks[LT_PATH]; /* the player's file */

/* A picture's line in the file. Good until 8 more calls. */
static const char *id(uint64_t key)
{
    static char ring[8][24];
    static int at;

    at = (at + 1) % 8;
    snprintf(ring[at], sizeof ring[at], "%016llx", (unsigned long long)key);
    return ring[at];
}

/* The launcher closed and opened again: nothing is left but the file. */
static void reopen(void)
{
    tr_choices_load(lt_path("none/none.txt"), NULL);
    CHECK(tr_choice_get("*") == NULL);
    tr_choices_load(picks, tr_shipped());
}

static void save(void)
{
    CHECK_INT(tr_choices_save(picks), 0);
}

/* The player's file, with one kind of line end. */
static const char *file_text(void)
{
    static char out[64 * 1024];
    const char *s = lt_read(picks);
    size_t n = 0;

    for (; *s && n < sizeof out - 1; s++)
        if (*s != '\r')
            out[n++] = *s;
    out[n] = 0;
    return out;
}

/* The model the next build gives a picture, as it reads the file itself. */
static const char *build_gives(uint64_t key, const char *dir, const char *base)
{
    static char name[64];
    TpBuildOpts o;
    Build b;
    int m;

    memset(&o, 0, sizeof o);
    memset(&b, 0, sizeof b);
    o.model = tp_models[0].name;
    o.choices = picks;
    o.choices_base = base;
    b.o = &o;
    model_index(&b, o.model);
    load_choices(&b);
    m = choose(&b, key, dir);
    snprintf(name, sizeof name, "%s", m < 0 ? TR_ORIGINAL : b.models[m]);
    free(b.ch);
    return name;
}

enum { DEFAULT, OWN, FOLDER }; /* tr_choice_for's from: what the review says about a pick */

/* The review shows this model for the picture, and the build uses it. */
static void goes(int line, uint64_t key, const char *dir, const char *model, int from)
{
    int f = -1;
    const char *shown = tr_choice_for(key, dir, &f), *built = build_gives(key, dir, tr_shipped());

    if (strcmp(shown, model) || strcmp(built, model) || f != from) {
        fprintf(stderr, "%s:%d: CHECK failed: %s in \"%s\": ", __FILE__, line, id(key), dir);
        fprintf(stderr, "the review shows %s (%d), the build uses %s, not %s (%d)\n", shown, f, built,
                model, from);
        lt_failures++;
    }
}
#define GOES(key, dir, model, from) goes(__LINE__, key, dir, model, from)

/* With no file of the player's, everything goes by the built-in picks. */
static void built_in_picks(void)
{
    lt_remove(picks);
    reopen();
    GOES(SIGN, "", CLEAN, DEFAULT);
    GOES(ROCK, "CAVES/deep", CLEAN, DEFAULT);
    GOES(BARK, "WOODS/path1", SHARP, FOLDER);
    GOES(GLOW, "WOODS/path1", SOFT, OWN);
    GOES(MOSS, "WOODS/path1", TR_ORIGINAL, OWN);
}

static void picks_are_kept(void)
{
    lt_remove(picks);
    reopen();
    tr_choice_set(id(BARK), ANIME);
    tr_choice_set(id(MOSS), CLEAN);
    tr_choice_set(id(LEAF), TR_ORIGINAL);
    tr_choice_set("CAVES/deep/", SOFT);
    tr_choice_set("/", ANIME); /* the pictures at the disc's top */
    save();
    CHECK(!lt_exists(lt_path("user/hd-textures-choices.txt.tmp")));
    reopen();
    GOES(BARK, "WOODS/path1", ANIME, OWN);
    GOES(MOSS, "WOODS/path1", CLEAN, OWN); /* over the built-in one */
    GOES(LEAF, "WOODS/path2", TR_ORIGINAL, OWN);
    GOES(ROCK, "CAVES/deep", SOFT, FOLDER);
    GOES(SIGN, "", ANIME, FOLDER);
    GOES(0x77, "CAVES/old", CLEAN, DEFAULT);
    GOES(GLOW, "WOODS/path1", SOFT, OWN);

    /* The default, and a folder over a folder. */
    tr_choice_set("/", NULL);
    tr_choice_set("*", SOFT);
    tr_choice_set("WOODS/path2/", CLEAN);
    tr_choice_set(id(LEAF), NULL);
    save();
    reopen();
    GOES(SIGN, "", SOFT, DEFAULT);
    GOES(LEAF, "WOODS/path2", CLEAN, FOLDER);
    GOES(0x77, "WOODS/path3", SHARP, FOLDER);
    GOES(BARK, "WOODS/path1", ANIME, OWN);

    /* Only the player's own are in their file, so new built-in picks in a
     * later launcher still reach them. */
    CHECK(strstr(file_text(), id(GLOW)) == NULL);
    CHECK(strstr(file_text(), "WOODS/ ") == NULL);
}

static void change_and_clear(void)
{
    lt_remove(picks);
    reopen();
    tr_choice_set(id(BARK), ANIME);
    tr_choice_set(id(MOSS), CLEAN);
    tr_choice_set("WOODS/path1/", SOFT);
    tr_choice_set(id(LEAF), SOFT);
    save();
    reopen();
    tr_choice_set(id(MOSS), SHARP); /* another thought */
    save();
    reopen();
    GOES(MOSS, "WOODS/path1", SHARP, OWN);
    GOES(BARK, "WOODS/path1", ANIME, OWN);

    tr_choice_set(id(MOSS), NULL); /* the middle one: the built-in pick is back */
    save();
    reopen();
    GOES(MOSS, "WOODS/path1", TR_ORIGINAL, OWN);
    GOES(BARK, "WOODS/path1", ANIME, OWN);
    GOES(LEAF, "WOODS/path2", SOFT, OWN);
    GOES(0x77, "WOODS/path1", SOFT, FOLDER);

    tr_choice_set(id(LEAF), NULL); /* the last one */
    tr_choice_set(id(ROCK), NULL); /* never picked */
    save();
    reopen();
    GOES(LEAF, "WOODS/path2", SHARP, FOLDER);
    GOES(BARK, "WOODS/path1", ANIME, OWN);

    tr_choice_set(id(BARK), NULL);
    tr_choice_set("WOODS/path1/", NULL);
    save();
    reopen();
    GOES(BARK, "WOODS/path1", SHARP, FOLDER);
    GOES(GLOW, "WOODS/path1", SOFT, OWN);
}

/* An hour of picking: every one comes back as it was made. */
static void many_picks(void)
{
    static const char *const m[] = {SHARP, CLEAN, ANIME, SOFT, TR_ORIGINAL};
    int i, from, wrong = 0, lost = 0;

    lt_remove(picks);
    reopen();
    for (i = 0; i < 700; i++)
        tr_choice_set(id(ROCK + (uint64_t)i * 977), m[i % 5]);
    save();
    reopen();
    for (i = 0; i < 700; i++) {
        const char *got = tr_choice_for(ROCK + (uint64_t)i * 977, "CAVES/deep", &from);
        lost += from != OWN;
        wrong += strcmp(got, m[i % 5]) != 0;
    }
    CHECK_INT(lost, 0);
    CHECK_INT(wrong, 0);
}

/* A file written by hand on Windows: notes, blank lines, extra spaces, a
 * picture and a folder this disc doesn't have, a model of the player's
 * own, half a line, and no line end after the last pick. */
static void edited_by_hand(void)
{
    lt_write(picks, "# My picks. Keep: rocks look best soft\r\n"
                    "\r\n"
                    "* " SHARP "\r\n"
                    "ffffffffffffffff " ANIME "\r\n"
                    "   \r\n"
                    "OCEAN/reef/ " ANIME "\r\n"
                    "\t00000000000000a1 \t " SOFT "  \r\n"
                    "WOODS/path2/ my-own-model\r\n"
                    "CAVES/deep/ " ANIME "\r\n"
                    "# the other caves\r\n"
                    "00000000000000b2\r\n"
                    "CAVES/ " SOFT);
    reopen();
    GOES(SIGN, "", SHARP, DEFAULT);
    GOES(GONE, "WOODS/path1", ANIME, OWN);
    GOES(BARK, "WOODS/path1", SOFT, OWN);
    GOES(LEAF, "WOODS/path2", "my-own-model", FOLDER);
    GOES(MOSS, "WOODS/path1", TR_ORIGINAL, OWN); /* half a line changes nothing */
    GOES(ROCK, "CAVES/deep", ANIME, FOLDER);
    GOES(0x77, "CAVES/old", SOFT, FOLDER);

    /* One more pick in the review: all of it is still there. */
    tr_choice_set(id(ROCK), CLEAN);
    save();
    reopen();
    GOES(SIGN, "", SHARP, DEFAULT);
    GOES(GONE, "WOODS/path1", ANIME, OWN);
    GOES(BARK, "WOODS/path1", SOFT, OWN);
    GOES(LEAF, "WOODS/path2", "my-own-model", FOLDER);
    GOES(ROCK, "CAVES/deep", CLEAN, OWN);
    GOES(ROCK + 1, "CAVES/deep", ANIME, FOLDER);
    GOES(0x77, "CAVES/old", SOFT, FOLDER);
    CHECK_HAS(file_text(), "# My picks. Keep: rocks look best soft\n\n* " SHARP "\n");
    CHECK_HAS(file_text(), "OCEAN/reef/ " ANIME "\n");
    CHECK_HAS(file_text(), "\n# the other caves\n00000000000000b2\nCAVES/ " SOFT "\n");
}

/* A save that fails says so and leaves the file as it was, and the picks
 * are still there to save once it can be written. */
static void save_fails(void)
{
    char before[2048];

    lt_remove(picks);
    reopen();
    tr_choice_set(id(BARK), ANIME);
    tr_choice_set(id(LEAF), SOFT);
    save();
    snprintf(before, sizeof before, "%s", file_text());

    lt_mkdirs(lt_path("user/hd-textures-choices.txt.tmp/in-the-way"));
    tr_choice_set(id(ROCK), SHARP);
    CHECK(tr_choices_save(picks) != 0);
    CHECK_STR(file_text(), before);
    lt_remove(lt_path("user/hd-textures-choices.txt.tmp"));
    save();
    reopen();
    GOES(BARK, "WOODS/path1", ANIME, OWN);
    GOES(LEAF, "WOODS/path2", SOFT, OWN);
    GOES(ROCK, "CAVES/deep", SHARP, OWN);

    /* No settings folder, and a folder where the file should be. */
    CHECK(tr_choices_save(lt_path("no-such-folder/picks.txt")) != 0);
    lt_mkdirs(lt_path("taken/picks.txt/in-the-way"));
    CHECK(tr_choices_save(lt_path("taken/picks.txt")) != 0);
}

/* Where picks go: the player's own file, or with --dev in a checkout the
 * built-in file itself, which keeps its notes and the order of its lines. */
static void whose_file(void)
{
    int shipped = -1;
    char dev[LT_PATH];

    CHECK_STR(tr_choices_target(0, &shipped), lt_path("user/hd-textures-choices.txt"));
    CHECK_INT(shipped, 0);
    CHECK_STR(tr_choices_target(1, &shipped), lt_path("user/hd-textures-choices.txt"));
    CHECK_INT(shipped, 0);

    snprintf(dev, sizeof dev, "%s", lt_path("checkout/launcher/hd-textures-choices.txt"));
    lt_write(dev, (const char *)hd_choices_shipped);
    CHECK_STR(tr_choices_target(0, &shipped), lt_path("user/hd-textures-choices.txt"));
    CHECK_INT(shipped, 0);
    CHECK_STR(tr_choices_target(1, &shipped), dev);
    CHECK_INT(shipped, 1);

    snprintf(picks, sizeof picks, "%s", dev);
    tr_choices_load(picks, NULL);
    tr_choice_set(id(GLOW), SHARP);
    tr_choice_set(id(ROCK), SOFT);
    save();
    CHECK_STR(file_text(), "# Made-up picks.\n"
                           "* " CLEAN "\n"
                           "\n"
                           "WOODS/ " SHARP "\n"
                           "00000000000000c3 " SHARP "\n"
                           "00000000000000b2 original\n"
                           "5000000000000000 " SOFT "\n");
    snprintf(picks, sizeof picks, "%s", lt_path("user/hd-textures-choices.txt"));
}

/* Long names and names in other alphabets. */
static void odd_names(void)
{
    static const char name[] = "WOODS/\xc3\xa9t\xc3\xa9_\xe6\xa3\xae";
    char deep[96], line[128];

    snprintf(deep, sizeof deep, "WOODS/%080d", 7);
    lt_remove(picks);
    reopen();
    snprintf(line, sizeof line, "%s/", deep);
    tr_choice_set(line, ANIME);
    snprintf(line, sizeof line, "%s/", name);
    tr_choice_set(line, SOFT);
    save();
    reopen();
    GOES(0x77, deep, ANIME, FOLDER);
    GOES(0x77, name, SOFT, FOLDER);
    GOES(0x77, "WOODS/path1", SHARP, FOLDER);
    GOES(0x77, "woods/PATH1", SHARP, FOLDER); /* a copied disc may change the case */
    GOES(0x77, "WOODSHED", CLEAN, DEFAULT);
}

/* ---- the disc's folders ---- */

static int folder_index(const char *dir)
{
    int i;
    for (i = 0; i < tr_folder_count(); i++)
        if (!strcmp(tr_folder_at(i)->dir, dir))
            return i;
    fprintf(stderr, "CHECK failed: the review has no folder \"%s\"\n", dir);
    lt_failures++;
    return -1;
}

static void check_folders(void)
{
    CHECK(tr_index_ready());
    CHECK_INT(tr_folder_count(), 4); /* CAVES/old has nothing of its own */
    if (tr_folder_count() != 4)
        return;
    CHECK_STR(tr_folder_at(0)->dir, "");
    CHECK_INT(tr_folder_at(0)->count, 1);
    CHECK_STR(tr_folder_at(1)->dir, "WOODS/path1");
    CHECK_INT(tr_folder_at(1)->count, 3);
    CHECK_STR(tr_folder_at(2)->dir, "WOODS/path2");
    CHECK_INT(tr_folder_at(2)->count, 1);
    CHECK_STR(tr_folder_at(3)->dir, "CAVES/deep");
    CHECK_INT(tr_folder_at(3)->count, ROCKS);
    CHECK(tr_folder_at(4) == NULL); /* past both ends */
    CHECK(tr_folder_at(-1) == NULL);
}

static void disc_folders(void)
{
    volatile int done = 0;

    CHECK_INT(tr_folder_count(), 0);
    CHECK_INT(tr_index_build("no disc", work, &done, &cancel), -1);
    CHECK(!tr_index_ready());

    /* Stopped half way: nothing of it is taken for the whole disc. */
    stop_after = 4;
    CHECK_INT(tr_index_build("disc", work, &done, &cancel), -1);
    CHECK(!tr_index_ready());
    CHECK_INT(tr_folder_count(), 0);
    CHECK(tr_folder_at(0) == NULL);
    stop_after = cancel = 0;

    CHECK_INT(tr_index_build("disc", work, &done, &cancel), 0);
    CHECK_INT(done, 5 + ROCKS);
    check_folders();

    /* The next time the launcher opens: from its own list, at once. */
    walks = 0;
    CHECK_INT(tr_index_build("disc", work, &done, &cancel), 0);
    CHECK_INT(walks, 0);
    check_folders();
}

/* ---- a folder's pictures ---- */

static volatile int step, steps;
static char err[512];

static int load(const char *dir)
{
    err[0] = 0;
    return tr_folder_load(folder_index(dir), "disc", work, "upscaler", models, NMODELS, &step, &steps, &cancel,
                          err, sizeof err);
}

/* The loaded folder's t'th picture is this one, and each model's preview is
 * this picture four times as big, by that model. */
static void check_picture(int t, uint64_t key)
{
    const TrTex *x = tr_tex_at(t);
    const struct Pic *p = pics;
    int m, i, wrong = 0;

    while (p->key != key)
        p++;
    CHECK(x != NULL);
    if (!x)
        return;
    CHECK_STR(id(x->key), id(key));
    CHECK_INT(x->w, p->w);
    CHECK_INT(x->h, p->h);
    CHECK_INT(x->opaque, !p->clear);
    if (x->key != key)
        return;
    CHECK(x->orig && memcmp(x->orig, p->px, (size_t)p->w * p->h * 4) == 0);
    for (m = 0; m < NMODELS; m++) {
        const unsigned char *big = tr_preview(t, models[m], work);
        CHECK(big != NULL);
        for (i = 0; big && i < p->w * p->h * 16; i++) {
            const unsigned char *s = p->px + (i / (p->w * 4) / 4 * p->w + i % (p->w * 4) / 4) * 4;
            const unsigned char *d = big + i * 4;
            wrong += d[3] != s[3] || (s[3] && (d[0] != s[0] || d[1] != s[1] || d[2] != mark_of(models[m])));
        }
    }
    CHECK_INT(wrong, 0);
}

static void check_path1(void)
{
    CHECK_INT(tr_loaded_folder(), folder_index("WOODS/path1"));
    CHECK_INT(tr_tex_count(), 3); /* BARK once, though it is used twice */
    check_picture(0, BARK);
    check_picture(1, MOSS);
    check_picture(2, GLOW);
    CHECK(tr_tex_at(3) == NULL);
    CHECK(tr_tex_at(-1) == NULL);
}

static void nothing_loaded(void)
{
    CHECK_INT(tr_loaded_folder(), -1);
    CHECK_INT(tr_tex_count(), 0);
    CHECK(tr_tex_at(0) == NULL);
    CHECK(tr_preview(0, SHARP, work) == NULL);
}

static void folder_pictures(void)
{
    int i, k;

    /* Stopped in the second model: nothing half made is shown, and the
     * first model's half minute isn't spent again. */
    runs = 0;
    up_stops = 2;
    CHECK_INT(load("WOODS/path1"), 1);
    nothing_loaded();
    up_stops = cancel = 0;
    runs = 0;
    CHECK_INT(load("WOODS/path1"), 0);
    CHECK_INT(runs, NMODELS - 1);
    CHECK_INT(step, steps);
    check_path1();
    CHECK(tr_preview(0, ANIME, work) == NULL); /* never made */

    /* Again: at once. */
    runs = 0;
    CHECK_INT(load("WOODS/path1"), 0);
    CHECK_INT(runs, 0);
    check_path1();

    /* A folder shows the pictures the build counts as its own. */
    CHECK_INT(load("WOODS/path2"), 0);
    CHECK_INT(tr_tex_count(), 1);
    check_picture(0, LEAF);
    CHECK_INT(load(""), 0);
    CHECK_INT(tr_tex_count(), 1);
    check_picture(0, SIGN);

    /* More previews than are kept in memory, there and back. */
    CHECK_INT(load("CAVES/deep"), 0);
    CHECK_INT(tr_tex_count(), ROCKS);
    for (k = 0; k < 2; k++)
        for (i = 0; i < ROCKS; i++)
            check_picture(i, ROCK + (uint64_t)i);
    tr_folder_free();
    nothing_loaded();
}

/* The upscaler fails, or a picture doesn't come out: the player is told
 * where, and the next try makes the previews again. */
static void upscaler_fails(void)
{
    lt_remove(lt_path("work/review/WOODS_path1"));
    lt_remove(lt_path("work/review/WOODS_path2"));
    runs = 0;
    up_fails = 1;
    CHECK_INT(load("WOODS/path2"), -1);
    CHECK_HAS(err, "WOODS/path2");
    CHECK_HAS(err, SHARP);
    nothing_loaded();
    up_fails = 0;

    up_loses = GLOW;
    CHECK_INT(load("WOODS/path1"), -1);
    CHECK_HAS(err, "WOODS/path1");
    nothing_loaded();
    up_loses = 0;

    runs = 0;
    CHECK_INT(load("WOODS/path1"), 0);
    CHECK_INT(runs, NMODELS);
    check_path1();
    CHECK_INT(load("WOODS/path2"), 0);
    check_picture(0, LEAF);

    CHECK_INT(tr_folder_load(99, "disc", work, "upscaler", models, NMODELS, &step, &steps, &cancel, err,
                             sizeof err),
              -1);
    CHECK(err[0] != 0);
    nothing_loaded();
}

int main(int argc, char **argv)
{
    int i;

    lt_begin(argc, argv, "texpack_review");
    snprintf(checkout, sizeof checkout, "%s", lt_path("checkout"));
    snprintf(user, sizeof user, "%s", lt_path("user"));
    snprintf(work, sizeof work, "%s", lt_path("work"));
    snprintf(picks, sizeof picks, "%s", lt_path("user/hd-textures-choices.txt"));
    lt_mkdirs(user);
    make_disc();

    built_in_picks();
    picks_are_kept();
    change_and_clear();
    many_picks();
    edited_by_hand();
    save_fails();
    whose_file();
    odd_names();
    disc_folders();
    folder_pictures();
    upscaler_fails();

    tr_folder_free();
    for (i = 0; i < npics; i++)
        free(pics[i].px);
    return lt_end("texpack_review");
}
