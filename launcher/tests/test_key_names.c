/* The keys on the launcher's Controls page (launcher_gui.c), on a French
 * keyboard. A pressed key is saved under the name of its position, which is
 * what the game reads from gdl.ini, and the page shows it as the keyboard
 * marks it. Escape keeps the old key. The prompt for a new one is drawn
 * whole, inside its field, at every window size. The settings stay in
 * memory here, and no window opens. */
#include <SDL.h>
#include <stdio.h>
#include <string.h>

static SDL_Keycode SDLCALL layout_key(SDL_Scancode sc);
#define SDL_GetKeyFromScancode layout_key
#define gdl_setting_save test_setting_save
#define gdl_setting_saved test_setting_saved
#define ui_text test_text
#include "../launcher_gui.c"

#define CONTROL "GDL_KEY_B"

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

#define CHECK_STR(a, b)                                                                          \
    do {                                                                                         \
        const char *a_ = (a), *b_ = (b);                                                         \
        if (strcmp(a_, b_) != 0) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s is \"%s\", not \"%s\"\n", __FILE__, __LINE__, \
                    #a, a_, b_);                                                                 \
            failures++;                                                                          \
        }                                                                                        \
    } while (0)

/* What this keyboard marks at a position: French, or Russian's first key. */
static int russian;

static SDL_Keycode SDLCALL layout_key(SDL_Scancode sc)
{
    switch (sc) {
    case SDL_SCANCODE_UNKNOWN: return SDLK_UNKNOWN;
    case SDL_SCANCODE_Q: return russian ? 0x439 : SDLK_a;
    case SDL_SCANCODE_A: return SDLK_q;
    case SDL_SCANCODE_W: return SDLK_z;
    case SDL_SCANCODE_SEMICOLON: return SDLK_m;
    case SDL_SCANCODE_COMMA: return SDLK_SEMICOLON;
    case SDL_SCANCODE_2: return 0xE9; /* e with an acute accent */
    case SDL_SCANCODE_NONUSBACKSLASH: return SDLK_LESS;
    case SDL_SCANCODE_SPACE: return SDLK_SPACE;
    case SDL_SCANCODE_ESCAPE: return SDLK_ESCAPE;
    default: return SDL_SCANCODE_TO_KEYCODE(sc);
    }
}

/* gdl.ini's line for the one control the test changes. */
static char kept[64];

int test_setting_save(const char *env, const char *value)
{
    CHECK_STR(env, CONTROL);
    snprintf(kept, sizeof kept, "%s", value);
    return 0;
}

const char *test_setting_saved(const char *env)
{
    return strcmp(env, CONTROL) ? "" : kept;
}

/* The text in the control's field, and where it ends. */
static int control;
static char shown[128];
static float shown_end;

float test_text(UiCanvas *c, int face, float size, float x, float y, uint32_t color, const char *s)
{
    float end = x + ui_text_width(c, face, size, s);
    float left = SIDE_W + 32 + (control / 6) * ((LW - SIDE_W - 64) / 4) + BIND_LABEL_W;
    float top = st.hero + BIND_TOP + (control % 6) * 36;

    (void)color;
    if (x > left && x < left + 30 && y > top && y < top + 30) {
        snprintf(shown, sizeof shown, "%s", s);
        shown_end = end;
    }
    return end;
}

static uint32_t px[1920 * 1200];

static const char *page(int w)
{
    UiCanvas c;

    ui_canvas_init(&c, px, w, w * 600 / 960, w / LW);
    nhits = 0;
    shown[0] = 0;
    page_controls(&c);
    return shown;
}

/* The page as it opens. */
static void open_page(void)
{
    int i;

    st.page = PAGE_CONTROLS;
    st.pad_tab = 0;
    st.modal = 0;
    st.drop_row = st.drop_bind = st.capture = -1;
    st.hero = hero_target();
    collect_binds();
    for (i = control = 0; i < st.nbinds; i++)
        if (!strcmp(st.binds[i]->env, CONTROL))
            control = i;
    CHECK_STR(st.binds[control]->env, CONTROL);
}

