/* The option menus' scroll and the text on it (menu_fit.h).
 *
 * The menus draw in a 512 x 384 screen, the middle 4:3 of the window at
 * every aspect, and the scroll (the menu's blit) is the same there on every
 * platform. Its paper ends a curl short of the blit's edges: the text keeps
 * MARGIN inside them, the widest the game's own menus come.
 *
 * GDL_MENU_FIT=N (CI, docs/build.md): on frame N, once the game's font is
 * loaded, measure every line the menus can show (the game's own menus with
 * the port's entries added, and every value of the port's pages at each
 * aspect), print each overflow and exit 1 if there was one, else 0. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/options.h"
#include "menu_fit.h"

#define MARGIN 32

extern int OPTMENU_FONT;
extern int OPTMENU_MARGIN_TITLE;
int FontStringWidth(char *s, int font, float scale);
int FontHeight(int font, float scale);

int gdl_menu_fit_left(const OPTMENU *menu)
{
    int x = menu->blitx < 0 ? 256 - menu->blitw / 2 : menu->blitx;
    return x + MARGIN;
}

int gdl_menu_fit_right(const OPTMENU *menu)
{
    return gdl_menu_fit_left(menu) - 2 * MARGIN + menu->blitw;
}

/* Under the title (drawn from blity + OPTMENU_MARGIN_TITLE), or inside
 * the scroll's top where there is none. */
int gdl_menu_fit_top(const OPTMENU *menu)
{
    if (!menu->title)
        return menu->blity + MARGIN;
    return menu->blity + OPTMENU_MARGIN_TITLE + FontHeight(OPTMENU_FONT, menu->titlescale);
}

/* Above the prompts (drawn from msgy down), or inside the scroll's bottom
 * where there are none. */
int gdl_menu_fit_bottom(const OPTMENU *menu)
{
    if (menu->flags & 0xf)
        return menu->msgy - 2;
    return menu->blity + menu->blith - MARGIN;
}

int gdl_menu_fit_line_height(const OPTMENU *menu)
{
    return FontHeight(OPTMENU_FONT, menu->scale);
}

int gdl_menu_fit_list_y(const OPTMENU *menu, int n)
{
    int i, h = 0;

    for (i = 0; i < n; i++)
        h += menu->entries[i].dy + gdl_menu_fit_line_height(menu);
    if (menu->y == -1)
        return 192 - h / 2;
    return menu->y < 0 ? -menu->y - h / 2 : menu->y;
}

int gdl_menu_fit_width(const char *s, float scale)
{
    return FontStringWidth((char *)s, OPTMENU_FONT, scale);
}

int gdl_menu_fit_cut(char *s, int w, float scale)
{
    size_t n = strlen(s);
    char dots[] = "...";
    int dw = gdl_menu_fit_width(dots, scale);

    if (gdl_menu_fit_width(s, scale) <= w)
        return 0;
    while (n > 0 && (s[n] = 0, gdl_menu_fit_width(s, scale) + dw > w))
        n--;
    while (n > 0 && s[n - 1] == ' ')
        s[--n] = 0;
    snprintf(s + n, 4, "%s", dots);
    return 1;
}

float gdl_menu_fit_scale(const char *s, float scale, int w)
{
    int i;

    for (i = 0; i < 20 && gdl_menu_fit_width(s, scale) > w; i++)
        scale *= 0.97f;
    return scale;
}

static int lines, overflows;

void gdl_menu_fit_line(const char *page, const char *text, int left, int right, const OPTMENU *menu,
                       int cut)
{
    int l = gdl_menu_fit_left(menu), r = gdl_menu_fit_right(menu);

    static char said[64][96];
    static int nsaid;
    int i;

    lines++;
    if (left >= l && right <= r && !cut)
        return;
    for (i = 0; i < nsaid; i++)
        if (strncmp(said[i], text, sizeof said[i] - 1) == 0)
            return; /* the same line at another aspect */
    if (nsaid < 64)
        snprintf(said[nsaid++], sizeof said[0], "%s", text);
    overflows++;
    if (cut)
        printf("gdl: menu fit: %s: \"%s\" was cut to fit the scroll\n", page, text);
    else
        printf("gdl: menu fit: %s: \"%s\" runs %d past the scroll (x %d to %d, the text fits %d to %d)\n", page,
               text, left < l ? l - left : right - r, left, right, l, r);
}

void gdl_menu_fit_rows(const char *page, const char *what, int top, int bottom, const OPTMENU *menu)
{
    int t = gdl_menu_fit_top(menu), b = gdl_menu_fit_bottom(menu);

    if (getenv("GDL_MENU_FIT_ALL"))
        printf("ROWS %s %s %d..%d [%d..%d]\n", page, what, top, bottom, t, b);
    lines++;
    if (top >= t && bottom <= b)
        return;
    overflows++;
    printf("gdl: menu fit: %s: %s (y %d to %d) runs %d into the %s (lines fit %d to %d)\n", page, what, top,
           bottom, top < t ? t - top : bottom - b, top < t ? "title" : "button prompts", t, b);
}

