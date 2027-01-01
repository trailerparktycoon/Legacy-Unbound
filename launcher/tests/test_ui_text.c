/* The words on every page: ui_font.c's wrap, cut, width and centring, and
 * ui_notes.c's "What's new" box. No sentence loses a word, no line is wider
 * than its box, the height given is the height drawn, cut names and paths
 * keep whole characters, broken UTF-8 is never read past its end, and the
 * notes scroll from their first line to their last inside their box. Drawn
 * with the real fonts into a buffer; read back from the words log and the
 * pixels. Nothing is replaced. */
#include "lc_test.h"

#include "gdl_update.h"
#include "ui_font.h"
#include "ui_notes.h"

#define W 960
#define H 600
#define BACK UI_RGB(10, 10, 20)
#define INK UI_RGB(240, 240, 240)
#define HEAD UI_RGB(255, 200, 0)
#define MARK UI_RGB(0, 255, 0)
#define BAR UI_RGB(0, 0, 255)
#define AROUND UI_RGB(120, 0, 60)
#define MAX_LINES 1024

static uint32_t px[W * H], px2[W * H];
static UiCanvas cv;

/* ---- what was drawn ---- */

static char drawn[64 * 1024], joined[64 * 1024], *line[MAX_LINES];
static int nlines;
static FILE *words_log; /* open all along: opening it for each check took seconds */
static long words_from;

/* Strings drawn from here on count. */
static void mark(void)
{
    fseek(words_log, 0, SEEK_END);
    words_from = ftell(words_log);
}

/* The strings drawn since mark(), one by one in line[]. Returns them with a
 * space between two, so a wrapped sentence reads as one. */
static const char *words(void)
{
    size_t n, k = 0;
    char *p, *end;

    fseek(words_log, words_from, SEEK_SET);
    n = fread(drawn, 1, sizeof drawn - 1, words_log);
    drawn[n] = joined[0] = 0;
    nlines = 0;
    for (p = drawn; nlines < MAX_LINES && (end = strchr(p, '\n')) != NULL; p = end + 1) {
        *end = 0;
        if (strncmp(p, "text ", 5) != 0)
            continue;
        line[nlines++] = p + 5;
        k += (size_t)snprintf(joined + k, sizeof joined - k, "%s%s", k ? " " : "", p + 5);
    }
    return joined;
}

/* The same letters in the same order, wherever the spaces and line breaks
 * went. */
static int same_letters(const char *a, const char *b)
{
    for (;;) {
        while (*a == ' ' || *a == '\n')
            a++;
        while (*b == ' ' || *b == '\n')
            b++;
        if (*a != *b)
            return 0;
        if (!*a)
            return 1;
        a++;
        b++;
    }
}

static void canvas(float scale, uint32_t color)
{
    if (cv.scale != scale)
        ui_font_flush();
    ui_canvas_init(&cv, px, W, H, scale);
    ui_clear(&cv, color);
}

/* Pixels of [x0, x1) x [y0, y1) that aren't color. */
static int not_color(int x0, int y0, int x1, int y1, uint32_t color)
{
    int x, y, n = 0;

    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            n += px[y * W + x] != color;
    return n;
}

/* A pixel drawn in color on BACK, all or nearly all of it: a letter's thin
 * strokes are never full. */
static int is_color(uint32_t p, uint32_t color)
{
    int s, off = 0, all = 0;

    for (s = 0; s < 24; s += 8) {
        int want = (int)((color >> s) & 0xFF);
        off += abs((int)((p >> s) & 0xFF) - want);
        all += abs((int)((BACK >> s) & 0xFF) - want);
    }
    return off * 4 < all;
}

static int count_color(int x0, int y0, int x1, int y1, uint32_t color)
{
    int x, y, n = 0;

    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            n += is_color(px[y * W + x], color);
    return n;
}

/* Pixels of two pictures that a player could tell apart: the same shape a
 * whole number of lines lower may round a step off at its edge. */
static int differs(uint32_t a, uint32_t b)
{
    int s, d = 0;

    for (s = 0; s < 24; s += 8)
        d += abs((int)((a >> s) & 0xFF) - (int)((b >> s) & 0xFF));
    return d > 24;
}

typedef struct Box {
    int x0, y0, x1, y1;
} Box;

/* The smallest box around everything drawn on color; all 0 when nothing. */
static Box ink_box(uint32_t color)
{
    Box b = {W, H, 0, 0};
    int x, y;

    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            if (px[y * W + x] != color) {
                b.x0 = x < b.x0 ? x : b.x0;
                b.y0 = y < b.y0 ? y : b.y0;
                b.x1 = x + 1 > b.x1 ? x + 1 : b.x1;
                b.y1 = y + 1 > b.y1 ? y + 1 : b.y1;
            }
    if (b.x1 == 0)
        b.x0 = b.y0 = 0;
    return b;
}

