/* "Choose your disc image" (ui_disc.c over disc_pick.c): the page, in the
 * launcher and on the game's start screen, where the player picks their own
 * disc image or a folder of the files extracted from it. Driven as a player
 * does, with a controller's buttons, clicks on the rows as they were drawn
 * and the wheel, and read as a player does: the words on the page and the
 * one row with the bright frame.
 *
 * Nothing is replaced but the player's home (USERPROFILE or HOME), a made-up
 * one in the scratch folder. A disc is a stand-in, as in
 * src/platform/sdl/tests/test_disc_pick.c: a volume descriptor, a root folder
 * of one name and an XBE's header, nothing of the game's. The PC's own drives
 * are rows on the first page too: no check minds which there are, and none is
 * opened. */
#include "gdl_disc_pick.h"
#include "ui_disc.h"
#include "ui_font.h"

#include "lc_test.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define W 960
#define H_GAME 540 /* the start screen's page */
#define H_LAUNCHER 600
#define SECTOR 2048
#define GAME 0x4D57000Eu
#define ANOTHER 0x4D570001u
#define USA 1u
#define EUROPE 4u
#define FOLDERS 140 /* in the crowded folder */
#define DISCS 30
#define CROWD "Discs I copied from the old PC before it was sold, all of them"

#ifdef _WIN32
#define E_ACUTE "\xE9" /* a file's name is in the system's own code page */
#else
#define E_ACUTE "\xC3\xA9"
#endif

/* xiso.c's one call into the game's host layer, as launcher_core.c has it. */
int gdl_host_seek(FILE *f, int64_t pos);
int gdl_host_seek(FILE *f, int64_t pos)
{
    return fseek(f, (long)pos, SEEK_SET);
}

/* ---- the made-up home ---- */

/* name in the scratch folder, as this system writes a path; good until 8
 * more calls. */
