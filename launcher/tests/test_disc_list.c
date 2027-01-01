/* The Game files page (ui_disc.c) with a crowded folder, and with a mouse:
 * an image after 600 folders is in the list, a folder with more than the
 * list holds says so, and the second click of a double click does nothing,
 * while quick clicks on two rows, or on Back, all count. disc_pick.c's
 * folders are made up here, each with some folders and then one image. The
 * only file is the page's words (GDL_UI_TEXTLOG), in the folder argv[1]. */
#include "gdl_disc_pick.h"
#include "ui_disc.h"
#include "ui_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 960
#define H 600

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

static int folders; /* in every folder, before its image */

/* ---- in place of disc_pick.c ---- */

int gdl_disc_list(const char *dir, GdlDiscEntry *out, int max)
{
    int i;

    (void)dir;
    for (i = 0; i <= folders && i < max; i++) {
        memset(&out[i], 0, sizeof out[i]);
        out[i].is_dir = i < folders;
        if (i < folders)
            snprintf(out[i].name, sizeof out[i].name, "Game %d", i + 1);
        else
            snprintf(out[i].name, sizeof out[i].name, "My disc.iso");
    }
    return i;
}

int gdl_disc_check(const char *path)
{
    return strstr(path, ".iso") ? GDL_DISC_OK : GDL_DISC_NOT_XBOX;
}

const char *gdl_disc_check_text(int r)
{
    return r == GDL_DISC_OK ? "" : "It isn't a disc.";
}

int gdl_disc_places(const char *base, GdlDiscPlace *out, int max)
{
    static const char *const name[] = {"One", "Two", "Three", "Four"};
    int i;

    (void)base;
    for (i = 0; i < 4 && i < max; i++) {
        snprintf(out[i].label, sizeof out[i].label, "%s", name[i]);
        snprintf(out[i].path, sizeof out[i].path, "/%s", name[i]);
    }
    return i;
}

int gdl_disc_search(const char *base, char (*out)[1024], int max, int ms)
{
    (void)base;
    (void)out;
    (void)max;
    (void)ms;
    return 0;
}

const char *gdl_disc_shown(const char *path, char *out, size_t n)
{
    snprintf(out, n, "%s", path);
    return out;
}

void gdl_disc_join(char *out, size_t n, const char *dir, const char *name)
{
    snprintf(out, n, "%s/%s", dir, name);
}

int gdl_disc_parent(char *path)
{
    char *slash = strrchr(path, '/');

    if (!slash || slash == path)
        return 0;
    *slash = 0;
    return 1;
}

/* ---- the page ---- */

static UiDisc page;
static uint32_t px[W * H];
static char words[1200];

static void draw(void)
{
    UiCanvas c;

    ui_canvas_init(&c, px, W, H, 1.0f);
    ui_disc_draw(&c, &page, W, H);
}

/* Draws the page: is this among its words? */
static int says(const char *part)
{
    static char text[256 * 1024];
    long from = 0;
    size_t n = 0;
    FILE *f = fopen(words, "rb");

    if (f) {
        fseek(f, 0, SEEK_END);
        from = ftell(f);
        fclose(f);
    }
    draw();
    f = fopen(words, "rb");
    if (f) {
        fseek(f, from, SEEK_SET);
        n = fread(text, 1, sizeof text - 1, f);
        fclose(f);
    }
    text[n] = 0;
    return strstr(text, part) != NULL;
}

static void open_page(int count)
{
    folders = count;
    page.launcher = 1;
    ui_disc_open(&page, "", "", NULL);
    draw();
}

/* A click on the n-th thing drawn: a row from the top, or a button. */
static int click(int n, int clicks)
{
    int r = ui_disc_mouse(&page, page.hits[n].x + 20, page.hits[n].y + 10, clicks);

    draw();
    return r;
}

static int button(int what)
{
    int i;

    for (i = 0; i < page.nhits; i++)
        if (page.hits[i].what == what)
            return i;
    return 0;
}

