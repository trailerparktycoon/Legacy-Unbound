/* Options > Graphics in the game's own menus (gfx_menu.c, menu_fit.c): the
 * three Options menus keep their entries and get one more, once; the page
 * says what each setting is, in one column inside the scroll; a press
 * changes the highlighted line and no other, and in a LAN or online game
 * only on the console of the player whose menu it is.
 *
 * The settings (gdl_video_options.h), the font and the drawing are
 * stand-ins, and the headers are those in fake/, so this runs without the
 * game's files or the decomp. */
#include <stdio.h>
#include <string.h>

#include "game/fontmsg.h"
#include "game/options.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_video_options.h"
#include "menu_fit.h"
#include "prefs_save.h"

void gdl_gfx_menu_install(void);
void gdl_gfx_menu_open(OPTMENU *menu, OPTMENU *from);
void gdl_gfx_menu_do(OPTMENU *menu, int res);
extern OPTMENU gdl_gfx_options;

#define CHOICE_LEFT 3 /* do_optmenu's answers */
#define CHOICE_RIGHT 4
#define GRAPHICS_ARG 60

static int fails;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                        \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

/* The settings: the page only knows them through these. */
#define LINES 4
#define WORDS 3
static const struct {
    const char *label;
    const char *word[WORDS];
    int restart;
} settings[LINES] = {
    {"Frame Rate", {"60 fps", "30 fps", "15 fps"}, 1},
    {"Resolution", {"Auto (1440p)", "640x480", "5120x3840"}, 0},
    {"Vsync", {"On", "Off", "Half"}, 0},
    {"HD Textures", {"On", "Off", "No pack"}, 1},
};
static int now[LINES], steps, last_line, last_dir, opened, closed;
static const char *other_word; /* Resolution's words changed as the game ran */

GdlConfig gdl_config;
int gdl_video_view_w, gdl_video_view_scale;

int gdl_net_active(void)
{
    return 0;
}

int gdl_video_option_count(void)
{
    return LINES;
}
const char *gdl_video_option_label(int i)
{
    return settings[i].label;
}
const char *gdl_video_option_value(int i)
{
    return i == 1 && other_word ? other_word : settings[i].word[now[i]];
}
void gdl_video_option_each_word(int i, void (*fn)(const char *word, void *ctx), void *ctx)
{
    int k;

    for (k = 0; k < WORDS; k++)
        fn(settings[i].word[k], ctx);
}
int gdl_video_option_restart(int i)
{
    return settings[i].restart;
}
int gdl_video_option_pending(int i)
{
    (void)i;
    return 0;
}
void gdl_video_option_step(int i, int dir)
{
    now[i] = (now[i] + dir + WORDS) % WORDS;
    steps++;
    last_line = i;
    last_dir = dir;
}
void gdl_video_options_open(void)
{
    opened++;
}
int gdl_video_options_close(void)
{
    closed++;
    return 0;
}

/* Whose menu it is (prefs_save.c). */
static int my_player = -1; /* -1: no session, everyone's */
int gdl_prefs_mine(int pidx)
{
    return my_player < 0 || pidx == my_player;
}

/* The game: a font 20 wide and 16 tall at full size, and its menus. */
int OPTMENU_FONT = 1, OPTMENU_MARGIN_TITLE = 10, optmenu_rgb_text[3] = {255, 255, 255};
static int notes, beeps;

int FontHeight(int font, float scale)
{
    (void)font;
    return (int)(16 * scale);
}
int FontStringWidth(char *s, int font, float scale)
{
    (void)font;
    return (int)((float)strlen(s) * 20 * scale + 0.5f);
}
struct FontMessage *DrawTextScaled(int x, int y, int font, int color, float scale, char *str)
{
    (void)x, (void)y, (void)font, (void)color, (void)scale;
    notes += strstr(str, "restart") != NULL;
    return NULL;
}
void AudioCursorH(void)
{
    beeps++;
}

static OPTMENU_ENTRY title_entries[] = {{"Controls", 1, 0, NULL, 0}, {"Audio", 2, 0, NULL, 0}, {NULL, 0, 0, NULL, 0}};
static OPTMENU_ENTRY tower_entries[] = {{"Resume", 3, 0, NULL, 0}, {"Audio", 2, 4, NULL, 0}, {"Quit", 5, 0, NULL, 0},
                                        {NULL, 0, 0, NULL, 0}};