static const char *own(const char *name)
{
    static char ring[8][LT_PATH];
    static int at;

    at = (at + 1) % 8;
    snprintf(ring[at], sizeof ring[at], "%.800s/%.390s", lt_root, name);
#ifdef _WIN32
    {
        char *p;
        for (p = ring[at]; *p; p++)
            if (*p == '/')
                *p = '\\';
    }
#endif
    return ring[at];
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void xbe(uint8_t *h, uint32_t title, uint32_t region)
{
    memset(h, 0, SECTOR);
    memcpy(h, "XBEH", 4);
    put32(h + 0x104, 0x10000);
    put32(h + 0x118, 0x10178);
    put32(h + 0x178 + 8, title);
    put32(h + 0x178 + 0xA0, region);
}

static void disc_image(const char *path, uint32_t title, uint32_t region)
{
    static uint8_t d[35 * SECTOR];
    uint8_t *vd = d + 32 * SECTOR, *dir = d + 33 * SECTOR;

    memset(d, 0, sizeof d);
    memcpy(vd, "MICROSOFT*XBOX*MEDIA", 20);
    memcpy(vd + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    put32(vd + 20, 33);
    put32(vd + 24, SECTOR);
    memset(dir, 0xFF, SECTOR);
    put32(dir, 0);
    put32(dir + 4, 34);
    put32(dir + 8, SECTOR);
    dir[12] = 0;
    dir[13] = 11;
    memcpy(dir + 14, "default.xbe", 11);
    xbe(d + 34 * SECTOR, title, region);
    lt_write_bytes(path, d, sizeof d);
}

static void extracted_files(const char *folder, uint32_t title, uint32_t region)
{
    uint8_t h[SECTOR];
    char p[LT_PATH + 16];

    xbe(h, title, region);
    snprintf(p, sizeof p, "%s/default.xbe", folder);
    lt_write_bytes(p, h, sizeof h);
}

/* ---- the page, as a player sees and drives it ---- */

static UiDisc page;
static uint32_t px[W * H_LAUNCHER];
static char text[64 * 1024];
static const char *said[64]; /* the strings on the page, in order */
static int nsaid, shown;     /* and how many rows it has */
static FILE *drawn;          /* lt_log, open all along: each open costs a virus check on Windows */

#define ABOVE 3 /* strings above the rows; each row has two, its name and what is beside it */

/* All of it, one space between two strings, so a wrapped sentence reads as one. */
static const char *words(void)
{
    static char out[64 * 1024];
    size_t k = 0;
    int i;

    out[0] = 0;
    for (i = 0; i < nsaid && k < sizeof out; i++)
        k += (size_t)snprintf(out + k, sizeof out - k, "%s%s", i ? " " : "", said[i]);
    return out;
}

/* Whatever is on the page, nothing is drawn past the rows' two sides. */
static void margins(int high)
{
    static int said_so;
    int left = (int)page.hits[0].x, right = left + (int)page.hits[0].w;
    int x, y, n = 0;

    for (y = 0; y < high && shown; y++)
        for (x = 0; x < W; x++)
            n += (x < left || x >= right) && px[y * W + x] != px[0];
    if (n && !said_so) {
        fprintf(stderr, "CHECK failed: %d pixels past the page's margins: %s\n", n, words());
        lt_failures++;
        said_so = 1;
    }
}

/* Draws the page and reads it. */
static void look(void)
{
    int high = page.launcher ? H_LAUNCHER : H_GAME;
    size_t n = 0;
    UiCanvas c;
    char *p;

    ui_canvas_init(&c, px, W, high, 1.0f);
    ui_disc_draw(&c, &page, W, (float)high);
    if (!drawn && (drawn = fopen(lt_log, "rb")) != NULL)
        setvbuf(drawn, NULL, _IONBF, 0);
    if (drawn) {
        clearerr(drawn);
        n = fread(text, 1, sizeof text - 1, drawn);
    }
    text[n] = 0;
    nsaid = 0;
    for (p = strtok(text, "\n"); p && nsaid < 64; p = strtok(NULL, "\n"))
        said[nsaid++] = strncmp(p, "text ", 5) == 0 ? p + 5 : p;
    for (shown = 0; shown < page.nhits && page.hits[shown].what >= 256; shown++)
        ;
    margins(high);
}

static const char *line(int i)
{
    return i >= 0 && i < nsaid ? said[i] : "";
}

static const char *where(void)
{
    return line(ABOVE - 1);
}

static const char *name_of(int i)
{
    return i >= 0 && i < shown ? line(ABOVE + 2 * i) : "";
}

static const char *beside(int i)
{
    return i >= 0 && i < shown ? line(ABOVE + 2 * i + 1) : "";
}

/* The row on the page with this name, or -1. */
static int row(const char *name)
{
    int i;

    for (i = 0; i < shown; i++)
        if (strcmp(name_of(i), name) == 0)
            return i;
    return -1;
}

/* The row whose name, cut or not, starts so, or -1. */
static int row_like(const char *start)
{
    int i;

    for (i = 0; i < shown; i++)
        if (strncmp(name_of(i), start, strlen(start)) == 0)
            return i;
    return -1;
}

/* The row with the bright frame; -1 when it is on none, or on more than one. */
static int lit(void)
{
    int i, at = -1;

    for (i = 0; i < shown; i++) {
        int x = (int)(page.hits[i].x + page.hits[i].w / 2), y = (int)page.hits[i].y + 1;
        if ((px[y * W + x] >> 16 & 255) < 128)
            continue;
        if (at >= 0)
            return -1;
        at = i;
    }
    return at;
}

static void open_page(const char *now, const char *note)
{
    ui_disc_open(&page, own("game/"), now, note);
    look();
}

static int press(unsigned button)
{
    int r = ui_disc_input(&page, button);

    look();
    return r;
}

/* Up to the top, then down until name has the bright frame. */
static int go_to(const char *name)
{
    int i, k;

    for (i = 0; i < 40; i++)
        ui_disc_input(&page, UI_DISC_B_UP);
    look();
    for (i = 0; i < 12 && strcmp(name_of(lit()), name) != 0; i++) {
        /* As far as the page shows it, or one past the page's last row. */
        for (k = (row(name) < 0 ? shown : row(name)) - lit(); k > 0; k--)
            ui_disc_input(&page, UI_DISC_B_DOWN);
        look();
    }
    if (strcmp(name_of(lit()), name) == 0)
        return 1;
    fprintf(stderr, "CHECK failed: up and down never reach \"%s\"; the page: %s\n", name, words());
    lt_failures++;
    return 0;
}

static int choose(const char *name)
{
    return go_to(name) ? press(UI_DISC_B_OK) : -1;
}

static int click_at(float x, float y)
{
    int r = ui_disc_click(&page, x, y);

    look();
    return r;
}

static int click(const char *name)
{
    int i = row(name);

    if (i < 0) {
        fprintf(stderr, "CHECK failed: no row says \"%s\"; the page: %s\n", name, words());
        lt_failures++;
        return -1;
    }
    return click_at(page.hits[i].x + page.hits[i].w / 2, page.hits[i].y + page.hits[i].h / 2);
}

/* One of the launcher's two buttons, a UI_DISC_B_*; -1 when it isn't there. */
static int click_button(int what)
{
    int i;

    for (i = 0; i < page.nhits; i++)
        if (page.hits[i].what == what)
            return click_at(page.hits[i].x + 5, page.hits[i].y + 5);
    return -1;
}

static uint32_t pixel(float x, float y)
{
    return px[(int)y * W + (int)x];
}

/* The widest blank between two things drawn in this part of the page; two
 * words of one text are closer than 7. */
static int widest_gap(int x0, int y0, int x1, int y1)
{
    uint32_t bg = px[y0 * W + x0];
    int x, y, run = 0, widest = 0, ink = 0;

    for (x = x0; x < x1; x++) {
        int blank = 1;
        for (y = y0; y < y1 && blank; y++)
            blank = px[y * W + x] == bg;
        if (blank) {
            run++;
            continue;
        }
        if (ink && run > widest)
            widest = run;
        ink = 1;
        run = 0;
    }
    return widest;
}

/* These lines of the page are empty: what is above and below is apart. */
static int clear_lines(int y0, int y1)
{
    int i;

    for (i = y0 * W; i < y1 * W; i++)
        if (px[i] != px[0])
            return 0;
    return 1;
}

/* No row's name runs into the words beside it. */
static int rows_tidy(void)
{
    int i;

    for (i = 0; i < shown; i++) {
        int x = (int)page.hits[i].x, y = (int)page.hits[i].y;
        if (widest_gap(x + 6, y + 8, x + (int)page.hits[i].w - 6, y + (int)page.hits[i].h - 6) < 7)
            return 0;
    }
    return 1;
}

static int whole_letters(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;

    while (*p) {
        int more = (*p & 0xF8) == 0xF0 ? 3 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xE0) == 0xC0 ? 1 : 0;
        if (!more && *p >= 0x80)
            return 0;
        for (p++; more > 0; more--, p++)
            if ((*p & 0xC0) != 0x80)
                return 0;
    }
    return 1;
}

static int ends_with(const char *s, const char *end)
{
    size_t n = strlen(s), k = strlen(end);

    return n >= k && strcmp(s + n - k, end) == 0;
}

/* ---- the checks, each with the files the ones before it left ---- */

/* The first start, with no image in the usual spots: it says what to look
 * for and offers the player's own folders. Backing out closes the game, and
 * the button says so. */
static void nothing_found(void)
{
    lt_mkdirs(own("game"));
    lt_mkdirs(own("home/Desktop"));
    lt_mkdirs(own("home/Documents"));
    disc_image(own("home/Downloads/Another game.iso"), ANOTHER, 7);
    lt_write(own("home/Downloads/Not a disc.iso"), "not an Xbox disc image\n");
    page.quits = 1;
    open_page("", NULL);
    CHECK_HAS(words(), "Choose your disc image");
    CHECK_HAS(where(), "US Xbox disc, whatever it's called. Look in:");
    CHECK_INT(row("Another game.iso"), -1);
    CHECK_INT(row("Not a disc.iso"), -1);
    CHECK_INT(row("The game's folder"), 0);
    CHECK(row("Downloads") > 0);
    CHECK(row("Desktop") > 0);
    CHECK(row("Documents") > 0);
    CHECK(row("Home folder") > 0);
    CHECK_INT(lit(), 0);
    CHECK_HAS(words(), "Quit");
    choose("Downloads");
    CHECK(strstr(words(), "Quit") == NULL);
    CHECK_HAS(words(), "Back");
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_KEEP);
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_KEEP); /* it asks first */
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_CLOSE);
    CHECK_STR(page.picked, "");
    page.quits = 0;
    /* Opened again later, it only goes back. */
    open_page("", NULL);
    CHECK(strstr(words(), "Quit") == NULL);
}

