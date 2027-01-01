/* The HD texture picks in hd-textures-choices.txt (texpack_review.c,
 * docs/hd-textures.md) aren't lost or ignored: while another program holds
 * the file, on a full disk, when a file edited by hand names a texture
 * twice or in capitals, and when the folder's model is picked over a
 * built-in line. The next build (texpack_build.c, included to ask its own
 * reader) uses the model the review shows. A list of the disc's folders cut
 * short by a full disk isn't kept.
 *
 * texpack_review.c is included too, so that it only reaches files in the
 * scratch folder (argv[1]), and so that a held file and a full disk can be
 * made up. The disc and the built-in picks are made up as well. */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../texpack_build.c"

#include "launcher_core.h"
#include "texpack_review.h"

#include <stdarg.h>

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

/* ---- the review's files ---- */

static char root[700]; /* the scratch folder */
static int held;       /* another program has the files to itself */
static const char *arrives; /* on a full disk: all that a new file gets */

/* The path, or the end of the test when it is outside the scratch folder:
 * a checkout has a picks file of its own, and so may the player. */
static const char *inside(const char *path)
{
    size_t n = strlen(root);

    if (!n || strncmp(path, root, n) != 0 || path[n] != '/' || strstr(path + n, "..")) {
        fprintf(stderr, "CHECK failed: \"%s\" is outside the test's folder\n", path);
        exit(1);
    }
    return path;
}

static FILE *inside_fopen(const char *path, const char *mode)
{
    FILE *f;

    inside(path);
    if (held && mode[0] == 'r') {
        errno = EACCES;
        return NULL;
    }
    f = fopen(path, mode);
    if (f && arrives && mode[0] == 'w')
        fputs(arrives, f);
    return f;
}

static FILE *inside_open_choices(const char *path)
{
    inside(path);
    if (held) {
        errno = EACCES;
        return NULL;
    }
    return tp_open_choices(path);
}

static int inside_fprintf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    int n;

    if (arrives)
        return -1;
    va_start(ap, fmt);
    n = vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}