/* ---- the checks ---- */

static void crowded(void)
{
    open_page(600);
    click(0, 1);
    CHECK(strcmp(page.dir, "/One") == 0);
    CHECK(!says("This folder holds more"));
    ui_disc_scroll(&page, 1000);
    CHECK(says("My disc.iso"));
    CHECK(ui_disc_input(&page, UI_DISC_B_OK) == UI_DISC_PICKED);
    CHECK(strcmp(page.picked, "/One/My disc.iso") == 0);
}

static void too_crowded(void)
{
    open_page(100000);
    click(0, 1);
    CHECK(says("This folder holds more"));
    /* Only there: not on the first page, nor in a folder with room. */
    ui_disc_input(&page, UI_DISC_B_BACK);
    CHECK(!says("This folder holds more"));
    folders = 3;
    click(1, 1);
    CHECK(!says("This folder holds more"));
}

static void double_click(void)
{
    /* The first folder, whose place ".." takes. */
    open_page(3);
    CHECK(click(0, 1) == UI_DISC_KEEP);
    ui_disc_scroll(&page, 0); /* a touchpad's wheel turns by less than a row too */
    CHECK(click(0, 2) == UI_DISC_KEEP);
    CHECK(strcmp(page.dir, "/One") == 0);
    /* Another one, whose place a folder in it takes, and on into that. */
    open_page(3);
    click(1, 1);
    click(1, 2);
    CHECK(strcmp(page.dir, "/Two") == 0);
    click(1, 3);
    click(1, 4);
    CHECK(strcmp(page.dir, "/Two/Game 1") == 0);
    /* The page itself opened by a double click: its second is not for a row. */
    open_page(3);
    click(2, 2);
    CHECK(page.dir[0] == 0);
    click(2, 1);
    CHECK(strcmp(page.dir, "/Three") == 0);
}

/* An image: picked once, and what was behind the page isn't clicked. */
static void double_click_picks(void)
{
    open_page(3);
    click(1, 1);
    CHECK(click(4, 1) == UI_DISC_PICKED);
    CHECK(strcmp(page.picked, "/Two/My disc.iso") == 0);
    ui_disc_close(&page);
    CHECK(ui_disc_second(&page, 2) == 1);
    CHECK(ui_disc_second(&page, 1) == 0);
    CHECK(ui_disc_second(&page, 2) == 0);
}

/* SDL counts these up too, but each is a click of its own. */
static void quick_clicks(void)
{
    open_page(3);
    click(1, 1);
    click(2, 2);
    CHECK(strcmp(page.dir, "/Two/Game 2") == 0);
    click(button(UI_DISC_B_BACK), 1);
    click(button(UI_DISC_B_BACK), 2);
    CHECK(page.dir[0] == 0);
    /* Beside the rows, then on one. */
    ui_disc_mouse(&page, 10, 200, 1);
    click(3, 2);
    CHECK(strcmp(page.dir, "/Four") == 0);
    /* In one place, but the wheel has brought another row there. */
    open_page(30);
    click(1, 1);
    ui_disc_scroll(&page, 3);
    ui_disc_scroll(&page, 6);
    draw();
    click(1, 2);
    CHECK(strcmp(page.dir, "/Two/Game 5") == 0);
}

int main(int argc, char **argv)
{
    snprintf(words, sizeof words, "%s/disc_list_words.txt", argc > 1 ? argv[1] : ".");
    remove(words);
#ifdef _WIN32
    _putenv_s("GDL_UI_TEXTLOG", words);
#else
    setenv("GDL_UI_TEXTLOG", words, 1);
#endif
    CHECK(ui_font_init() == 0);
    crowded();
    too_crowded();
    double_click();
    double_click_picks();
    quick_clicks();
    ui_disc_close(&page);
    if (failures) {
        fprintf(stderr, "disc_list: %d failed\n", failures);
        return 1;
    }
    printf("disc_list: ok\n");
    return 0;
}