/* An image in the usual spots is at the top, and one press takes it. */
static void found_at_the_top(void)
{
    disc_image(own("home/Downloads/My disc (USA).iso"), GAME, USA);
    disc_image(own("home/Desktop/Unpacked/Second copy.XISO"), GAME, USA);
    open_page("", NULL);
#ifdef __APPLE__
    /* A Mac asks the player before a program reads these: not until they
     * open one themselves. */
    CHECK_INT(row("My disc (USA).iso"), -1);
    CHECK_INT(row("Second copy.XISO"), -1);
    choose("Downloads");
    CHECK_INT(choose("My disc (USA).iso"), UI_DISC_PICKED);
#else
    CHECK_INT(row("My disc (USA).iso"), 0);
    CHECK_HAS(beside(0), "Downloads");
    CHECK_INT(row("Second copy.XISO"), 1);
    CHECK_INT(row("The game's folder"), 2);
    CHECK_INT(row("Another game.iso"), -1);
    CHECK_HAS(where(), "Found on this device");
    CHECK_INT(lit(), 0);
    CHECK_INT(press(UI_DISC_B_OK), UI_DISC_PICKED);
#endif
    CHECK_STR(page.picked, own("home/Downloads/My disc (USA).iso"));
    lt_remove(own("home/Downloads/My disc (USA).iso"));
    lt_remove(own("home/Downloads/Another game.iso"));
    lt_remove(own("home/Desktop/Unpacked"));
    /* One beside the game, on every system. */
    disc_image(own("game/Beside it.iso"), GAME, USA);
    open_page("", NULL);
    CHECK_INT(row("Beside it.iso"), 0);
    CHECK_INT(press(UI_DISC_B_START), UI_DISC_PICKED);
    CHECK_STR(page.picked, own("game/Beside it.iso"));
    /* The game unpacked in Downloads: its image is there once, not twice. */
    disc_image(own("home/Downloads/unpacked/Beside it.iso"), GAME, USA);
    ui_disc_open(&page, own("home/Downloads/unpacked/"), "", NULL);
    look();
    CHECK_INT(row("Beside it.iso"), 0);
    CHECK_INT(row("The game's folder"), 1);
    lt_remove(own("home/Downloads/unpacked"));
}

