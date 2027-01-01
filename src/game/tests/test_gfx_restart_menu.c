/* The Options > Graphics page itself (gfx_menu.c, gfx_restart.c,
 * menu_fit.c) as DoOptions runs it, frame by frame, over a stub font, stub
 * settings and stand-ins for the game's three Options menus: the Restart
 * now line comes and goes with the page open, the game's own count of the
 * lines and its highlight follow, and it all stays between the title and
 * the prompts. show() and read() are the parts of the game's show_optmenu
 * and do_optmenu that the page depends on. */
#include <stdio.h>
#include <string.h>

#include "game/options.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_video_options.h"
#include "gfx_restart.h"
#include "menu_fit.h"
#include "prefs_save.h"

void gdl_gfx_menu_install(void);
void gdl_gfx_menu_open(OPTMENU *menu, OPTMENU *from);
void gdl_gfx_menu_do(OPTMENU *menu, int res);
extern OPTMENU gdl_gfx_options;

/* ---- the game's side ---- */
OPTMENU title_options, tower_options, game_options, audio_options;
int OPTMENU_FONT = 3, OPTMENU_MARGIN_TITLE = 32, optmenu_rgb_text[3] = {200, 180, 40};
static char three_names[3][8] = {"Audio", "Game", "Compass"};
static OPTMENU_ENTRY three[3][5], audio[2];
static char scroll[] = "scroll", audio_name[] = "Volume";
static const char *note;
static int note_y;

int FontHeight(int font, float scale)
{
    (void)font;
    return (int)(36.0f * scale); /* the desktop's nine lines are tight */
}
int FontStringWidth(char *s, int font, float scale)
{
    (void)font;
    return (int)((float)strlen(s) * 14.0f * scale);
}
struct FontMessage *DrawTextScaled(int x, int y, int font, int color, float scale, char *str)
{
    (void)x;
    (void)font;
    (void)color;
    (void)scale;
    note = str;
    note_y = y;
    return NULL;
}
void AudioCursorH(void)
{
}

/* ---- the port's ---- */
GdlConfig gdl_config;
int gdl_video_view_w, gdl_video_view_scale;
static int net, restarts;
#define N 9
static const char *const names[N] = {"Frame Rate", "Resolution",    "Widescreen", "Fullscreen",    "Vsync",
                                     "Anti Aliasing", "Anisotropy", "Screen Filter", "HD Textures"};
static int value[N];

int gdl_net_active(void)
{
    return net;
}
int gdl_prefs_mine(int pidx)
{
    return pidx == 0;
}
int gdl_video_option_count(void)
{
    return N;
}
const char *gdl_video_option_label(int i)
{
    return i >= 0 && i < N ? names[i] : "";
}
const char *gdl_video_option_value(int i)
{
    return value[i] ? "Off" : "On";
}
void gdl_video_option_each_word(int i, void (*fn)(const char *word, void *ctx), void *ctx)
{
    (void)i;
    fn("On", ctx);
    fn("Import pack", ctx);
}
int gdl_video_option_restart(int i)
{
    return i == 0 || i == N - 1;
}
int gdl_video_option_pending(int i)
{
    return gdl_video_option_restart(i) && value[i];
}
void gdl_video_option_step(int i, int dir)
{
    (void)dir;
    value[i] = !value[i];
}
void gdl_video_options_open(void)
{
}
int gdl_video_options_close(void)
{
    return 0;
}
static void restart(void)
{
    restarts++;
}

/* The menus GDL_MENU_FIT finds: the four it skips, and enough others. */
#define A19(m) {"a", m}, {"b", m}, {"c", m}, {"d", m}, {"e", m}, {"f", m}, {"g", m}, {"h", m}, {"i", m}, {"j", m}, \
               {"k", m}, {"l", m}, {"m", m}, {"n", m}, {"o", m}, {"p", m}, {"q", m}, {"r", m}, {"s", m}
const GdlMenuFitMenu gdl_menu_fit_menus[] = {{"title_menu", &title_options},
                                             {"sel_def_menu", &title_options},
                                             {"gdl_gfx_options", &gdl_gfx_options},
                                             {"gdl_btn_options", &title_options},
                                             A19(&audio_options),
                                             {0, 0}};
void gdl_btn_menu_install(void);
void gdl_btn_menu_install(void)
{
}
void gdl_btn_menu_fit_check(void)
{
}

static int fails;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                        \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

/* ---- DoOptions with the page up ---- */
enum { NONE, UP, DOWN, LEFT, RIGHT, A, B };

/* show_optmenu: every entry up to the first with no text, from menu->y. */
static int show(OPTMENU *m)
{
    int i, y = m->y;

    for (i = 0; m->entries[i].desc; i++) {
        m->entries[i].y = y;
        y += m->entries[i].dy + FontHeight(OPTMENU_FONT, m->scale);
    }
    return i;
}

/* do_optmenu, after its count of the entries: that is only made while
 * nentries is 0, and a highlight past the last goes back to the first. */
