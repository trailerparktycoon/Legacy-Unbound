/* "Report a problem"'s text box (ui_report.c), on SDL's dummy video: the
 * hint stays steady while the box is empty, the cursor blinks after typed
 * text, and text input is off from the platform's start until the page's
 * first OK or tap turns it on. Back ends typing first, then leaves the
 * page, on every platform; with the box empty it leaves at once. */
#include "gdl_platform.h"
#include "ui_font.h"
#include "ui_report.h"

#include <stdio.h>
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

static UiReport rep;
static uint32_t first[W * H], frame[W * H];

static void draw(uint32_t *px, double t)
{
    UiCanvas c;

    ui_canvas_init(&c, px, W, H, 1.0f);
    ui_clear(&c, UI_RGB(10, 10, 20));
    rep.t = t;
    ui_report_draw(&c, &rep, W, H);
}

/* How many of 8 frames, a quarter second apart, differ from the first:
 * the cursor is on for half a second and off for half. */
static int changes(void)
{
    int i, n = 0;

    draw(first, 10.0);
    for (i = 1; i < 8; i++) {
        draw(frame, 10.0 + i * 0.25);
        n += memcmp(first, frame, sizeof frame) != 0;
    }
    return n;
}

/* The box is drawn with more than an empty one: its hint is there. */
static int hint_shows(void)
{
    uint32_t bg;
    int x, y, n = 0;

    draw(frame, 10.0);
    bg = frame[400 * W + 400]; /* the box, below its first line */
    for (y = 135; y < 160; y++)
        for (x = 70; x < 400; x++)
            n += frame[y * W + x] != bg;
    return n > 200; /* a cursor alone is about 30 */
}

static void open_page(int keyboard, int screen_kb, int from_crash)
{
    static const char *const none[] = {NULL};

    memset(&rep, 0, sizeof rep);
    rep.keyboard = keyboard;
    rep.screen_kb = screen_kb;
    ui_report_open(&rep, none, NULL, NULL, ".", "", from_crash);
}

static void box_looks(void)
{
    CHECK(hint_shows());
    CHECK(changes() == 0);
    ui_report_type(&rep, "It froze");
    CHECK(changes() == 4);
    while (rep.text[0])
        ui_report_backspace(&rep);
    CHECK(hint_shows());
    CHECK(changes() == 0);
}

/* PC, Mac, Linux and the launcher: the page turns text input on itself. */
static void with_keyboard(void)
{
    open_page(1, 0, 0);
    CHECK(!SDL_IsTextInputActive());
    ui_report_keyboard(&rep, 0, 0);
    CHECK(SDL_IsTextInputActive());
    box_looks();
    /* Off on the next page, and on again when going back to this one. */
    ui_report_input(&rep, UI_REP_B_START);
    ui_report_keyboard(&rep, 0, 0);
    CHECK(rep.step == UI_REP_CONFIRM && !SDL_IsTextInputActive());
    ui_report_input(&rep, UI_REP_B_BACK);
    ui_report_keyboard(&rep, 0, 0);
    CHECK(rep.step == UI_REP_TYPE && SDL_IsTextInputActive());
    /* Escape ends typing, and it stays ended; the text is kept. */
    ui_report_type(&rep, "It froze");
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_KEEP);
    ui_report_keyboard(&rep, 0, 0);
    CHECK(rep.step == UI_REP_TYPE && !SDL_IsTextInputActive());
    CHECK(!strcmp(rep.text, "It froze"));
    CHECK(changes() == 0);
    /* A key, or a click on the box, types again. */
    ui_report_resume(&rep);
    ui_report_keyboard(&rep, 0, 0);
    CHECK(SDL_IsTextInputActive());
    CHECK(changes() == 4);
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_KEEP);
    ui_report_keyboard(&rep, 1, 0);
    CHECK(SDL_IsTextInputActive());
    /* Twice in a row leaves. */
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_KEEP);
    ui_report_keyboard(&rep, 0, 0);
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_CLOSE);
    ui_report_close(&rep);
    /* With the box empty, one Escape leaves while typing. */
    open_page(1, 0, 0);
    ui_report_keyboard(&rep, 0, 0);
    CHECK(SDL_IsTextInputActive());
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_CLOSE);
    CHECK(!SDL_IsTextInputActive());
    ui_report_close(&rep);
    /* Typed, then rubbed out: empty again, one leaves. */
    open_page(1, 0, 0);
    ui_report_keyboard(&rep, 0, 0);
    ui_report_type(&rep, "x");
    ui_report_backspace(&rep);
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_CLOSE);
    ui_report_close(&rep);
}

/* The launcher's Cancel, clicked, leaves even while typing. */
static void click_cancel(void)
{
    int i, r = UI_REP_KEEP;

    open_page(1, 0, 0);
    rep.launcher = 1;
    ui_report_keyboard(&rep, 0, 0);
    CHECK(SDL_IsTextInputActive());
    draw(frame, 10.0);
    for (i = 0; i < rep.nhits; i++)
        if (rep.hits[i].what == UI_REP_B_BACK)
            r = ui_report_click(&rep, rep.hits[i].x + 1, rep.hits[i].y + 1);
    CHECK(r == UI_REP_CLOSE);
    ui_report_close(&rep);
    rep.launcher = 0;
    SDL_StopTextInput();
}

