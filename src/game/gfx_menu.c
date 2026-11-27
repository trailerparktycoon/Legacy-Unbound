/* Options > Graphics: a page of the game's own option menus for the port's
 * [video] settings (gdl_video_options.h, docs/pc-settings.md).
 *
 * The three Options menus (the title screen's, the Tower's and the one in
 * a level) get a Graphics entry after their last one. Choosing it opens a
 * menu made like the Audio page (the same scroll, fonts, colours and
 * button prompts: Back, and the left/right Change prompt), one line per
 * setting, its value in a column after the names (the font has no
 * ':'). Left and right, or A, step the highlighted
 * setting. Back saves the changed ones to gdl.ini. A line under the list
 * says when the highlighted setting takes a restart.
 *
 * The game's DoOptions and OptionsStart call in here through
 * src/game/patches.txt; the decomp itself is unchanged, and the matching
 * build never sees any of it. GDL_GFX_ARG and GDL_GFX_MODE are the same
 * numbers there: an entry arg and a menu mode the game doesn't use. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "game/fontmsg.h"
#include "game/options.h"
#include "gdl_video_options.h"

#define GDL_GFX_ARG 60  /* the Graphics entry; its settings are 61 on */
#define GDL_GFX_MODE 40 /* the Graphics menu's mode */
#define MAX_ENTRIES 16

extern OPTMENU title_options;
extern OPTMENU tower_options;
extern OPTMENU game_options;
extern OPTMENU audio_options;
extern int OPTMENU_FONT;
extern int optmenu_rgb_text[3];
int FontHeight(int font, float scale);
int FontStringWidth(char *s, int font, float scale);
void AudioCursorH(void);

OPTMENU gdl_gfx_options;

static char gfx_title[] = "Graphics";
static char gfx_entry[] = "Graphics";
static char note_restart[] = "Applies when the game restarts";
static OPTMENU_ENTRY gfx_entries[MAX_ENTRIES];
static char gfx_text[MAX_ENTRIES][96];
static int gfx_count;
static OPTMENU_ENTRY options_entries[3][MAX_ENTRIES];

/* A copy of menu's entries with Graphics after the last; the menu lays
 * itself out again from them (its first start sets y, width and height
 * from the entries when they are -1, as these three have them). */
static void add_entry(OPTMENU *menu, OPTMENU_ENTRY *copy)
{
    int n = 0;

    if (!menu->entries)
        return;
    while (menu->entries[n].desc && n < MAX_ENTRIES - 2) {
        copy[n] = menu->entries[n];
        n++;
    }
    memset(&copy[n], 0, sizeof(copy[n]) * 2);
    copy[n].desc = gfx_entry;
    copy[n].arg = GDL_GFX_ARG;
    menu->entries = copy;
    menu->nentries = 0;
    menu->y = -1;
    menu->width = -1;
    menu->height = -1;
}

/* Each entry's "Label   Value", the values lined up in one column: the
 * labels are padded with spaces to the longest one's width. */
static void compose(void)
{
    float scale = gdl_gfx_options.scale;
    int i, col = 0, space;
    char sp[] = " ";

    space = FontStringWidth(sp, OPTMENU_FONT, scale);
    if (space < 1)
        space = 1;
    for (i = 0; i < gfx_count; i++) {
        int w = FontStringWidth((char *)gdl_video_option_label(i), OPTMENU_FONT, scale);
        if (w > col)
            col = w;
    }
    col += space * 2;
    for (i = 0; i < gfx_count; i++) {
        char *t = gfx_text[i];
        size_t n;
        snprintf(t, sizeof gfx_text[i], "%s", gdl_video_option_label(i));
        n = strlen(t);
        while (n + 1 < sizeof gfx_text[i] - 16 && FontStringWidth(t, OPTMENU_FONT, scale) + space <= col) {
            t[n++] = ' ';
            t[n] = 0;
        }
        snprintf(t + n, sizeof gfx_text[i] - n, "%s", gdl_video_option_value(i));
    }
}

/* Once, before the game starts its first options menu (DoOptions). */
void gdl_gfx_menu_install(void)
{
    static int done;
    int i, n;

    if (done)
        return;
    done = 1;
    add_entry(&title_options, options_entries[0]);
    add_entry(&tower_options, options_entries[1]);
    add_entry(&game_options, options_entries[2]);

    /* The Audio page's look, with no sliders: its entries' extra space
     * is theirs, so these get none. */
    gdl_gfx_options = audio_options;
    memset((char *)&gdl_gfx_options + offsetof(OPTMENU, active), 0,
           sizeof(OPTMENU) - offsetof(OPTMENU, active));
    gdl_gfx_options.mode = GDL_GFX_MODE;
    gdl_gfx_options.title = gfx_title;
    gdl_gfx_options.y = -1;
    gdl_gfx_options.width = -1;
    gdl_gfx_options.height = -1;
    /* Smaller than Audio's, so eight lines fit between the title and the
     * button prompts. */
    gdl_gfx_options.scale = 0.7f;
    gdl_gfx_options.entries = gfx_entries;
    n = gdl_video_option_count();
    if (n > MAX_ENTRIES - 1)
        n = MAX_ENTRIES - 1;
    gfx_count = n;
    for (i = 0; i < n; i++) {
        gfx_entries[i].desc = gfx_text[i];
        gfx_entries[i].arg = GDL_GFX_ARG + 1 + i;
    }
}

/* DoOptions, as it starts the page. */
void gdl_gfx_menu_open(OPTMENU *menu)
{
    gdl_video_options_open();
    compose();
    menu->choice = 0;
}

/* DoOptions each frame the page is up, after it is drawn and read: res is
 * do_optmenu's answer (3 and 4 left and right, an entry's arg for A, -1
 * and -2 leaving). */
void gdl_gfx_menu_do(OPTMENU *menu, int res)
{
    int n = gdl_video_option_count();
    int i = menu->choice;

    if (res == 3 || res == 4) {
        gdl_video_option_step(i, res == 3 ? -1 : 1);
        compose();
        AudioCursorH();
    } else if (res > GDL_GFX_ARG && res <= GDL_GFX_ARG + n) {
        gdl_video_option_step(res - GDL_GFX_ARG - 1, 1);
        compose();
        AudioCursorH();
    } else if (res == -1 || res == -2) {
        gdl_video_options_close();
        return;
    }
    if (menu->finish || !gdl_video_option_restart(menu->choice) || menu->nentries <= 0)
        return;
    {
        /* Under the last line, centred on the scroll. */
        int dh = FontHeight(OPTMENU_FONT, menu->scale);
        int y = menu->entries[menu->nentries - 1].y + dh + 2;
        int color = (optmenu_rgb_text[0] & 0xff) << 16 | (optmenu_rgb_text[1] & 0xff) << 8 |
                    (optmenu_rgb_text[2] & 0xff);
        DrawTextScaled(-256, y, OPTMENU_FONT, color, menu->scale * 0.8f, note_restart);
    }
}