static float width(int face, float size, const char *s)
{
    return ui_text_width(&cv, face, size, s);
}

/* Every character is whole: a lead byte with all of its followers. */
static int whole_utf8(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;

    while (*p) {
        int more = *p < 0x80 ? 0 : *p < 0xC2 ? -1 : *p < 0xE0 ? 1 : *p < 0xF0 ? 2 : *p < 0xF5 ? 3 : -1;
        if (more < 0)
            return 0;
        for (p++; more > 0; more--, p++)
            if ((*p & 0xC0) != 0x80)
                return 0;
    }
    return 1;
}

/* s in a block of exactly its size, so the address checker sees a read
 * past its end. */
static char *exact(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = malloc(n);

    if (!p)
        exit(1);
    memcpy(p, s, n);
    return p;
}

/* ---- a sentence in a box (ui_text_wrap) ---- */

static const char sentence[] =
    "The new version downloads next to this one and is checked against the release's SHA256SUMS; then it "
    "replaces this one and the game starts again. Your saves and settings stay as they are.";

/* Every word once and in order, no line wider than the box, no line broken
 * before it has to be, and the height is that of the lines. */
static void wraps_at(int face, float size, float w, const char *s)
{
    float h;
    int i;

    mark();
    h = ui_text_wrap(&cv, face, size, 10, 40, w, 21, INK, s);
    CHECK_STR(words(), s);
    CHECK(nlines > 0 && h == 21.0f * (float)nlines);
    for (i = 0; i < nlines; i++) {
        CHECK(width(face, size, line[i]) <= w);
        if (i + 1 < nlines) {
            char more[600];
            snprintf(more, sizeof more, "%s %.*s", line[i], (int)strcspn(line[i + 1], " "), line[i + 1]);
            CHECK(width(face, size, more) > w);
        }
    }
}

static void wrap_keeps_every_word(void)
{
    static const float scales[] = {1.0f, 1.5f, 2.0f};
    int i, w;

    for (i = 0; i < 3; i++) {
        canvas(scales[i], BACK);
        for (w = 130; w < 900; w += 77) {
            wraps_at(UI_REGULAR, 14, (float)w, sentence);
            wraps_at(UI_BOLD, 15, (float)w, sentence);
        }
        /* A box just as wide as the sentence holds it on one line. */
        wraps_at(UI_REGULAR, 14, width(UI_REGULAR, 14, sentence), sentence);
        CHECK_INT(nlines, 1);
        /* Accents and a script of two bytes a letter are words too. */
        wraps_at(UI_REGULAR, 13, 150,
                 "Fran\xC3\xA7ois a d\xC3\xA9j\xC3\xA0 jou\xC3\xA9 \xC3\xA0 No\xC3\xABl, "
                 "\xD0\xB8\xD0\xB3\xD1\x80\xD0\xB0 \xD0\xB3\xD0\xBE\xD1\x82\xD0\xBE\xD0\xB2\xD0\xB0");
    }
}

/* Pages put what follows below the height wrap returns: that is where the
 * last line ends, and each line sits a line height under the one before. */
static void wrap_height_is_drawn(void)
{
    float h;
    int i, n;

    canvas(1, BACK);
    h = ui_text_wrap(&cv, UI_REGULAR, 14, 50, 100, 240, 24, INK, sentence);
    n = (int)(h / 24);
    CHECK(n > 3 && n < 12);
    CHECK_INT(not_color(0, 0, W, 100 - 14, BACK), 0);
    for (i = 0; i < n; i++) {
        CHECK(not_color(50, 100 + i * 24 - 12, 290, 100 + i * 24, BACK) > 100);
        /* Clear between this line and the next. */
        CHECK_INT(not_color(0, 100 + i * 24 + 5, W, 100 + i * 24 + 9, BACK), 0);
    }
    CHECK_INT(not_color(0, 100 + (n - 1) * 24 + 5, W, H, BACK), 0);
    /* And nothing beside the box. */
    CHECK_INT(not_color(0, 0, 49, H, BACK), 0);
    CHECK_INT(not_color(291, 0, W, H, BACK), 0);
}