static int read(OPTMENU *m, int press)
{
    while (m->entries[m->choice].sel < 0)
        m->choice++;
    if (m->choice >= m->nentries)
        m->choice = 0;
    switch (press) {
    case A: return m->entries[m->choice].arg;
    case B: return -1;
    case LEFT: return 3;
    case RIGHT: return 4;
    case DOWN: m->choice = m->choice + 1 < m->nentries ? m->choice + 1 : 0; return 1;
    case UP: m->choice = m->choice > 0 ? m->choice - 1 : m->nentries - 1; return 1;
    }
    return 0;
}

static int drawn; /* lines the last frame drew */
static void frame(int press)
{
    OPTMENU *m = &gdl_gfx_options;
    int bottom = gdl_menu_fit_bottom(m), res;

    note = NULL;
    drawn = show(m);
    CHECK(m->entries[drawn - 1].y + FontHeight(OPTMENU_FONT, m->scale) <= bottom && m->y >= gdl_menu_fit_top(m));
    res = read(m, press);
    gdl_gfx_menu_do(m, res);
    if (note)
        CHECK(note_y > m->entries[N - 1].y && note_y + FontHeight(OPTMENU_FONT, m->scale * 0.8f) <= bottom);
}

/* A press, then the frame after it, which shows what the press changed. */
static void press(int b)
{
    OPTMENU *m = &gdl_gfx_options;
    int i;

    frame(b);
    frame(NONE);
    for (i = 0; m->entries[i].desc; i++)
        ;
    CHECK(i == drawn && m->nentries == drawn && m->choice >= 0 && m->choice < drawn);
    /* The prompts: Select on the line, Change on a setting. */
    CHECK((m->flags & 0xf) == (m->choice < N ? 5 : 3));
}

static void open_page(OPTMENU *from)
{
    OPTMENU *m = &gdl_gfx_options;
    int i;

    /* start_optmenu, then what the patch adds after it. */
    if (!m->nentries) {
        for (i = 0; m->entries[i].desc; i++)
            ;
        m->nentries = i;
    }
    gdl_gfx_menu_open(m, from);
    press(NONE);
    CHECK(m->choice == 0);
}

static void menu(OPTMENU *m, OPTMENU_ENTRY *e, int n)
{
    int i;

    memset(m, 0, sizeof *m);
    for (i = 0; i < n; i++)
        e[i].desc = n == 1 ? audio_name : three_names[i];
    m->title = scroll;
    m->titlescale = 1.2f;
    m->x = 128;
    m->y = m->width = m->height = -1;
    m->entries = e;
    m->flags = 0xf5; /* Back, Change */
    m->msgy = 304;
    m->scale = 0.8f;
    m->blitdesc = scroll;
    m->blitx = -1;
    m->blity = 8;
    m->blitw = 480;
    m->blith = 360;
}

int main(void)
{
    OPTMENU *m = &gdl_gfx_options;

    menu(&title_options, three[0], 3);
    menu(&tower_options, three[1], 3);
    menu(&game_options, three[2], 3);
    menu(&audio_options, audio, 1);
    gdl_gfx_restart_hook = restart;
    gdl_gfx_menu_install();
    CHECK(title_options.entries[3].desc && !strcmp(title_options.entries[3].desc, "Graphics"));

    /* The title screen's page: the note, then the line in its place. */
    open_page(&title_options);
    CHECK(drawn == N && note == gdl_gfx_note_applies);
    press(DOWN);
    CHECK(drawn == N && !note);
    press(UP);
    press(RIGHT);
    CHECK(value[0] && drawn == N + 1 && !note && !strcmp(m->entries[N].desc, "Restart now") && m->choice == 0);
    press(LEFT); /* undone: gone, and the note is back */
    CHECK(!value[0] && drawn == N && note == gdl_gfx_note_applies && m->choice == 0);
    press(A);
    CHECK(value[0] && drawn == N + 1);
    press(B);

    /* Still there when the page opens again; not in the Tower or a level. */
    open_page(&tower_options);
    CHECK(drawn == N && note == gdl_gfx_note_title);
    open_page(&title_options);
    CHECK(drawn == N + 1 && !note);
    open_page(&game_options);
    CHECK(drawn == N && note == gdl_gfx_note_title);
    press(UP);
    CHECK(m->choice == N - 1); /* up from the first is the last setting */

    /* On the line left and right change nothing; A starts the game again. */
    open_page(&title_options);
    press(UP);
    CHECK(m->choice == N);
    press(LEFT);
    press(RIGHT);
    CHECK(m->choice == N && value[0] && !value[1] && !value[N - 1] && !restarts);
    press(DOWN);
    CHECK(m->choice == 0);
    press(UP);
    press(A);
    CHECK(restarts == 1);
    /* This one couldn't: the page goes on without the line. */
    CHECK(drawn == N && m->choice == N - 1 && note == gdl_gfx_note_applies);

    /* In a session: no line for anyone, and no step for another's menu. */
    gdl_gfx_restart_hook = restart;
    net = 1;
    open_page(&title_options);
    CHECK(drawn == N && note == gdl_gfx_note_applies);
    m->pidx = 1;
    press(RIGHT);
    CHECK(value[0] && drawn == N);
    m->pidx = 0;
    net = 0;

    /* The fit check measures the line and both notes with the rest. */
    CHECK(gdl_menu_fit_check() == 0);

    printf(fails ? "gfx_menu: %d FAILED\n" : "gfx_menu: ok\n", fails);
    return fails ? 1 : 0;
}