/* A write that failed is remembered; closing the file can still work. */
static int inside_ferror(FILE *f)
{
    return arrives || ferror(f);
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

#undef fopen
#undef fprintf
#undef ferror
#undef remove
#define fopen inside_fopen
#define fprintf inside_fprintf
#define ferror inside_ferror
#define remove inside_remove
#define tp_mkdirs inside_mkdirs
#define tp_replace_file inside_replace
#define tp_open_choices inside_open_choices
#define prefix_ieq review_prefix_ieq /* texpack_build.c has one too */
#include "../texpack_review.c"
#undef fopen
#undef fprintf
#undef ferror
#undef remove
#undef tp_mkdirs
#undef tp_replace_file
#undef tp_open_choices
#undef prefix_ieq

/* ---- what is made up ---- */

#define BARK 0x00000000000000a1ull
#define MOSS 0x00000000000000b2ull
#define GLOW 0x00000000000000c3ull /* has a built-in line of its own */
#define LEAF 0x0123456789abcdefull

const unsigned char hd_choices_shipped[] = "* clean\n"
                                           "WOODS/ sharp\n"
                                           "00000000000000c3 soft\n";
const size_t hd_choices_shipped_size = sizeof hd_choices_shipped - 1;
const unsigned char model_pbrify_span_param[] = "x", model_pbrify_span_bin[] = "x";
const size_t model_pbrify_span_param_size = 1, model_pbrify_span_bin_size = 1;

static char user[800], picks[900];

const char *lc_root(void)
{
    return inside(user);
}

const char *lc_user_dir(void)
{
    return inside(user);
}

int tp_disc_walk(const char *disc, TpDiscFn fn, void *u)
{
    static const unsigned char px[4 * 4 * 4] = {0};

    (void)disc;
    if (fn(u, BARK, 4, 4, px, "WOODS/one") || fn(u, MOSS, 4, 4, px, "WOODS/one"))
        return 2;
    fn(u, LEAF, 4, 4, px, "WOODS/two");
    return 3;
}

int tp_disc_folder(const char *disc, const char *dir, TpDiscFn fn, void *u)
{
    (void)disc;
    (void)dir;
    (void)fn;
    (void)u;
    return -1;
}

/* ---- the checks ---- */

/* The player's file is this, and the review has just opened it. */
static void start(const char *text)
{
    FILE *f = fopen(inside(picks), "wb");

    CHECK(f && fputs(text, f) >= 0);
    if (f)
        fclose(f);
    tr_choices_load(picks, tr_shipped());
}

static int file_is(const char *text)
{
    char got[1024], *p;
    FILE *f = fopen(inside(picks), "r");
    size_t n = f ? fread(got, 1, sizeof got - 1, f) : 0;

    if (f)
        fclose(f);
    got[n] = 0;
    while ((p = strchr(got, '\r')) != NULL)
        memmove(p, p + 1, strlen(p));
    return !strcmp(got, text);
}

/* Saved, and the launcher closed and opened again. */
static void save_and_reopen(void)
{
    CHECK(tr_choices_save(picks) == 0);
    tr_choices_load(picks, tr_shipped());
}

/* The review shows this model for the texture, and the next build uses it. */
static void goes(int line, uint64_t key, const char *dir, const char *model)
{
    const char *shown, *built;
    TpBuildOpts o;
    Build b;
    int from, m;

    memset(&o, 0, sizeof o);
    memset(&b, 0, sizeof b);
    o.model = tp_models[0].name;
    o.choices = inside(picks);
    o.choices_base = tr_shipped();
    b.o = &o;
    model_index(&b, o.model);
    load_choices(&b);
    m = choose(&b, key, dir);
    built = m < 0 ? TR_ORIGINAL : b.models[m];
    shown = tr_choice_for(key, dir, &from);
    if (strcmp(shown, model) || strcmp(built, model)) {
        fprintf(stderr, "%s:%d: CHECK failed: the review shows %s, the build uses %s, not %s\n", __FILE__,
                line, shown, built, model);
        failures++;
    }
    free(b.ch);
}
#define GOES(key, dir, model) goes(__LINE__, key, dir, model)

/* Another program holds the file while the review opens. A pick isn't saved
 * over what is in it, and the review is told; once the file can be read,
 * the next save has its picks and all of those made since. */
static void file_held(void)
{
    static const char mine[] = "# mine\n00000000000000a1 soft\n00000000000000b2 clean\n";

    held = 1;
    start(mine);
    tr_pick(LEAF, "WOODS/two", "soft");
    CHECK(tr_choices_save(picks) != 0);
    CHECK(file_is(mine));
    held = 0;
    tr_pick(BARK, "WOODS/one", "clean");
    save_and_reopen();
    GOES(LEAF, "WOODS/two", "soft");
    GOES(BARK, "WOODS/one", "clean");
    GOES(MOSS, "WOODS/one", "clean");
    GOES(GLOW, "WOODS/one", "soft");
}

/* The disk fills up in the middle of a save: it says so, and the file is
 * as it was. */
static void full_disk(void)
{
    static const char mine[] = "00000000000000a1 soft\n00000000000000b2 clean\n";

    start(mine);
    tr_pick(LEAF, "WOODS/two", "soft");
    arrives = "00000000000000a1 so";
    CHECK(tr_choices_save(picks) != 0);
    arrives = NULL;
    CHECK(file_is(mine));
    save_and_reopen();
    GOES(MOSS, "WOODS/one", "clean");
    GOES(LEAF, "WOODS/two", "soft");
}

/* A texture twice in a file edited by hand: the last line counts, and a
 * pick or a clear in the review settles it. */
static void named_twice(void)
{
    start("00000000000000a1 clean\nCAVES/ sharp\n00000000000000a1 soft\n");
    GOES(BARK, "WOODS/one", "soft");
    tr_pick(BARK, "WOODS/one", "clean");
    save_and_reopen();
    GOES(BARK, "WOODS/one", "clean");
    tr_pick(BARK, "WOODS/one", NULL);
    save_and_reopen();
    GOES(BARK, "WOODS/one", "sharp");
    CHECK(file_is("CAVES/ sharp\n"));
}

/* Capitals don't matter in a folder or a key, over a built-in line too. */
static void capitals(void)
{
    start("woods/ soft\n0123456789ABCDEF clean\n");
    GOES(BARK, "WOODS/one", "soft");
    GOES(LEAF, "WOODS/two", "clean");
    tr_choice_set("WOODS/", "clean");
    tr_pick(LEAF, "WOODS/two", "sharp");
    save_and_reopen();
    GOES(BARK, "WOODS/one", "clean");
    GOES(LEAF, "WOODS/two", "sharp");
}

/* The folder's model, clicked or by "Use the folder's", for a texture with
 * a built-in line of its own: it is used. */
static void folders_model(void)
{
    start("");
    GOES(GLOW, "WOODS/one", "soft");
    tr_pick(GLOW, "WOODS/one", "sharp");
    save_and_reopen();
    GOES(GLOW, "WOODS/one", "sharp");

    start("00000000000000c3 clean\n00000000000000a1 clean\n");
    tr_pick(GLOW, "WOODS/one", NULL);
    tr_pick(BARK, "WOODS/one", NULL);
    save_and_reopen();
    GOES(GLOW, "WOODS/one", "sharp");
    GOES(BARK, "WOODS/one", "sharp");
    CHECK(file_is("00000000000000c3 sharp\n")); /* BARK needs no line for it */
}

/* The disk fills up while the disc's folders are listed: the next start
 * reads the disc again and has them all. */
static void folder_list(void)
{
    volatile int done = 0, cancel = 0;
    char work[800];

    snprintf(work, sizeof work, "%s/work", root);
    arrives = "00000000000000a1 4 4 WOODS/one\n";
    CHECK(tr_index_build("disc", work, &done, &cancel) == 0);
    arrives = NULL;
    CHECK(tr_folder_count() == 2);
    CHECK(tr_index_build("disc", work, &done, &cancel) == 0);
    CHECK(tr_folder_count() == 2);
}

int main(int argc, char **argv)
{
    char *p;

    if (argc < 2) {
        fprintf(stderr, "test_hd_picks <scratch folder>\n");
        return 1;
    }
    snprintf(root, sizeof root, "%.600s/run", argv[1]);
    for (p = root; *p; p++)
        if (*p == '\\')
            *p = '/';
    snprintf(user, sizeof user, "%s/user", root);
    snprintf(picks, sizeof picks, "%s/hd-textures-choices.txt", user);
    tp_dir_delete(root);
    tp_mkdirs(user);

    file_held();
    full_disk();
    named_twice();
    capitals();
    folders_model();
    folder_list();

    tp_dir_delete(root);
    if (failures)
        return 1;
    printf("hd_picks: ok\n");
    return 0;
}