/* Three folders deep with a controller alone, and the way back out: to the
 * folder it came from each time, then out of the page, picking nothing. */
static void deep_and_back(void)
{
    disc_image(own("home/Documents/Discs/Xbox/Legends/My disc.iso"), GAME, USA);
    lt_mkdirs(own("home/Documents/Bills"));
    lt_mkdirs(own("home/Documents/Discs/PC"));
    lt_mkdirs(own("home/Documents/Discs/Xbox/Fable"));
    open_page("", NULL);
    CHECK_INT(choose("Documents"), UI_DISC_KEEP);
    CHECK_INT(choose("Discs"), UI_DISC_KEEP);
    CHECK_INT(choose("Xbox"), UI_DISC_KEEP);
    CHECK_INT(choose("Legends"), UI_DISC_KEEP);
    CHECK(ends_with(where(), "Legends"));
    CHECK_INT(choose("My disc.iso"), UI_DISC_PICKED);
    CHECK_STR(page.picked, own("home/Documents/Discs/Xbox/Legends/My disc.iso"));

    open_page("", NULL);
    choose("Documents");
    choose("Discs");
    choose("Xbox");
    choose("Legends");
    go_to("My disc.iso");
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_KEEP);
    CHECK(ends_with(where(), "Xbox"));
    CHECK_STR(name_of(lit()), "Legends");
    CHECK_INT(choose(".."), UI_DISC_KEEP);
    CHECK(ends_with(where(), "Discs"));
    CHECK_STR(name_of(lit()), "Xbox");
    press(UI_DISC_B_BACK);
    CHECK(ends_with(where(), "Documents"));
    CHECK_STR(name_of(lit()), "Discs");
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_KEEP);
    CHECK_HAS(where(), "The .iso of your own US Xbox disc");
    CHECK_STR(name_of(lit()), "Documents");
    CHECK_STR(page.picked, "");
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_CLOSE);
    CHECK_STR(page.picked, "");
    /* On an image that would be taken, Back leaves too. */
    open_page("", NULL);
    CHECK_STR(name_of(lit()), "Beside it.iso");
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_CLOSE);
    CHECK_STR(page.picked, "");
    /* The game's own folder, which ends in a slash where the others don't. */
    lt_mkdirs(own("game/mods/music"));
    choose("The game's folder");
    choose("mods");
    press(UI_DISC_B_BACK);
    CHECK_STR(name_of(lit()), "mods");
    press(UI_DISC_B_BACK);
    CHECK_STR(name_of(lit()), "The game's folder");
}

/* A folder of extracted files offers itself; others don't. */
static void extracted_folder(void)
{
    extracted_files(own("home/Documents/Extracted"), GAME, USA);
    lt_mkdirs(own("home/Documents/Extracted/movies"));
    extracted_files(own("home/Documents/Extracted too"), ANOTHER, 7);
    open_page("", NULL);
    choose("Documents");
    CHECK_INT(row("Use this folder"), -1);
    CHECK_INT(choose("Extracted"), UI_DISC_KEEP);
    CHECK_STR(name_of(lit()), "Use this folder");
    CHECK_HAS(beside(lit()), "files extracted from your disc");
    CHECK_INT(press(UI_DISC_B_OK), UI_DISC_PICKED);
    CHECK_STR(page.picked, own("home/Documents/Extracted"));

    open_page("", NULL);
    choose("Documents");
    choose("Extracted too");
    CHECK_INT(choose("Use this folder"), UI_DISC_KEEP);
    CHECK_HAS(words(), "another game");
    CHECK_STR(page.picked, "");
}