static void wrap_line_breaks(void)
{
    const char *spaced = "Ready.  Press A   to go on.  Press B to leave.";
    int w;

    canvas(1, BACK);
    mark();
    CHECK(ui_text_wrap(&cv, UI_REGULAR, 14, 50, 100, 400, 20, INK, "Saves\nSettings\n\nDisc") == 80);
    words();
    CHECK_INT(nlines, 3);
    CHECK_STR(nlines == 3 ? line[0] : "", "Saves");
    CHECK_STR(nlines == 3 ? line[1] : "", "Settings");
    CHECK_STR(nlines == 3 ? line[2] : "", "Disc");
    /* The empty line is there: "Disc" is on the fourth. */
    CHECK(not_color(0, 107, W, 121, BACK) > 0);
    CHECK_INT(not_color(0, 126, W, 146, BACK), 0);
    CHECK(not_color(0, 147, W, 161, BACK) > 0);
    /* Two spaces and more, wherever the line ends: no word lost. */
    mark();
    CHECK(ui_text_wrap(&cv, UI_REGULAR, 14, 50, 300, 800, 20, INK, spaced) == 20);
    CHECK_STR(words(), spaced);
    for (w = 20; w < 300; w += 3) {
        mark();
        ui_text_wrap(&cv, UI_REGULAR, 14, 50, 300, (float)w, 20, INK, spaced);
        CHECK(same_letters(words(), spaced));
    }
    /* Nothing to say takes no room. */
    mark();
    CHECK(ui_text_wrap(&cv, UI_REGULAR, 14, 50, 100, 400, 20, INK, "") == 0);
    CHECK_STR(words(), "");
}

/* An address or a path is one word: wider than the box, it has a line of
 * its own, and what stands around it is still there. */
static void wrap_long_words(void)
{
    char big[1600];
    size_t n;
    float h;

    canvas(1, BACK);
    mark();
    h = ui_text_wrap(&cv, UI_REGULAR, 14, 10, 40, 120, 20, INK,
                     "See https://example.invalid/a/long/address/that/does/not/fit for more");
    words();
    CHECK_INT(nlines, 3);
    CHECK(h == 60);
    CHECK(nlines == 3 && !strcmp(line[0], "See") && !strncmp(line[1], "https:", 6) &&
          !strcmp(line[1] + strlen(line[1]) - 4, "/fit") && !strcmp(line[2], "for more"));
    /* Longer than any line buffer: every letter of it, and the end. */
    n = (size_t)snprintf(big, sizeof big, "Start ");
    while (n < 1300) {
        big[n] = (char)('a' + n % 26);
        n++;
    }
    snprintf(big + n, sizeof big - n, " and the end.");
    mark();
    h = ui_text_wrap(&cv, UI_REGULAR, 14, 10, 40, 400, 20, INK, big);
    CHECK(same_letters(words(), big));
    CHECK(h == 20.0f * (float)nlines);
    CHECK(nlines > 2 && !strcmp(line[0], "Start") && !strcmp(line[nlines - 1], "and the end."));
    /* No room at all: a word a line, not for ever. */
    mark();
    CHECK(ui_text_wrap(&cv, UI_REGULAR, 14, 10, 40, 0, 20, INK, "one two three") == 60);
    CHECK_STR(words(), "one two three");
}

/* ---- a name or a path cut to fit (ui_fit_end, ui_fit_mid) ---- */

static const char *const names[] = {
    "Everything you did in the last session, with the day and the hour of each save",
    /* A French, a Russian and a Japanese folder, and a name in emoji. */
    "C:\\Games\\Zo\xC3\xAB\\Documents\\Jeux vid\xC3\xA9o\\Gauntlet Dark Legacy \xC3\xA9t\xC3\xA9\\"
    "disque\\Default.xbe",
    "/disk/\xD0\xB8\xD0\xB3\xD1\x80\xD0\xBE\xD0\xBA/\xD0\x98\xD0\xB3\xD1\x80\xD1\x8B/"
    "\xD0\x94\xD0\xB8\xD1\x81\xD0\xBA/\xD0\x93\xD0\xB0\xD1\x83\xD0\xBD\xD1\x82\xD0\xBB\xD0\xB5\xD1\x82/"
    "gauntlet.iso",
    "D:\\\xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0\\\xE3\x82\xAC\xE3\x83\xB3\xE3\x83\x88\xE3\x83\xAC"
    "\xE3\x83\x83\xE3\x83\x88\\\xE3\x82\xBB\xE3\x83\xBC\xE3\x83\x96\xE3\x83\x87\xE3\x83\xBC\xE3\x82\xBF\\"
    "\xE6\x97\xA5\xE6\x9C\xAC.lus",
    "\xF0\x9F\x98\x80\xF0\x9F\x8E\xAE\xF0\x9F\x90\x89\xF0\x9F\x98\x80\xF0\x9F\x8E\xAE party "
    "\xF0\x9F\x90\x89\xF0\x9F\x98\x80\xF0\x9F\x8E\xAE\xF0\x9F\x90\x89\xF0\x9F\x98\x80",
};
#define NNAMES ((int)(sizeof names / sizeof names[0]))