/* The menus GDL_MENU_FIT finds (gdl_menu_fit_menus, generated) but can't
 * measure as a list on the scroll, each with why. Every other menu is
 * measured; one with no scroll that isn't here fails the check, as does a
 * name here that no longer exists, so the list can't go stale. */
static const struct {
    const char *name, *why;
} skipped[] = {
    {"title_menu", "the title screen's list, drawn on the title art with no scroll"},
    {"sel_def_menu", "character select's list, drawn on the select screen with no scroll"},
    {"gdl_gfx_options", "Options > Graphics: every value at every aspect, in gdl_gfx_menu_fit_check"},
    {"gdl_btn_options", "the Buttons page: each player's page as it scrolls, in gdl_btn_menu_fit_check"},
};
/* The menus the hand-kept list measured before discovery (#368): fewer
 * means discovery broke, not that menus went away. */
#define MIN_MEASURED 19

void gdl_gfx_menu_install(void);
void gdl_btn_menu_install(void);

static void game_menu_lines(const char *name, OPTMENU *menu)
{
    char sp[] = " ", line[160];
    int i, w, widest = 0;

    if (!menu->entries)
        return;
    /* A centred menu (x < 0) is laid out as wide as its widest line. */
    for (i = 0; menu->entries[i].desc; i++) {
        w = gdl_menu_fit_width(menu->entries[i].desc, menu->scale);
        if (menu->entries[i].desc1)
            w += gdl_menu_fit_width(sp, menu->scale) + gdl_menu_fit_width(menu->entries[i].desc1, menu->scale);
        if (w > widest)
            widest = w;
    }
    for (i = 0; menu->entries[i].desc; i++) {
        int x = menu->x >= 0 ? menu->x : -menu->x - widest / 2;
        snprintf(line, sizeof line, "%s%s%s", menu->entries[i].desc, menu->entries[i].desc1 ? " " : "",
                 menu->entries[i].desc1 ? menu->entries[i].desc1 : "");
        w = gdl_menu_fit_width(menu->entries[i].desc, menu->scale);
        if (menu->entries[i].desc1)
            w += gdl_menu_fit_width(sp, menu->scale) + gdl_menu_fit_width(menu->entries[i].desc1, menu->scale);
        gdl_menu_fit_line(name, line, x, x + w, menu, 0);
    }
    /* A menu with its y set where it starts (y not -1) is drawn there;
     * the rest are centred on the screen's middle. */
    if (menu->blitdesc) {
        int y = gdl_menu_fit_list_y(menu, i), h = 0, k;
        for (k = 0; k < i; k++)
            h += menu->entries[k].dy + gdl_menu_fit_line_height(menu);
        gdl_menu_fit_rows(name, "its lines", y, y + h, menu);
    }
}

static const char *skip_reason(const char *name)
{
    size_t i;

    for (i = 0; i < sizeof skipped / sizeof skipped[0]; i++)
        if (strcmp(skipped[i].name, name) == 0)
            return skipped[i].why;
    return NULL;
}

int gdl_menu_fit_check(void)
{
    const GdlMenuFitMenu *m;
    int measured = 0, skips = 0, broken = 0;
    size_t i;

    gdl_gfx_menu_install();
    gdl_btn_menu_install();
    lines = overflows = 0;
    for (m = gdl_menu_fit_menus; m->name; m++) {
        const char *why = skip_reason(m->name);
        if (why) {
            printf("gdl: menu fit: skipped %s: %s\n", m->name, why);
            skips++;
            continue;
        }
        if (!m->menu->blitdesc) {
            printf("gdl: menu fit: %s has no scroll: add it to menu_fit.c's skip list with why\n", m->name);
            broken++;
            continue;
        }
        game_menu_lines(m->name, m->menu);
        measured++;
    }
    for (i = 0; i < sizeof skipped / sizeof skipped[0]; i++) {
        for (m = gdl_menu_fit_menus; m->name && strcmp(m->name, skipped[i].name); m++)
            ;
        if (!m->name) {
            printf("gdl: menu fit: skip list names %s, which no longer exists\n", skipped[i].name);
            broken++;
        }
    }
    if (measured < MIN_MEASURED) {
        printf("gdl: menu fit: measured %d menus, fewer than the %d before discovery: is the generated list "
               "(gen_menu_list.py) missing some?\n",
               measured, MIN_MEASURED);
        broken++;
    }
    gdl_gfx_menu_fit_check();
    gdl_btn_menu_fit_check();
    printf("gdl: menu fit: %d menus measured, %d skipped\n", measured, skips);
    printf("gdl: menu fit: %d lines measured, %d overflow%s\n", lines, overflows, overflows == 1 ? "" : "s");
    fflush(stdout);
    return overflows || broken ? 1 : 0;
}