static void press(SDL_Scancode sc)
{
    SDL_Keysym ks;

    memset(&ks, 0, sizeof ks);
    ks.scancode = sc;
    ks.sym = layout_key(sc);
    key_down(&ks);
}

/* The control's field clicked, then a key. */
static const char *bind(SDL_Scancode sc)
{
    click(ID_BIND + control);
    CHECK(st.capture == control);
    press(sc);
    CHECK(st.capture == -1);
    return kept;
}

static void saves_the_position(void)
{
    open_page();
    CHECK_STR(bind(SDL_SCANCODE_Q), "Q"); /* the key marked A */
    CHECK(SDL_GetScancodeFromName(kept) == SDL_SCANCODE_Q);
    CHECK_STR(page(960), "A");
    CHECK_STR(bind(SDL_SCANCODE_SEMICOLON), ";"); /* marked M */
    CHECK_STR(page(960), "M");
    CHECK_STR(bind(SDL_SCANCODE_2), "2");
    CHECK_STR(page(960), "\xC3\xA9");
    CHECK_STR(bind(SDL_SCANCODE_LSHIFT), "Left Shift");
    CHECK_STR(bind(SDL_SCANCODE_SPACE), "Space");
    CHECK_STR(page(960), "Space");
    CHECK_STR(bind(SDL_SCANCODE_COMMA), ",");
    /* Beside the left Shift, a position SDL 2 has no name for, and a name
     * that would read as a list: the number, which the game reads
     * (bindings.c, key_by_name). */
    if (!*SDL_GetScancodeName(SDL_SCANCODE_NONUSBACKSLASH)) { /* SDL 3 has one, under sdl2-compat */
        CHECK_STR(bind(SDL_SCANCODE_NONUSBACKSLASH), "Key 100");
        CHECK_STR(page(960), "Key 100");
    }
    CHECK_STR(bind(SDL_SCANCODE_KP_COMMA), "Key 133");
}

/* Escape keeps the old key, then does its own work on the page again. */
static void escape_keeps(void)
{
    open_page();
    bind(SDL_SCANCODE_W);
    CHECK_STR(bind(SDL_SCANCODE_ESCAPE), "W");
    CHECK(st.page == PAGE_CONTROLS);
    CHECK_STR(page(960), "Z");
    press(SDL_SCANCODE_ESCAPE);
    CHECK(st.page == PAGE_HOME);
    CHECK_STR(kept, "W");
}

/* What gdl.ini may hold already: lists, letters that are no position's name
 * (saved by version 0.9.8 and before), nothing. */
static void shows_older_settings(void)
{
    static const struct {
        const char *saved, *shown;
    } t[] = {
        {"A", "Q"}, {"Q, W", "A, Z"}, {"q,w", "A, Z"}, {"\xC3\xB6", "\xC3\xB6"}, {",", ";"}, {"", "(none)"},
        {"F1", "F1"}, {"no key", "no key"},
    };
    int i;

    open_page();
    for (i = 0; i < (int)(sizeof t / sizeof t[0]); i++) {
        snprintf(kept, sizeof kept, "%s", t[i].saved);
        CHECK_STR(page(960), t[i].shown);
        CHECK_STR(kept, t[i].saved);
    }
    /* A letter the page's font may not have: the position's name. */
    russian = 1;
    snprintf(kept, sizeof kept, "Q");
    CHECK_STR(page(960), "Q");
    russian = 0;
}

static void prompt_fits(void)
{
    static const int widths[] = {640, 960, 1200, 1440, 1920};
    int i, h;

    open_page();
    for (i = 0; i < 5; i++) {
        click(ID_BIND + control);
        CHECK_STR(page(widths[i]), "Press a key");
        for (h = 0; h < nhits; h++)
            if (hits[h].id == ID_BIND + control)
                CHECK(shown_end <= hits[h].x + hits[h].w - 6);
        press(SDL_SCANCODE_ESCAPE);
    }
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    CHECK(ui_font_init() == 0);
    saves_the_position();
    escape_keeps();
    shows_older_settings();
    prompt_fits();
    if (failures) {
        fprintf(stderr, "key_names: %d failed\n", failures);
        return 1;
    }
    printf("key_names: ok\n");
    return 0;
}