/* The first n bytes of s and one more character: how many bytes. */
static size_t next_char(const char *s, size_t n)
{
    do
        n++;
    while (((unsigned char)s[n] & 0xC0) == 0x80);
    return n;
}

/* The start of s and "...", in w, with no room for one more letter. */
static void cut_end_at(float size, float w, const char *s)
{
    int cap = (int)strlen(s) + 4;
    char *in = exact(s), *out = malloc((size_t)cap), more[400];
    const char *got;
    size_t k;

    if (!out)
        exit(1);
    got = ui_fit_end(&cv, UI_REGULAR, size, w, in, out, cap);
    CHECK(width(UI_REGULAR, size, got) <= w);
    CHECK(whole_utf8(got));
    if (width(UI_REGULAR, size, s) <= w) {
        CHECK_STR(got, s);
    } else {
        k = strlen(got);
        CHECK(k > 3 && !strcmp(got + k - 3, "...") && !strncmp(got, s, k - 3));
        if (k > 3 && k - 3 < strlen(s)) {
            snprintf(more, sizeof more, "%.*s...", (int)next_char(s, k - 3), s);
            CHECK(width(UI_REGULAR, size, more) > w);
        }
    }
    free(in);
    free(out);
}

/* The start and the end of s with "..." between, about as much of each. */
static void cut_mid_at(float size, float w, const char *s)
{
    int cap = (int)strlen(s) + 4;
    char *in = exact(s), *out = malloc((size_t)cap), left[400];
    const char *got, *dots, *right;
    float lw, rw;

    if (!out)
        exit(1);
    got = ui_fit_mid(&cv, UI_REGULAR, size, w, in, out, cap);
    CHECK(width(UI_REGULAR, size, got) <= w);
    CHECK(whole_utf8(got));
    if (width(UI_REGULAR, size, s) <= w) {
        CHECK_STR(got, s);
    } else {
        dots = strstr(got, "...");
        CHECK(dots != NULL);
        if (dots) {
            snprintf(left, sizeof left, "%.*s", (int)(dots - got), got);
            right = dots + 3;
            CHECK(!strncmp(s, left, strlen(left)));
            CHECK(strlen(right) <= strlen(s) && !strcmp(s + strlen(s) - strlen(right), right));
            lw = width(UI_REGULAR, size, left);
            rw = width(UI_REGULAR, size, right);
            CHECK(lw > w * 0.3f && rw > w * 0.3f);
        }
        /* It fills the room there is. */
        CHECK(width(UI_REGULAR, size, got) > w - 2.5f * size);
    }
    free(in);
    free(out);
}

static void cut_names(void)
{
    static const float scales[] = {1.0f, 1.75f};
    int i, k, w;

    for (k = 0; k < 2; k++) {
        canvas(scales[k], BACK);
        for (i = 0; i < NNAMES; i++) {
            float whole = width(UI_REGULAR, 13, names[i]);
            for (w = 90; w < 700; w += 13) {
                cut_end_at(13, (float)w, names[i]);
                cut_mid_at(13, (float)w, names[i]);
            }
            /* Just enough room, and just too little. */
            cut_end_at(13, whole, names[i]);
            cut_mid_at(13, whole, names[i]);
            cut_end_at(13, whole - 0.5f, names[i]);
            cut_mid_at(13, whole - 0.5f, names[i]);
        }
    }
}

/* What a path is read for: the drive it is on and the file's name. */
static void cut_path_reads(void)
{
    const char *path = "D:\\Games\\Xbox\\My own discs\\Backups of 2024\\Second try\\Gauntlet Dark Legacy.iso";
    char out[200];
    const char *got;

    canvas(1, BACK);
    got = ui_fit_mid(&cv, UI_REGULAR, 12, 330, path, out, sizeof out);
    CHECK(!strncmp(got, "D:\\Games\\", 9));
    CHECK_HAS(got, "...");
    CHECK_HAS(got, "\\Gauntlet Dark Legacy.iso");
    got = ui_fit_end(&cv, UI_REGULAR, 12, 200, "Copied 12 saves to the folder of the game on the other drive",
                     out, sizeof out);
    CHECK(!strncmp(got, "Copied 12 saves to", 18));
}

/* A buffer too small for the text isn't written past, and the page still
 * gets words of it, not rubbish. */