/* Refused, and this is the one reason on the page, still on its row. */
static void refused(const char *name, const char *why)
{
    static const char *const reasons[] = {"isn't an Xbox disc image", "another game",
                                          "isn't the US Xbox release", "can't be opened"};
    int i, n = 0, below;

    CHECK_INT(choose(name), UI_DISC_KEEP);
    CHECK_STR(page.picked, "");
    CHECK_HAS(words(), "That can't be used.");
    CHECK_HAS(words(), why);
    for (i = 0; i < 4; i++)
        n += strstr(words(), reasons[i]) != NULL;
    CHECK_INT(n, 1);
    CHECK_STR(name_of(lit()), name);
    /* It is written below the rows, not over the last one. */
    CHECK_INT(shown, UI_DISC_SHOWN);
    below = (int)(page.hits[UI_DISC_SHOWN - 1].y + page.hits[UI_DISC_SHOWN - 1].h);
    CHECK(clear_lines(below + 1, below + 5));
}

static void wrong_images(void)
{
    disc_image(own("home/Documents/Mixed/Another.iso"), ANOTHER, 7);
    disc_image(own("home/Documents/Mixed/Europe.iso"), GAME, EUROPE);
    disc_image(own("home/Documents/Mixed/Gone.iso"), GAME, USA);
    disc_image(own("home/Documents/Mixed/The one.iso"), GAME, USA);
    lt_write(own("home/Documents/Mixed/Text.iso"), "not an Xbox disc image\n");
    lt_write(own("home/Documents/Mixed/Zero.iso"), "");
    open_page("", NULL);
    choose("Documents");
    choose("Mixed");
    lt_remove(own("home/Documents/Mixed/Gone.iso"));
    refused("Another.iso", "another game");
    refused("Europe.iso", "isn't the US Xbox release");
    refused("Text.iso", "isn't an Xbox disc image");
    refused("Zero.iso", "isn't an Xbox disc image");
    refused("Gone.iso", "can't be opened");
    /* The page goes on, and the right one is taken. */
    CHECK_INT(choose("The one.iso"), UI_DISC_PICKED);
    CHECK_STR(page.picked, own("home/Documents/Mixed/The one.iso"));
    /* The game's own check can still say no: the reason, and the list. */
    ui_disc_refuse(&page, "It was changed.");
    look();
    CHECK_STR(page.picked, "");
    CHECK_HAS(words(), "That can't be used. It was changed.");
    CHECK_STR(name_of(lit()), "The one.iso");
    /* The reason was about that image: gone in the next folder. */
    press(UI_DISC_B_BACK);
    CHECK(strstr(words(), "can't be used") == NULL);
    CHECK_STR(name_of(lit()), "Mixed");
}

/* A folder shows its folders, then its images, by name, and nothing else. */
static void what_a_folder_shows(void)
{
    int i;

    lt_mkdirs(own("home/Documents/Shelf/Zoo"));
    lt_mkdirs(own("home/Documents/Shelf/ant"));
    lt_write(own("home/Documents/Shelf/b.ISO"), "");
    lt_write(own("home/Documents/Shelf/a.xiso"), "");
    lt_write(own("home/Documents/Shelf/readme.txt"), "");
    lt_write(own("home/Documents/Shelf/disc.zip"), "");
    lt_write(own("home/Documents/Shelf/._b.ISO"), ""); /* the Mac's second file of a copied one */
    lt_mkdirs(own("home/Documents/Shelf/Nothing"));
    lt_write(own("home/Documents/Shelf/Only text/readme.txt"), "");
    open_page("", NULL);
    choose("Documents");
    choose("Shelf");
    CHECK_INT(page.nrows, 7);
    CHECK_STR(name_of(0), "..");
    CHECK_STR(name_of(1), "ant");
    CHECK_STR(name_of(2), "Nothing");
    CHECK_STR(name_of(3), "Only text");
    CHECK_STR(name_of(4), "Zoo");
    CHECK_STR(name_of(5), "a.xiso");
    CHECK_STR(name_of(6), "b.ISO");
    CHECK_STR(beside(4), "Folder");
    CHECK_HAS(beside(5), "Disc image");
    CHECK_STR(name_of(lit()), "ant");
    for (i = 0; i < page.nlist; i++)
        page.list[i].size = 7825162240LL; /* a whole disc's: too much to write here */
    look();
    CHECK_STR(beside(5), "Disc image, 7.3 GB");
    choose("Only text");
    CHECK_HAS(words(), "No folders or disc images here.");
    press(UI_DISC_B_BACK);
    choose("Nothing");
    CHECK_HAS(words(), "No folders or disc images here.");
    /* Its one row is the way out. */
    CHECK_INT(press(UI_DISC_B_OK), UI_DISC_KEEP);
    CHECK(ends_with(where(), "Shelf"));
    CHECK(strstr(words(), "No folders") == NULL);
}

