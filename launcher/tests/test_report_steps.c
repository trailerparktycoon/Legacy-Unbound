/* "Report a problem"'s steps (ui_report.c, docs/report.md): a double click
 * goes one page on, so nothing is sent before the page that lists it was
 * shown; the browser is offered where there is one, whatever the button
 * labels; and GDL_LOG's file goes as gdl.log, also when the settings
 * folder has an older one. Sending is off here, so nothing leaves.
 * argv[1]: a scratch folder, made and removed here. */
#include "ui_font.h"
#include "ui_report.h"

#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define remove_dir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0777)
#define remove_dir(p) rmdir(p)
#endif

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

static UiReport rep;
static uint32_t frame[W * H];
static const char *folder;

static void open_page(int launcher, int switch_buttons, const char *log)
{
    const char *dirs[2];

    dirs[0] = folder;
    dirs[1] = NULL;
    memset(&rep, 0, sizeof rep);
    rep.launcher = launcher;
    rep.keyboard = launcher;
    rep.switch_buttons = switch_buttons;
    ui_report_open(&rep, dirs, log, NULL, folder, "off", 0);
}

static void close_page(void)
{
    ui_report_close(&rep);
    if (rep.saved[0])
        remove(rep.saved);
}

static void draw(void)
{
    UiCanvas c;

    ui_canvas_init(&c, frame, W, H, 1.0f);
    ui_clear(&c, UI_RGB(10, 10, 20));
    ui_report_draw(&c, &rep, W, H);
}

/* The middle of a button on the page as it was last drawn; 0 without it. */
static int find(int what, float *x, float *y)
{
    int i;

    for (i = 0; i < rep.nhits; i++)
        if (rep.hits[i].what == what) {
            *x = rep.hits[i].x + rep.hits[i].w / 2;
            *y = rep.hits[i].y + rep.hits[i].h / 2;
            return 1;
        }
    return 0;
}

/* The second click of a double click can come before the next page is
 * drawn: it must not press a button of a page nobody has seen. */
static void double_clicks(void)
{
    float x = 0, y = 0;

    open_page(1, 0, NULL);
    ui_report_type(&rep, "Not ready to send");
    draw();
    CHECK(find(UI_REP_B_START, &x, &y));
    CHECK(ui_report_click(&rep, x, y) == UI_REP_KEEP);
    CHECK(ui_report_click(&rep, x, y) == UI_REP_KEEP);
    CHECK(rep.step == UI_REP_CONFIRM);
    close_page();

    /* Back from there goes back, and doesn't leave with the text lost. */
    open_page(1, 0, NULL);
    ui_report_type(&rep, "Not ready to send");
    ui_report_input(&rep, UI_REP_B_START);
    draw();
    CHECK(rep.step == UI_REP_CONFIRM && find(UI_REP_B_BACK, &x, &y));
    CHECK(ui_report_click(&rep, x, y) == UI_REP_KEEP);
    CHECK(ui_report_click(&rep, x, y) == UI_REP_KEEP);
    CHECK(rep.step == UI_REP_TYPE);
    CHECK(!strcmp(rep.text, "Not ready to send"));
    /* Once the page is drawn, a click works again. */
    draw();
    CHECK(find(UI_REP_B_START, &x, &y));
    CHECK(ui_report_click(&rep, x, y) == UI_REP_KEEP);
    CHECK(rep.step == UI_REP_CONFIRM);
    close_page();
}

/* Whether the page of a report just sent from the game has a second button,
 * "Open in the browser", to the right of "Done". */
static int offers_browser(const char *platform, int switch_buttons)
{
    int x, y, n = 0;

    open_page(0, switch_buttons, NULL);
    snprintf(rep.rep.platform, sizeof rep.rep.platform, "%s", platform);
    snprintf(rep.code, sizeof rep.code, "LU-7K3FQ-9M2XA");
    snprintf(rep.url_full, sizeof rep.url_full, "https://example.com/new");
    rep.github = 1;
    rep.step = UI_REP_SENT;
    draw();
    for (y = H - 42; y < H - 18; y++)
        for (x = 150; x < W; x++)
            n += frame[y * W + x] != frame[0];
    close_page();
    return n > 100;
}

/* A PC can show the Switch's labels, and has a browser all the same. The
 * Switch has none, whatever the labels. */
static void browser(void)
{
    CHECK(offers_browser("windows", 0));
    CHECK(offers_browser("windows", 1));
    CHECK(offers_browser("steamdeck", 1));
    CHECK(!offers_browser("switch", 1));
    CHECK(!offers_browser("switch", 0));
}

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    CHECK(f != NULL);
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

/* gdl.log in a report opened with this GDL_LOG; "" when it has none. */
static const char *log_sent(const char *log)
{
    static char text[200];
    int i;

    text[0] = 0;
    open_page(0, 0, log);
    for (i = 0; i < rep.rep.nfiles; i++)
        if (!strcmp(rep.rep.files[i].name, "gdl.log"))
            snprintf(text + strlen(text), sizeof text - strlen(text), "%s", rep.rep.files[i].data);
    close_page();
    return text;
}

static void right_log(void)
{
    char old[1200], today[1200];

    snprintf(old, sizeof old, "%s/gdl.log", folder);
    snprintf(today, sizeof today, "%s/today.txt", folder);
    write_file(today, "gdl: this run\n");
    CHECK(!strcmp(log_sent(today), "gdl: this run\n"));
    write_file(old, "gdl: an old run\n");
    CHECK(!strcmp(log_sent(today), "gdl: this run\n"));
    CHECK(!strcmp(log_sent(NULL), "gdl: an old run\n"));
    remove(today);
    CHECK(!strcmp(log_sent(today), "gdl: an old run\n"));
    remove(old);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: test_report_steps <scratch folder>\n");
        return 2;
    }
    folder = argv[1];
    make_dir(folder);
    CHECK(ui_font_init() == 0);
    double_clicks();
    browser();
    right_log();
    remove_dir(folder);
    if (failures) {
        fprintf(stderr, "report_steps: %d checks failed\n", failures);
        return 1;
    }
    printf("report_steps: ok\n");
    return 0;
}