static void cut_small_buffer(void)
{
    const char *s = names[1];
    int n = (int)strlen(s), cap, i, over = 0;
    char buf[400];

    canvas(1, BACK);
    for (cap = 0; cap < n + 6; cap++) {
        const char *got;
        memset(buf, '#', sizeof buf);
        got = ui_fit_end(&cv, UI_REGULAR, 13, 200, s, buf, cap);
        CHECK(whole_utf8(got));
        CHECK(cap < 40 || !strncmp(got, "C:\\Games\\", 9));
        for (i = cap; i < (int)sizeof buf; i++)
            over += buf[i] != '#';
        memset(buf, '#', sizeof buf);
        got = ui_fit_mid(&cv, UI_REGULAR, 13, 200, s, buf, cap);
        CHECK(whole_utf8(got));
        CHECK(cap < 40 || !strncmp(got, "C:\\Games\\", 9));
        CHECK(cap < 40 || !strcmp(got + strlen(got) - 11, "Default.xbe"));
        for (i = cap; i < (int)sizeof buf; i++)
            over += buf[i] != '#';
    }
    CHECK_INT(over, 0);
}

/* ---- width and centring ---- */

/* The room a page leaves for a text is the room it takes. */
static void width_is_drawn(void)
{
    static const char s[] = "Legacy Unbound \xC3\x89t\xC3\xA9 HM";
    float w, end, w2;
    Box b;

    canvas(1, BACK);
    w = width(UI_BOLD, 20, s);
    end = ui_text(&cv, UI_BOLD, 20, 100, 200, INK, s);
    CHECK(end > 99.5f + w && end < 100.5f + w);
    b = ink_box(BACK);
    CHECK(b.x0 >= 99 && b.x0 <= 104);
    CHECK((float)b.x1 > 100 + w - 5 && (float)b.x1 < 100 + w + 1);
    /* As wide on a sharper screen, in the page's units. */
    canvas(2, BACK);
    w2 = width(UI_BOLD, 20, s);
    CHECK(w2 > w * 0.98f && w2 < w * 1.02f);
    CHECK(width(UI_REGULAR, 20, "") == 0);
    /* A label with its letters set apart, in a badge made to its width. */
    canvas(1, BACK);
    w = ui_text_width_tracked(&cv, UI_BOLD, 11, 2, "FOR THIS PC");
    ui_text_tracked(&cv, UI_BOLD, 11, 2, 100, 200, INK, "FOR THIS PC");
    b = ink_box(BACK);
    CHECK((float)b.x1 > 100 + w - 3 && (float)b.x1 < 100 + w + 2);
}

/* A growing title uses a new size every frame. However many it has used,
 * the words after it look the same. */
static void many_sizes(void)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    float w;
    int i;

    canvas(1, BACK);
    ui_text(&cv, UI_REGULAR, 14, 10, 100, INK, abc);
    w = width(UI_REGULAR, 14, abc);
    memcpy(px2, px, sizeof px);
    for (i = 0; i < 90; i++)
        width(UI_BOLD, 6 + (float)i / 4, abc);
    canvas(1, BACK);
    ui_text(&cv, UI_REGULAR, 14, 10, 100, INK, abc);
    CHECK(width(UI_REGULAR, 14, abc) == w);
    CHECK(!memcmp(px, px2, sizeof px));
}

static void centred(void)
{
    Box b;

    canvas(1, BACK);
    ui_center_text(&cv, UI_BOLD, 16, 300, 100, 200, 44, INK, "HOME");
    b = ink_box(BACK);
    CHECK(abs((b.x0 - 300) - (500 - b.x1)) <= 3);
    CHECK(abs((b.y0 - 100) - (144 - b.y1)) <= 3);
    CHECK(b.x1 - b.x0 > 30 && b.y1 - b.y0 >= 10);
}

/* ---- broken UTF-8, from a file's name or a release's notes ---- */

/* The sizes the launcher's update dialog has. */
#define LH 21
static const UiNotesStyle style = {14, LH, INK, HEAD, MARK, BAR, BACK};

