/* The Game files page (ui_disc.c) as the start screen shows it while there
 * are no game files yet: Back asks before it closes the game, and what the
 * page says about a newer release and about game files named outside the
 * game. The page's own sample files; no disc. GDL_UI_TEXTLOG names the file
 * the drawn strings go to and are read back from (CMakeLists.txt). */
#include "ui_disc.h"
#include "ui_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 960
#define H 540

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

static UiDisc page;
static uint32_t px[W * H];

/* 1 when the page, drawn now, has text on it: "text <string>" lines after
 * the log's last page mark. */
static int says(const char *text)
{
    static char log[1 << 20];
    char want[512];
    const char *at, *p;
    FILE *f;
    size_t n;
    UiCanvas c;

    ui_text_log_page("disc");
    ui_canvas_init(&c, px, W, H, 1.0f);
    ui_disc_draw(&c, &page, W, H);
    ui_text_log_page("end");
    if (!(f = fopen(getenv("GDL_UI_TEXTLOG"), "rb")))
        return 0;
    n = fread(log, 1, sizeof log - 1, f);
    fclose(f);
    log[n] = 0;
    for (at = p = strstr(log, "page disc\n"); p; p = strstr(p + 1, "page disc\n"))
        at = p;
    snprintf(want, sizeof want, "\ntext %s\n", text);
    return at && strstr(at, want) != NULL;
}

static void open_page(int step, int quits)
{
    ui_disc_close(&page);
    memset(&page, 0, sizeof page);
    page.quits = quits;
    ui_disc_sample(&page, step);
}

/* No game files yet: the page is the whole game, and Back on its first list
 * ends it on the second press only. */
static void test_leaving(void)
{
    static const char ask[] = "Press again to close the game.";

    open_page(0, 1);
    snprintf(page.note, sizeof page.note, "What is wrong now.");
    CHECK(says("Quit") && says("What is wrong now.") && !says(ask));
    CHECK(ui_disc_input(&page, UI_DISC_B_BACK) == UI_DISC_KEEP);
    CHECK(says(ask) && !says("What is wrong now."));
    CHECK(ui_disc_input(&page, 0) == UI_DISC_KEEP && says(ask)); /* no press, still asked */
    CHECK(ui_disc_input(&page, UI_DISC_B_DOWN) == UI_DISC_KEEP);
    CHECK(!says(ask) && says("What is wrong now."));
    CHECK(ui_disc_input(&page, UI_DISC_B_BACK) == UI_DISC_KEEP);
    CHECK(ui_disc_input(&page, UI_DISC_B_BACK) == UI_DISC_CLOSE);

    /* Out of a folder and one Back too many. */
    open_page(1, 1);
    CHECK(page.dir[0] && says("Back"));
    CHECK(ui_disc_input(&page, UI_DISC_B_BACK) == UI_DISC_KEEP && !page.dir[0] && !says(ask));
    CHECK(ui_disc_input(&page, UI_DISC_B_BACK) == UI_DISC_KEEP && says(ask));
    CHECK(ui_disc_input(&page, UI_DISC_B_BACK) == UI_DISC_CLOSE);

    /* From the menu, or in the launcher: Back goes back at once. */
    open_page(0, 0);
    CHECK(says("Back") && !says("Quit"));
    CHECK(ui_disc_input(&page, UI_DISC_B_BACK) == UI_DISC_CLOSE);
}

/* Buttons go by place: the letters are the pad's own. */
static void test_letters(void)
{
    open_page(0, 1);
    page.update = "9.9.9";
    CHECK(says("A\ntext Choose") && says("B\ntext Quit") && says("Y\ntext Update to v9.9.9"));
    page.switch_buttons = 1;
    CHECK(says("B\ntext Choose") && says("A\ntext Quit") && says("X\ntext Update to v9.9.9"));
    page.update = NULL;
    CHECK(!says("Update to v9.9.9"));
}

/* Game files named outside the game: on the first list only. */
static void test_set_by(void)
{
    static const char line[] =
        "GDL_DISC_IMAGE is set (env.txt or a launch option): what you pick here lasts until the game closes.";

    open_page(0, 1);
    CHECK(!says(line));
    page.set_by = "GDL_DISC_IMAGE";
    CHECK(says(line)); /* whole: nothing cut to fit */
    open_page(1, 1);
    page.set_by = "GDL_DISC_IMAGE";
    CHECK(!says(line));
}

int main(void)
{
    if (!getenv("GDL_UI_TEXTLOG") || ui_font_init() != 0) {
        fprintf(stderr, "disc_page: set GDL_UI_TEXTLOG to a file (and the fonts must load)\n");
        return 1;
    }
    test_leaving();
    test_letters();
    test_set_by();
    ui_disc_close(&page);
    if (failures)
        return 1;
    printf("disc_page: ok\n");
    return 0;
}