static OPTMENU_ENTRY game_entries[] = {{"Resume", 3, 0, NULL, 0}, {NULL, 0, 0, NULL, 0}};
static char scroll[] = "scroll", audio_title[] = "Audio";
OPTMENU title_options = {1, 1, NULL, 0, 10, 20, 30, title_entries, 0, 0, 1, scroll, 0, 0, 0, 0, 0, 0, 0, 0, 2};
OPTMENU tower_options = {2, 1, NULL, 0, 10, 20, 30, tower_entries, 0, 0, 1, scroll, 0, 0, 0, 0, 0, 0, 0, 0, 3};
OPTMENU game_options = {3, 1, NULL, 0, 10, 20, 30, game_entries, 0, 0, 1, scroll, 0, 0, 0, 0, 0, 0, 0, 0, 1};
OPTMENU audio_options = {9, 1, audio_title, 200, 50, 60, 70, NULL, 1, 300, 1, scroll, -1, 20, 448, 340, 1, 1, 2, 3, 4};

/* menu_fit.c's check of the real menus, not run here. */
const GdlMenuFitMenu gdl_menu_fit_menus[] = {{NULL, NULL}};
void gdl_btn_menu_install(void)
{
}
void gdl_btn_menu_fit_check(void)
{
}

/* menu's entries are its own (n of them, unchanged), then Graphics. */
static int has_graphics(const OPTMENU *menu, const OPTMENU_ENTRY *own, int n)
{
    const OPTMENU_ENTRY *e = menu->entries;
    int i;

    for (i = 0; i < n; i++)
        if (e == own || e[i].desc != own[i].desc || e[i].arg != own[i].arg || e[i].dy != own[i].dy)
            return 0;
    return !own[n].desc && e[n].desc && strcmp(e[n].desc, "Graphics") == 0 && e[n].arg == GRAPHICS_ARG &&
           !e[n + 1].desc &&
           /* laid out again, with room for it */
           menu->y == -1 && menu->width == -1 && menu->height == -1 && menu->nentries == 0;
}

static void test_entry(void)
{
    int k;

    for (k = 0; k < 2; k++) { /* DoOptions calls it at every menu's start */
        gdl_gfx_menu_install();
        CHECK(has_graphics(&title_options, title_entries, 2));
        CHECK(has_graphics(&tower_options, tower_entries, 3));
        CHECK(has_graphics(&game_options, game_entries, 1));
    }
    /* A page of its own: not the Audio page's title or lines, nor closed or
     * scrolled because that one was. */
    CHECK(strcmp(gdl_gfx_options.title, "Graphics") == 0 && gdl_gfx_options.mode != audio_options.mode);
    CHECK(!gdl_gfx_options.active && !gdl_gfx_options.finish && !gdl_gfx_options.choice);
}

/* The page opened, as DoOptions does it: start_optmenu counts the lines. */
static OPTMENU *open_page(int pidx)
{
    OPTMENU *m = &gdl_gfx_options;

    for (m->nentries = 0; m->entries[m->nentries].desc; m->nentries++)
        m->entries[m->nentries].y = 100 + 20 * m->nentries;
    m->choice = 7;
    m->pidx = pidx;
    gdl_gfx_menu_open(m, &tower_options); /* Restart now, the title screen's: test_gfx_restart_menu.c */
    CHECK(m->nentries == LINES && m->choice == 0);
    return m;
}

/* Each line is a setting's name, then its value, the values one under the
 * other, and none runs past the scroll. */
static int lines_right(const OPTMENU *m)
{
    int i, column = 0, ok = 1;

    for (i = 0; i < LINES; i++) {
        const char *t = m->entries[i].desc, *label = settings[i].label, *value = gdl_video_option_value(i);
        size_t n = strlen(label), at = n + strspn(t + n, " ");
        if (strncmp(t, label, n) != 0 || at < n + 2 || strcmp(t + at, value) != 0 || (i && (int)at != column) ||
            m->x + gdl_menu_fit_width(t, m->scale) > gdl_menu_fit_right(m)) {
            printf("line %d: \"%s\" (%s, %s)\n", i, t, label, value);
            ok = 0;
        }
        column = (int)at;
    }
    return ok;
}