static void broken_text(void)
{
    static const char *const bad[] = {
        "Caf\xC3",                             /* cut after a lead byte */
        "\xE3\x82\xB2\xE3\x83",                /* in the middle of a character */
        "party \xF0\x9F\x98",                  /* one short */
        "\xF0",                                /* a lead byte alone */
        "\x80\x80\xBF\x80 loose \x80",         /* followers with no lead */
        "a\xFFz\xFE",                          /* bytes UTF-8 never has */
        "Jos\xE9 Mu\xF1oz's saves from the old PC", /* Latin-1 */
        "\xC3 \xE3 \xF0 \xC3\n\xE3\n\xF0",     /* a lead byte, then a space or a line break */
        "**\xC3**\n- \xE3\n# \xF0\n1. \xE3\x82", /* the same in notes */
    };
    int i, w;

    canvas(1, BACK);
    for (i = 0; i < (int)(sizeof bad / sizeof bad[0]); i++) {
        char *s = exact(bad[i]);
        int cap = (int)strlen(s) + 4;
        char *out = malloc((size_t)cap);
        if (!out)
            exit(1);
        CHECK(width(UI_REGULAR, 14, s) > 0);
        ui_text(&cv, UI_REGULAR, 14, 10, 30, INK, s);
        for (w = 5; w < 200; w += 9) {
            const char *got;
            mark();
            ui_text_wrap(&cv, UI_REGULAR, 14, 10, 60, (float)w, 20, INK, s);
            CHECK(same_letters(words(), s));
            got = ui_fit_end(&cv, UI_REGULAR, 14, (float)(w + 15), s, out, cap);
            CHECK(width(UI_REGULAR, 14, got) <= (float)(w + 15));
            got = ui_fit_mid(&cv, UI_REGULAR, 14, (float)(w + 15), s, out, cap);
            CHECK(width(UI_REGULAR, 14, got) <= (float)(w + 15));
            ui_notes_draw(&cv, &style, s, 10, 300, (float)(w + 40), 40, 10);
        }
        free(s);
        free(out);
    }
    /* A cut character shows as one mark and takes no letter with it. */
    CHECK(width(UI_REGULAR, 14, "\xE3next") == width(UI_REGULAR, 14, "\xEF\xBF\xBDnext"));
    CHECK(width(UI_REGULAR, 14, "\xE3\x82next") == width(UI_REGULAR, 14, "\xEF\xBF\xBDnext"));
    CHECK(width(UI_REGULAR, 14, "\xC3\xA9") == width(UI_REGULAR, 14, "e"));
}

/* ---- the "What's new" box (ui_notes.c) ---- */

/* As a release is written on GitHub. */
static const char release[] =
    "# Legacy Unbound 1.5\r\n\r\n"
    "**Everyone should update.** It plays [online](https://example.invalid/play) with friends now, on the "
    "same network or across the world, and **finds a room by its code** without any setting up.\r\n\r\n"
    "## What's new\r\n"
    "- **Online:** rooms keep their `codes`\r\n"
    "  - a nested one\r\n"
    "- Faster loading\r\n\r\n"
    "## How to update\r\n"
    "1. Open the launcher\r\n"
    "2. Choose **Update**\r\n";

static const char release_words[] =
    "Legacy Unbound 1.5 Everyone should update. It plays online with friends now, on the same network or "
    "across the world, and finds a room by its code without any setting up. What's new Online: rooms keep "
    "their codes a nested one Faster loading How to update 1. Open the launcher 2. Choose Update";

static char notes[4096];

/* Headings, bold, bullets and numbers show their words, not their marks;
 * the height is what is drawn, and notes that fit have nothing to scroll. */
static void notes_words(void)
{
    float h;
    Box b;
    int w;

    CHECK(gdl_release_notes(release, notes, sizeof notes) > 0);
    for (w = 160; w <= 860; w += 140) {
        canvas(1, BACK);
        h = ui_notes_height(&cv, &style, notes, (float)w);
        CHECK(h > 100 && h < 560);
        mark();
        CHECK(ui_notes_draw(&cv, &style, notes, 20, 10, (float)w, h, 0) == 0);
        CHECK_STR(words(), release_words);
        CHECK_INT(count_color(0, 0, W, H, BAR), 0);
        /* With room to spare, so nothing is clipped: the last line ends
         * where the height says, and no word is right of the box. */
        canvas(1, BACK);
        ui_notes_draw(&cv, &style, notes, 20, 10, (float)w, 580, 0);
        b = ink_box(BACK);
        CHECK((float)b.y1 <= 10 + h && (float)b.y1 > 10 + h - style.lh);
        CHECK(b.y0 >= 10 && b.y0 < 10 + (int)style.lh);
        CHECK(b.x0 >= 20 && b.x1 <= 20 + w);
        /* One unit short, and they scroll. */
        CHECK(ui_notes_draw(&cv, &style, notes, 20, 10, (float)w, h - 1, 0) >= 1);
    }
    canvas(1, BACK);
    CHECK(ui_notes_height(&cv, &style, "", 300) == 0);
    CHECK(ui_notes_draw(&cv, &style, "", 20, 20, 300, 200, 0) == 0);
    CHECK_INT(not_color(0, 0, W, H, BACK), 0);
}

/* How much light is on the canvas: more in bold. */
static long light(const char *md)
{
    long sum = 0;
    int i;

    canvas(1, BACK);
    ui_notes_draw(&cv, &style, md, 20, 20, 600, 200, 0);
    for (i = 0; i < W * H; i++)
        sum += (long)(px[i] & 0xFF) - (long)(BACK & 0xFF);
    return sum;
}