/* A card pulled out, a folder deleted meanwhile, a file in its place. */
static void folder_gone(void)
{
    lt_mkdirs(own("home/Documents/Card/Deep/Deeper"));
    lt_mkdirs(own("home/Documents/Was a folder"));
    open_page("", NULL);
    choose("Documents");
    lt_remove(own("home/Documents/Was a folder"));
    CHECK_INT(choose("Was a folder"), UI_DISC_KEEP);
    CHECK_HAS(words(), "That folder can't be opened.");
    CHECK(ends_with(where(), "Documents"));
    lt_write(own("home/Documents/Was a folder"), "a file now");
    CHECK_INT(choose("Was a folder"), UI_DISC_KEEP);
    CHECK_HAS(words(), "That folder can't be opened.");
    /* The others still open, and the words go. */
    choose("Card");
    CHECK(strstr(words(), "can't be opened") == NULL);
    choose("Deep");
    choose("Deeper");
    lt_remove(own("home/Documents/Card"));
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_KEEP);
    CHECK_HAS(words(), "That folder can't be opened.");
    /* Not stuck in it: back at the places. */
    CHECK(row("The game's folder") >= 0);
    CHECK_INT(choose("Documents"), UI_DISC_KEEP);
    CHECK(ends_with(where(), "Documents"));
    CHECK_INT(row("Card"), -1);
    /* The first page's own rows. */
    open_page("", NULL);
    CHECK_STR(name_of(lit()), "Beside it.iso");
    lt_remove(own("game/Beside it.iso"));
    lt_remove(own("home/Desktop"));
    CHECK_INT(press(UI_DISC_B_OK), UI_DISC_KEEP);
    CHECK_STR(page.picked, "");
    CHECK_HAS(words(), "That can't be used. It can't be opened.");
    CHECK_INT(choose("Desktop"), UI_DISC_KEEP);
    CHECK_HAS(words(), "That folder can't be opened.");
    CHECK(row("Documents") > 0);
    open_page("", NULL);
    CHECK_INT(row("Desktop"), -1);
}

/* Started by something that gives the game no home: its own folder is there. */
static void no_home(void)
{
    lt_setenv("USERPROFILE", NULL);
    lt_setenv("HOME", NULL);
    open_page("", NULL);
    CHECK_INT(row("The game's folder"), 0);
    CHECK_INT(row("Downloads"), -1);
    CHECK_INT(choose("The game's folder"), UI_DISC_KEEP);
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_KEEP);
    CHECK_INT(press(UI_DISC_B_BACK), UI_DISC_CLOSE);
}

/* Hundreds of entries: the bright row stays on the page, it stops at the
 * first and the last, and the count beside the path is right. */
static void crowded_folder(void)
{
    char name[160], want[32];
    int i, last = FOLDERS + DISCS, off = 0;

    for (i = 1; i <= FOLDERS; i++) {
        snprintf(name, sizeof name, "home/Documents/" CROWD "/Folder %03d", i);
        lt_mkdirs(own(name));
    }
    for (i = 1; i <= DISCS; i++) {
        snprintf(name, sizeof name, "home/Documents/" CROWD "/Disc %03d.iso", i);
        if (i == 20)
            disc_image(own(name), GAME, USA);
        else
            lt_write(own(name), "");
    }
    open_page("", NULL);
    choose("Documents");
    choose(CROWD);
    CHECK_STR(name_of(lit()), "Folder 001");
    snprintf(want, sizeof want, "2 of %d", last + 1);
    CHECK_HAS(words(), want);
    /* The path is long too: cut, its end kept, clear of the count. In a
     * build folder with a short path it can fit, and is there whole. */
    if (!strstr(where(), own("home/Documents/" CROWD)))
        CHECK_HAS(where(), "...");
    CHECK(ends_with(where(), "all of them"));
    CHECK(widest_gap(40, 106, W, 128) >= 7);
    press(UI_DISC_B_UP);
    CHECK_STR(name_of(lit()), "..");
    press(UI_DISC_B_UP);
    CHECK_STR(name_of(lit()), "..");
    /* Down to the last, looking now and then. */
    for (i = 0; i < last; i++) {
        ui_disc_input(&page, UI_DISC_B_DOWN);
        if (i % 9 == 0 || i > last - 9) {
            look();
            off += lit() < 0;
        }
    }
    CHECK_INT(off, 0);
    CHECK_STR(name_of(lit()), "Disc 030.iso");
    press(UI_DISC_B_DOWN);
    CHECK_STR(name_of(lit()), "Disc 030.iso");
    press(UI_DISC_B_RIGHT);
    CHECK_STR(name_of(lit()), "Disc 030.iso");
    /* Left is a page up: all of it is passed, and the top is the end. */
    press(UI_DISC_B_LEFT);
    CHECK_STR(name_of(lit()), "Disc 023.iso");
    for (i = 0; i < 26; i++) {
        ui_disc_input(&page, UI_DISC_B_LEFT);
        if (i % 3 == 0) {
            look();
            off += lit() < 0;
        }
    }
    look();
    CHECK_INT(off, 0);
    CHECK_STR(name_of(lit()), "..");
    press(UI_DISC_B_RIGHT);
    CHECK_STR(name_of(lit()), "Folder 007");

    /* The wheel, as the launcher turns it: also no further than the ends. */
    ui_disc_scroll(&page, -3);
    look();
    CHECK_STR(name_of(lit()), "Folder 004");
    for (i = 0; i < 100; i++)
        ui_disc_scroll(&page, 3);
    look();
    CHECK_STR(name_of(lit()), "Disc 030.iso");
    /* A click is on what is under the pointer, wherever the list is: a junk
     * image, the good one, and a folder. */
    CHECK_INT(click("Disc 026.iso"), UI_DISC_KEEP);
    CHECK_STR(name_of(lit()), "Disc 026.iso");
    CHECK_HAS(words(), "isn't an Xbox disc image");
    for (i = 0; i < 3; i++)
        ui_disc_scroll(&page, -3);
    look();
    CHECK_STR(name_of(lit()), "Disc 017.iso");
    CHECK_INT(click("Disc 020.iso"), UI_DISC_PICKED);
    snprintf(name, sizeof name, "home/Documents/" CROWD "/Disc 020.iso");
    CHECK_STR(page.picked, own(name));
    for (i = 0; i < 40; i++)
        ui_disc_scroll(&page, -3);
    look();
    CHECK_STR(name_of(lit()), "Folder 040");
    CHECK_INT(click("Folder 043"), UI_DISC_KEEP);
    CHECK(ends_with(where(), "Folder 043"));
    CHECK_INT(click(".."), UI_DISC_KEEP);
    CHECK_STR(name_of(lit()), "Folder 043");
}