static void test_steps(void)
{
    OPTMENU *m = open_page(0);
    int i, r;

    CHECK(opened == 1 && lines_right(m));
    for (i = 0; i < LINES; i++) {
        m->choice = i;
        steps = beeps = 0;
        gdl_gfx_menu_do(m, CHOICE_RIGHT);
        CHECK(steps == 1 && last_line == i && last_dir > 0 && lines_right(m));
        gdl_gfx_menu_do(m, CHOICE_LEFT);
        CHECK(steps == 2 && last_line == i && last_dir < 0 && lines_right(m));
        /* A on a line answers with the line's own number. */
        gdl_gfx_menu_do(m, m->entries[i].arg);
        CHECK(steps == 3 && last_line == i && last_dir > 0 && lines_right(m) && beeps == 3);
        /* Moving up and down, or nothing: no change. */
        for (r = 0; r <= 2; r++)
            gdl_gfx_menu_do(m, r);
        gdl_gfx_menu_do(m, GRAPHICS_ARG);
        gdl_gfx_menu_do(m, GRAPHICS_ARG + LINES + 1);
        CHECK(steps == 3 && beeps == 3 && lines_right(m));
    }
    /* Resolution's pixels follow the renderer a frame after a step. */
    other_word = "1704x960";
    gdl_gfx_menu_do(m, 0);
    CHECK(lines_right(m));
    other_word = NULL;
    gdl_gfx_menu_do(m, 0);
    CHECK(lines_right(m));
    /* B and START leave, saving what is not saved yet. */
    steps = closed = 0;
    gdl_gfx_menu_do(m, -1);
    CHECK(closed == 1 && steps == 0);
    gdl_gfx_menu_do(m, -2);
    CHECK(closed == 2 && steps == 0);
}

/* Every console of a LAN or online game runs the page of the player who
 * opened it; the others' settings don't move. */
static void test_session(void)
{
    OPTMENU *m;
    int was[LINES], r;

    memcpy(was, now, sizeof was);
    my_player = 0;
    m = open_page(2);
    steps = 0;
    for (r = CHOICE_LEFT; r <= CHOICE_RIGHT; r++)
        gdl_gfx_menu_do(m, r);
    for (r = 0; r < LINES; r++)
        gdl_gfx_menu_do(m, m->entries[r].arg);
    CHECK(steps == 0 && memcmp(was, now, sizeof was) == 0);
    my_player = 2;
    gdl_gfx_menu_do(m, CHOICE_RIGHT);
    CHECK(steps == 1);
    my_player = -1;
}

/* The note under the list is there on the lines that wait for a restart,
 * and not while the page closes. */
static void test_restart_note(void)
{
    OPTMENU *m = open_page(0);
    int i;

    for (i = 0; i < LINES; i++) {
        m->choice = i;
        notes = 0;
        gdl_gfx_menu_do(m, 0);
        CHECK(notes == settings[i].restart);
        m->finish = 1;
        gdl_gfx_menu_do(m, 0);
        CHECK(notes == settings[i].restart);
        m->finish = 0;
    }
}

/* A scroll too narrow for a value: it loses its part in brackets first, and
 * is cut only when that isn't enough; it never runs off the scroll. */
static void test_narrow(void)
{
    OPTMENU *m;
    const char *t;
    int was = gdl_gfx_options.blitw;

    now[1] = 0;
    gdl_gfx_options.blitw = 400;
    m = open_page(0);
    t = m->entries[1].desc;
    CHECK(strlen(t) > 4 && strcmp(t + strlen(t) - 5, " Auto") == 0);
    CHECK(m->x + gdl_menu_fit_width(t, m->scale) <= gdl_menu_fit_right(m));
    now[1] = 2;
    gdl_gfx_options.blitw = 320;
    m = open_page(0);
    t = m->entries[1].desc;
    CHECK(strlen(t) > 4 && strcmp(t + strlen(t) - 3, "...") == 0);
    CHECK(m->x + gdl_menu_fit_width(t, m->scale) <= gdl_menu_fit_right(m));
    gdl_gfx_options.blitw = was;
}

int main(void)
{
    test_entry();
    test_steps();
    test_session();
    test_restart_note();
    test_narrow();
    if (fails)
        return 1;
    printf("gfx_menu: ok\n");
    return 0;
}