/* Android: the first OK, or the first tap, brings the keyboard up. */
static void with_screen_keyboard(void)
{
    /* Left on by something else, as SDL's own start does. */
    SDL_StartTextInput();
    open_page(0, 1, 0);
    CHECK(!SDL_IsTextInputActive());
    ui_report_keyboard(&rep, 0, 0);
    CHECK(!SDL_IsTextInputActive() && !rep.typing);
    CHECK(hint_shows());
    CHECK(changes() == 0);
    CHECK(ui_report_input(&rep, UI_REP_B_OK) == UI_REP_KEYBOARD);
    ui_report_keyboard_toggle(&rep);
    CHECK(SDL_IsTextInputActive() && rep.typing);
    box_looks();
    ui_report_keyboard(&rep, 0, 1); /* the keyboard's Enter */
    CHECK(!SDL_IsTextInputActive() && !rep.typing);
    ui_report_type(&rep, "It froze");
    CHECK(changes() == 0); /* no cursor with the keyboard away */
    ui_report_close(&rep);

    open_page(0, 1, 0);
    ui_report_keyboard(&rep, 1, 0); /* a tap */
    CHECK(SDL_IsTextInputActive() && rep.typing);
    ui_report_keyboard(&rep, 1, 0); /* another leaves it up */
    CHECK(SDL_IsTextInputActive() && rep.typing);
    ui_report_close(&rep);

    /* The pad's B puts the keyboard away, then leaves. */
    open_page(0, 1, 0);
    ui_report_keyboard(&rep, 1, 0);
    ui_report_type(&rep, "It froze");
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_KEEP);
    ui_report_keyboard(&rep, 0, 0);
    CHECK(rep.step == UI_REP_TYPE && !SDL_IsTextInputActive() && !rep.typing);
    CHECK(!strcmp(rep.text, "It froze"));
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_CLOSE);
    ui_report_close(&rep);

    /* With the box empty, the pad's B leaves with the keyboard up. */
    open_page(0, 1, 0);
    ui_report_keyboard(&rep, 1, 0);
    CHECK(SDL_IsTextInputActive());
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_CLOSE);
    CHECK(!SDL_IsTextInputActive());
    ui_report_close(&rep);

    /* Android's Back: the keyboard takes the first itself and SDL turns
     * text input off; the next reaches the page and leaves it. */
    open_page(0, 1, 0);
    ui_report_keyboard(&rep, 1, 0);
    SDL_StopTextInput();
    ui_report_keyboard(&rep, 0, 0);
    CHECK(rep.step == UI_REP_TYPE && !rep.typing);
    CHECK(ui_report_input(&rep, UI_REP_B_SYSTEM) == UI_REP_CLOSE);
    ui_report_close(&rep);

    /* Closed with its own button, unseen by SDL: Back still leaves. */
    open_page(0, 1, 0);
    ui_report_keyboard(&rep, 1, 0);
    CHECK(SDL_IsTextInputActive());
    CHECK(ui_report_input(&rep, UI_REP_B_SYSTEM) == UI_REP_CLOSE);
    CHECK(!SDL_IsTextInputActive());
    ui_report_close(&rep);

    /* On the next page Android's Back goes back, as B does. */
    open_page(0, 1, 0);
    ui_report_input(&rep, UI_REP_B_START);
    CHECK(ui_report_input(&rep, UI_REP_B_SYSTEM) == UI_REP_KEEP && rep.step == UI_REP_TYPE);
    ui_report_close(&rep);

    /* The crash prompt first: a tap there opens nothing. */
    SDL_StopTextInput();
    open_page(0, 1, 1);
    ui_report_keyboard(&rep, 1, 0);
    CHECK(!SDL_IsTextInputActive());
    ui_report_close(&rep);
}

/* The Switch: its keyboard is the system's, never SDL's text input. */
static void with_system_keyboard(void)
{
    open_page(0, 0, 0);
    ui_report_keyboard(&rep, 1, 0);
    CHECK(!SDL_IsTextInputActive());
    box_looks();
    CHECK(ui_report_input(&rep, UI_REP_B_OK) == UI_REP_KEYBOARD);
    /* It is closed whenever the page reads buttons: B leaves. */
    CHECK(ui_report_input(&rep, UI_REP_B_BACK) == UI_REP_CLOSE);
    ui_report_close(&rep);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    gdl_config_load(); /* headless, from GDL_HEADLESS */
    CHECK(gdl_platform_init() == 0);
    CHECK(SDL_WasInit(SDL_INIT_VIDEO) != 0);
    CHECK(!SDL_IsTextInputActive());
    CHECK(ui_font_init() == 0);
    with_keyboard();
    click_cancel();
    with_screen_keyboard();
    with_system_keyboard();
    gdl_platform_shutdown();
    if (failures) {
        fprintf(stderr, "report_box: %d failed\n", failures);
        return 1;
    }
    printf("report_box: ok\n");
    return 0;
}