/* The launcher's page: every part of a row takes the click, and nothing
 * beside the rows does; its two buttons do what they say. */
static void mouse(void)
{
    int i, r;
    float x, y, w, h;

    page.launcher = 1;
    ui_disc_open(&page, own("game/"), "", NULL);
    CHECK_INT(ui_disc_click(&page, W / 2, 165), UI_DISC_KEEP); /* before anything is drawn */
    CHECK_STR(page.picked, "");
    look();
    CHECK_INT(click("Documents"), UI_DISC_KEEP);
    CHECK_INT(click("Mixed"), UI_DISC_KEEP);
    CHECK(ends_with(where(), "Mixed"));
    i = row("The one.iso");
    CHECK(i > 0);
    if (i < 1)
        return;
    x = page.hits[i].x;
    y = page.hits[i].y;
    w = page.hits[i].w;
    h = page.hits[i].h;
    /* The box as drawn is the box that takes a click. */
    CHECK(pixel(x + 5, y + h / 2) != px[0]);
    CHECK(pixel(x + w - 5, y + h / 2) != px[0]);
    CHECK(pixel(x + w / 2, y + h - 2) != px[0]);
    CHECK(pixel(x - 2, y + h / 2) == px[0]);
    CHECK(pixel(x + w + 2, y + h / 2) == px[0]);
    CHECK(pixel(x + w / 2, y + h + 2) == px[0]);
    /* Beside, between and below the rows, and the heading. */
    r = click_at(x - 3, y + h / 2);
    r += click_at(x + w + 3, y + h / 2);
    r += click_at(x + w / 2, y - 2);
    r += click_at(x + w / 2, y + h + 2);
    r += click_at(x + w / 2, 90);
    r += click_at(W - 4, H_LAUNCHER - 4);
    CHECK_INT(r, UI_DISC_KEEP);
    CHECK_STR(page.picked, "");
    CHECK(ends_with(where(), "Mixed"));
    CHECK(strstr(words(), "can't be used") == NULL);
    /* The longest reason ends above the two buttons. */
    CHECK_INT(click("Text.iso"), UI_DISC_KEEP);
    CHECK_HAS(words(), ".chd or archive.");
    CHECK(clear_lines((int)page.hits[page.nhits - 1].y - 4, (int)page.hits[page.nhits - 1].y));
    /* Its corners, just inside. */
    CHECK_INT(click_at(x + 1, y + 1), UI_DISC_PICKED);
    page.picked[0] = 0;
    CHECK_INT(click_at(x + w - 1, y + h - 1), UI_DISC_PICKED);
    CHECK_STR(page.picked, own("home/Documents/Mixed/The one.iso"));
    /* Choose and Back, with no pad's letters. */
    CHECK(ends_with(words(), " Choose Back"));
    page.picked[0] = 0;
    CHECK_INT(click_button(UI_DISC_B_OK), UI_DISC_PICKED);
    CHECK_STR(page.picked, own("home/Documents/Mixed/The one.iso"));
    page.picked[0] = 0;
    CHECK_INT(click_button(UI_DISC_B_BACK), UI_DISC_KEEP);
    CHECK(ends_with(where(), "Documents"));
    CHECK_INT(click_button(UI_DISC_B_BACK), UI_DISC_KEEP);
    CHECK_STR(name_of(lit()), "Documents");
    CHECK_INT(click_button(UI_DISC_B_BACK), UI_DISC_CLOSE);
    CHECK_STR(page.picked, "");
    page.launcher = 0;
}