/* The leftmost pixel of color on the lines [y0, y1), and the rightmost. */
static int left_of(uint32_t color, int y0, int y1)
{
    int x, y;

    for (x = 0; x < W; x++)
        for (y = y0; y < y1; y++)
            if (is_color(px[y * W + x], color))
                return x;
    return W;
}

static int right_of(uint32_t color, int y0, int y1)
{
    int x, y;

    for (x = W - 1; x >= 0; x--)
        for (y = y0; y < y1; y++)
            if (is_color(px[y * W + x], color))
                return x;
    return -1;
}

static void notes_marks(void)
{
    /* Bold from its first mark to its second, no further. */
    long plain = light("Update today please"), some = light("Update **today** please"),
         all = light("**Update today please**"), half = light("Up**date today please**");
    int i, y, text[6];

    CHECK(some > plain + plain / 100);
    CHECK(half > some + plain / 100);
    CHECK(all > half + plain / 100);
    /* An item a line: a dot or a number, and the words to the right of it;
     * one inside another is further in. */
    canvas(1, BACK);
    ui_notes_draw(&cv, &style, "- HHHH\n  - HHHH\n1. HHHH\n1234. HHHH\n  7. HHHH\nHHHH", 100, 100, 600, 300,
                  0);
    for (i = 0; i < 6; i++) {
        y = 100 + i * LH;
        text[i] = left_of(INK, y, y + LH);
        if (i == 5) {
            CHECK_INT(count_color(0, y, W, y + LH, MARK), 0);
            break;
        }
        CHECK(count_color(80, y, 300, y + LH, MARK) > 3);
        CHECK(right_of(MARK, y, y + LH) + 2 < text[i]);
    }
    CHECK(text[0] > text[5] + 10 && text[2] > text[5] + 10);
    CHECK(text[1] > text[0] + 10 && text[4] > text[2] + 10);
    /* A heading is in its own color, what follows it isn't. */
    canvas(1, BACK);
    ui_notes_draw(&cv, &style, "# HHHH\nHHHH", 100, 100, 600, 300, 0);
    CHECK(count_color(100, 100, 300, 123, HEAD) > 20 && count_color(100, 100, 300, 123, INK) == 0);
    CHECK(count_color(100, 125, 300, 145, HEAD) == 0 && count_color(100, 125, 300, 145, INK) > 20);
}

/* A web address longer than the box, or than any buffer: no hang, and the
 * words after it are there. */
static void notes_long_word(void)
{
    char s[1200];
    size_t n = (size_t)snprintf(s, sizeof s, "Before https://");

    while (n < 900) {
        s[n] = (char)('a' + n % 26);
        n++;
    }
    snprintf(s + n, sizeof s - n, " after it.\n- Next **item**");
    canvas(1, BACK);
    mark();
    ui_notes_draw(&cv, &style, s, 100, 100, 300, 400, 0);
    snprintf(s + n, sizeof s - n, " after it. Next item");
    CHECK(same_letters(words(), s));
}

/* Notes longer than their box, which is at (BX, BY). */
#define BX 200
#define BY 150
#define BH 180

static float scrolled(float w, float scroll)
{
    float most;

    canvas(1, BACK);
    mark();
    most = ui_notes_draw(&cv, &style, notes, BX, BY, w, BH, scroll);
    return most;
}

/* From the first line to the last and no further, at every width. */
static void notes_scroll(void)
{
    static uint32_t tail[LH * W];
    int w, x, y, n;
    float most;

    gdl_release_notes(release, notes, sizeof notes);
    for (w = 230; w < 420; w += 9) {
        most = scrolled((float)w, 0);
        CHECK(most > 0);
        CHECK(!strncmp(words(), "Legacy Unbound", 14) && !strstr(words(), "launcher"));
        /* The bar says where in the notes this is: at their start. */
        CHECK(px[(BY + 4) * W + BX + w - 2] == MARK && px[(BY + BH - 5) * W + BX + w - 2] == BAR);
        memcpy(px2, px, sizeof px);
        CHECK(scrolled((float)w, -40) == most);
        CHECK(!memcmp(px, px2, sizeof px));
        CHECK(scrolled((float)w, most) == most);
        CHECK_HAS(words(), "2. Choose Update");
        CHECK(!strstr(words(), "Legacy"));
        CHECK(px[(BY + 4) * W + BX + w - 2] == BAR && px[(BY + BH - 5) * W + BX + w - 2] == MARK);
        memcpy(px2, px, sizeof px);
        CHECK(scrolled((float)w, most + 300) == most);
        CHECK(!memcmp(px, px2, sizeof px));
        /* All of the last line is above the box's edge: it looks as it does
         * alone, and there is no emptiness under it. */
        memcpy(tail, px + (BY + BH - LH) * W, sizeof tail);
        canvas(1, BACK);
        ui_notes_draw(&cv, &style, "2. Choose **Update**", BX, BY + BH - LH, (float)w, LH, 0);
        for (n = 0, y = 0; y < LH; y++)
            for (x = BX; x < BX + w - 8; x++)
                n += differs(tail[y * W + x], px[(BY + BH - LH + y) * W + x]);
        CHECK_INT(n, 0);
        CHECK(not_color(BX, BY + BH - LH, BX + w - 8, BY + BH, BACK) > 100);
    }
}