/* Long names are cut in their middle, letters whole, and stay in their row;
 * names with accents are read right, opened and taken. */
static void long_and_accented(void)
{
    char dir[LT_PATH], name[LT_PATH + 300], leaf[300];
    int i, n = 0, room;

    snprintf(dir, sizeof dir, "%s", own("home/Documents/Names"));
    lt_mkdirs(dir);
    room = 245 - (int)strlen(dir); /* Windows takes 259 letters in all */
    CHECK(room > 70);
    room = room > 110 ? 110 : room;
    for (i = 0; i < room; i++)
        leaf[i] = (char)('a' + i % 26);
    memcpy(leaf + room, ".iso", 5);
    snprintf(name, sizeof name, "%s/%s", dir, leaf);
    lt_write(name, "");
    leaf[room] = 0;
    leaf[0] = 'b'; /* a folder, as wide */
    snprintf(name, sizeof name, "%s/%s", dir, leaf);
    lt_mkdirs(name);
    for (leaf[0] = 0, i = 0; i < room; i++)
        n += snprintf(leaf + n, sizeof leaf - (size_t)n, "%s", E_ACUTE);
    snprintf(name, sizeof name, "%s/%s", dir, leaf);
    lt_mkdirs(name);
    snprintf(name, sizeof name, "%s/%s", dir, "Le jeu pr" E_ACUTE "f" E_ACUTE "r" E_ACUTE " (USA).iso");
    disc_image(name, GAME, USA);

    open_page("", NULL);
    choose("Documents");
    choose("Names");
    CHECK_INT(shown, 5);
    CHECK(rows_tidy());
    for (i = n = 0; i < shown; i++) {
        CHECK(whole_letters(name_of(i)));
        n += strstr(name_of(i), "...") != NULL;
    }
    CHECK_INT(n, 3);
    i = row_like("abcdef");
    CHECK_HAS(name_of(i), "...");
    CHECK(ends_with(name_of(i), ".iso"));
    i = row_like("Le jeu pr");
    CHECK(ends_with(name_of(i), " (USA).iso"));
    if (i > 0)
        CHECK_INT(click_at(page.hits[i].x + 9, page.hits[i].y + 9), UI_DISC_PICKED);
    CHECK(lt_exists(page.picked));
    /* Into the longest and back. */
    i = row_like("bbcdef");
    CHECK(i > 0);
    if (i > 0)
        click_at(page.hits[i].x + 9, page.hits[i].y + 9);
    CHECK(strncmp(where(), "In ", 3) == 0 && strstr(where(), "...") != NULL);
    CHECK_HAS(words(), "No folders or disc images here.");
    press(UI_DISC_B_BACK);
    CHECK(strncmp(name_of(lit()), "bbcdef", 6) == 0);
}

/* The files in use, and what is wrong with them, on the first page. */
static void files_in_use(void)
{
    open_page(own("home/Documents/Mixed/Europe.iso"), "The game files are of another release.");
    CHECK(strncmp(where(), "Now: ", 5) == 0);
    CHECK(ends_with(where(), "Europe.iso"));
    CHECK_HAS(words(), "The game files are of another release.");
    choose("Documents");
    CHECK(strncmp(where(), "In ", 3) == 0);
    CHECK(strstr(words(), "another release") == NULL);
}

/* The button names are the pad's own, also with A and B switched. */
static void button_names(void)
{
    page.switch_buttons = 0;
    open_page("", NULL);
    CHECK(ends_with(words(), " A Choose B Back"));
    page.switch_buttons = 1;
    open_page("", NULL);
    CHECK(ends_with(words(), " B Choose A Back"));
    page.switch_buttons = 0;
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "ui_disc");
    lt_words_init();
    lt_setenv("USERPROFILE", own("home"));
    lt_setenv("HOME", own("home"));
    CHECK(ui_font_init() == 0);
    nothing_found();
    found_at_the_top();
    deep_and_back();
    extracted_folder();
    wrong_images();
    what_a_folder_shows();
    folder_gone();
    crowded_folder();
    mouse();
    long_and_accented();
    files_in_use();
    button_names();
    no_home();
    ui_disc_close(&page);
    if (drawn)
        fclose(drawn);
    return lt_end("ui_disc");
}