/* Scrolled, the notes are the same picture moved up: a bold part whose
 * start is out of sight is still bold, and what follows it isn't. */
static void notes_move_as_one(void)
{
    int s, x, y, n = 0, most;

    snprintf(notes, sizeof notes,
             "# Before you update\n"
             "**Close the game first. This part is bold and goes over many lines of the box, so its start is "
             "out of sight while its end can still be read, and it has to stay bold until here.** What comes "
             "after it is plain, and goes on for some lines more, so there is enough to scroll through.\n"
             "- An item, then **a bold end**\n- A plain item\n- One more\n- And the last\n");
    most = (int)scrolled(210, 0);
    CHECK(most > 100);
    for (s = 0; s + 25 <= most; s += 25) {
        scrolled(210, (float)s);
        memcpy(px2, px, sizeof px);
        scrolled(210, (float)(s + 25));
        /* Away from the edges, where a cut line fades. */
        for (y = BY + 30; y + 25 < BY + BH - 30; y++)
            for (x = BX; x < BX + 190; x++)
                n += differs(px[y * W + x], px2[(y + 25) * W + x]);
    }
    CHECK_INT(n, 0);
}

/* A line cut at an edge fades out there: there is more that way. */
static void notes_fade(void)
{
    int s, most;

    gdl_release_notes(release, notes, sizeof notes);
    most = (int)scrolled(260, 0);
    for (s = 0; s <= most; s += 3) {
        scrolled(260, (float)s);
        if (s > 0)
            CHECK_INT(count_color(BX, BY, BX + 240, BY + 6, INK), 0);
        if (s < most)
            CHECK_INT(count_color(BX, BY + BH - 6, BX + 240, BY + BH, INK), 0);
    }
}

/* Lines cut at the top and the bottom, and a word wider than the box, stay
 * inside it, and the words stay clear of the scroll bar. */
static void notes_stay_inside(void)
{
    int s, outside = 0, inside = 0, near_bar = 0;

    gdl_release_notes(release, notes, sizeof notes);
    for (s = 0; s < 260; s += 7) {
        canvas(1, AROUND);
        ui_notes_draw(&cv, &style, notes, BX, BY, 260, BH, (float)s);
        outside += not_color(0, 0, W, H, AROUND) - not_color(BX, BY, BX + 260, BY + BH, AROUND);
        inside += not_color(BX, BY, BX + 260, BY + BH, AROUND);
        near_bar += not_color(BX + 260 - 10, BY + 30, BX + 260 - 5, BY + BH - 30, AROUND);
    }
    CHECK_INT(outside, 0);
    CHECK(inside > 1000);
    CHECK_INT(near_bar, 0);
    canvas(1, AROUND);
    ui_notes_draw(&cv, &style, "See https://example.invalid/a/long/address/that/does/not/fit/in/the/box now",
                  BX, BY, 200, BH, 0);
    CHECK_INT(not_color(0, 0, W, H, AROUND) - not_color(BX, BY, BX + 200, BY + BH, AROUND), 0);
    /* The page can draw anywhere again afterwards. */
    ui_rect(&cv, 0, 0, 10, 10, INK);
    CHECK(px[5 * W + 5] == INK);
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "ui_text");
    lt_words_init();
    CHECK(ui_font_init() == 0);
    canvas(1, BACK);
    ui_text(&cv, UI_REGULAR, 14, 10, 20, INK, "The first string makes the log");
    words_log = fopen(lt_log, "rb");
    CHECK(words_log != NULL);
    if (!words_log)
        return lt_end("ui_text");
    setvbuf(words_log, NULL, _IONBF, 0);
    wrap_keeps_every_word();
    wrap_height_is_drawn();
    wrap_line_breaks();
    wrap_long_words();
    cut_names();
    cut_path_reads();
    cut_small_buffer();
    width_is_drawn();
    many_sizes();
    centred();
    broken_text();
    notes_words();
    notes_marks();
    notes_long_word();
    notes_scroll();
    notes_move_as_one();
    notes_fade();
    notes_stay_inside();
    fclose(words_log);
    return lt_end("ui_text");
}
