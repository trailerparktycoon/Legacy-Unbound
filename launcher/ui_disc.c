/* "Game files" (ui_disc.h). */
#include "ui_disc.h"

#include "ui_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The launcher's theme (launcher_gui.c, ui_saves.c). */
#define BG UI_RGB(18, 19, 28)
#define LINE UI_RGB(38, 40, 56)
#define CARD UI_RGB(27, 29, 42)
#define SEL UI_RGB(34, 37, 58)
#define TEXT UI_RGB(236, 230, 216)
#define TEXT2 UI_RGB(201, 195, 182)
#define MUTED UI_RGB(169, 163, 154)
#define ACCENT UI_RGB(226, 178, 92)
#define ON_ACCENT UI_RGB(26, 20, 8)
#define BAD UI_RGB(229, 115, 115)
#define TITLE UI_RGB(255, 248, 234)
#define EYEBROW UI_RGB(243, 226, 184)

#define X0 56.0f
#define ROW_HIT 256
#define SEARCH_MS 1500

static void add_row(UiDisc *s, int kind, int at)
{
    if (s->nrows < (int)(sizeof s->rows / sizeof s->rows[0])) {
        s->rows[s->nrows].kind = kind;
        s->rows[s->nrows].at = at;
        s->nrows++;
    }
}

static void first_page(UiDisc *s)
{
    int i;

    s->dir[0] = 0;
    s->nrows = s->sel = s->top = 0;
    for (i = 0; i < s->nfound; i++)
        add_row(s, UI_DISC_ROW_FOUND, i);
    for (i = 0; i < s->nplaces; i++)
        add_row(s, UI_DISC_ROW_PLACE, i);
}

static void keep_shown(UiDisc *s)
{
    if (s->sel >= s->nrows)
        s->sel = s->nrows - 1;
    if (s->sel < 0)
        s->sel = 0;
    if (s->sel < s->top)
        s->top = s->sel;
    if (s->sel >= s->top + UI_DISC_SHOWN)
        s->top = s->sel - UI_DISC_SHOWN + 1;
}

/* dir's entries, 0 when it can't be read; from: the folder in it to stay
 * on, coming back up. */
static int enter(UiDisc *s, const char *dir, const char *from)
{
    char d[1024];
    int i, n;

    snprintf(d, sizeof d, "%s", dir); /* dir may be one of s's own */
    s->note[0] = 0;
    n = s->list ? gdl_disc_list(d, s->list, UI_DISC_LIST + 1) : -1;
    if (n < 0) {
        snprintf(s->note, sizeof s->note, "That folder can't be opened.");
        return 0;
    }
    if (n > UI_DISC_LIST)
        snprintf(s->note, sizeof s->note, "This folder holds more than fits in this list. If your disc image isn't "
                                          "here, move it to a folder with less in it.");
    snprintf(s->dir, sizeof s->dir, "%s", d);
    s->nlist = n;
    s->nrows = s->sel = s->top = 0;
    if (gdl_disc_check(d) != GDL_DISC_NOT_XBOX)
        add_row(s, UI_DISC_ROW_THIS, 0);
    add_row(s, UI_DISC_ROW_UP, 0);
    if (n > 0 && !from)
        s->sel = s->rows[0].kind == UI_DISC_ROW_THIS ? 0 : 1;
    for (i = 0; i < n; i++) {
        if (from && s->list[i].is_dir && strcmp(s->list[i].name, from) == 0)
            s->sel = s->nrows;
        add_row(s, s->list[i].is_dir ? UI_DISC_ROW_DIR : UI_DISC_ROW_IMAGE, i);
    }
    keep_shown(s);
    return 1;
}

static void go_up(UiDisc *s)
{
    char d[1024], leaf[256];
    size_t n;
    int i;

    s->note[0] = 0;
    /* A place opened from the first page goes back to it. */
    for (i = 0; i < s->nplaces; i++)
        if (strcmp(s->places[i].path, s->dir) == 0) {
            first_page(s);
            s->sel = s->nfound + i;
            keep_shown(s);
            return;
        }
    snprintf(d, sizeof d, "%s", s->dir);
    if (!gdl_disc_parent(d)) {
        first_page(s);
        return;
    }
    n = strlen(d);
    while (s->dir[n] == '/' || s->dir[n] == '\\')
        n++;
    snprintf(leaf, sizeof leaf, "%s", s->dir + n);
    /* The place itself, as it is written there ("C:\Games\"). */
    for (i = 0; i < s->nplaces; i++)
        if (strncmp(s->places[i].path, d, strlen(d)) == 0 && strlen(s->places[i].path) == strlen(d) + 1)
            snprintf(d, sizeof d, "%s", s->places[i].path);
    if (!enter(s, d, leaf)) /* a folder above that can't be read */
        first_page(s);
}

void ui_disc_open(UiDisc *s, const char *base, const char *now, const char *note)
{
    int sb = s->switch_buttons, la = s->launcher, qu = s->quits;
    const char *by = s->set_by;

    ui_disc_close(s);
    memset(s, 0, sizeof *s);
    s->switch_buttons = sb;
    s->set_by = by;
    s->launcher = la;
    s->quits = qu;
    s->list = (GdlDiscEntry *)malloc((UI_DISC_LIST + 1) * sizeof *s->list);
    snprintf(s->base, sizeof s->base, "%s", base ? base : "");
    snprintf(s->now, sizeof s->now, "%s", now ? now : "");
    s->nfound = gdl_disc_search(s->base, s->found, UI_DISC_FOUND, SEARCH_MS);
    s->nplaces = gdl_disc_places(s->base, s->places, UI_DISC_PLACES);
    first_page(s);
    snprintf(s->note, sizeof s->note, "%s", note ? note : "");
    printf("gdl: game files: %d disc image(s) of the game found, %d place(s) to look in\n", s->nfound, s->nplaces);
    fflush(stdout);
}

void ui_disc_close(UiDisc *s)
{
    free(s->list);
    s->list = NULL;
}

void ui_disc_refuse(UiDisc *s, const char *why)
{
    s->picked[0] = 0;
    snprintf(s->note, sizeof s->note, "That can't be used. %s", why);
}

static int take(UiDisc *s, const char *path)
{
    int r = gdl_disc_check(path);

    if (r != GDL_DISC_OK) {
        ui_disc_refuse(s, gdl_disc_check_text(r));
        return UI_DISC_KEEP;
    }
    snprintf(s->picked, sizeof s->picked, "%s", path);
    return UI_DISC_PICKED;
}

static int choose(UiDisc *s)
{
    const UiDiscRow *r;
    char p[1024];

    if (s->sel < 0 || s->sel >= s->nrows)
        return UI_DISC_KEEP;
    r = &s->rows[s->sel];
    switch (r->kind) {
    case UI_DISC_ROW_FOUND: return take(s, s->found[r->at]);
    case UI_DISC_ROW_PLACE: enter(s, s->places[r->at].path, NULL); return UI_DISC_KEEP;
    case UI_DISC_ROW_THIS: return take(s, s->dir);
    case UI_DISC_ROW_UP: go_up(s); return UI_DISC_KEEP;
    default: break;
    }
    gdl_disc_join(p, sizeof p, s->dir, s->list[r->at].name);
    if (r->kind == UI_DISC_ROW_IMAGE)
        return take(s, p);
    enter(s, p, NULL);
    return UI_DISC_KEEP;
}

void ui_disc_scroll(UiDisc *s, int rows)
{
    if (rows)
        s->clicked = -1; /* another row may be in its place */
    s->sel += rows;
    keep_shown(s);
}

int ui_disc_input(UiDisc *s, unsigned b)
{
    if (b & UI_DISC_B_UP)
        ui_disc_scroll(s, -1);
    if (b & UI_DISC_B_DOWN)
        ui_disc_scroll(s, 1);
    if (b & UI_DISC_B_LEFT)
        ui_disc_scroll(s, -UI_DISC_SHOWN);
    if (b & UI_DISC_B_RIGHT)
        ui_disc_scroll(s, UI_DISC_SHOWN);
    if (b & UI_DISC_B_BACK) {
        if (!s->dir[0]) {
            /* Closing the whole game takes a second press: the Switch's A,
             * its own menus' yes, is in this place, and one Back too many
             * out of the folders ends up here. */
            if (!s->quits || s->leaving)
                return UI_DISC_CLOSE;
            s->leaving = 1;
            return UI_DISC_KEEP;
        }
        go_up(s);
        return UI_DISC_KEEP;
    }
    if (b)
        s->leaving = 0;
    return b & (UI_DISC_B_OK | UI_DISC_B_START) ? choose(s) : UI_DISC_KEEP;
}

/* The place in hits under the pointer, or -1. */
static int under(const UiDisc *s, float x, float y)
{
    int i;

    for (i = s->nhits - 1; i >= 0; i--)
        if (x >= s->hits[i].x && x < s->hits[i].x + s->hits[i].w && y >= s->hits[i].y &&
            y < s->hits[i].y + s->hits[i].h)
            break;
    return i;
}

int ui_disc_click(UiDisc *s, float x, float y)
{
    int i = under(s, x, y), what;

    if (i < 0)
        return UI_DISC_KEEP;
    what = s->hits[i].what;
    if (what < ROW_HIT)
        return ui_disc_input(s, (unsigned)what);
    s->sel = what - ROW_HIT;
    return choose(s);
}

int ui_disc_mouse(UiDisc *s, float x, float y, int clicks)
{
    int i = under(s, x, y);

    /* SDL counts by time and distance, so two rows' clicks can be 1 and 2
     * as well: a double click's are in one place. With no click on the page
     * yet, the first one opened it. */
    if (clicks > 1 && (!s->clicked || (i >= 0 && s->hits[i].what >= ROW_HIT && s->clicked == i + 1))) {
        s->clicked = -1;
        return UI_DISC_KEEP;
    }
    s->clicked = i < 0 ? -1 : i + 1;
    return ui_disc_click(s, x, y);
}

int ui_disc_second(UiDisc *s, int clicks)
{
    int second = clicks > 1 && s->clicked > 0;

    s->clicked = 0;
    return second;
}

/* ---- drawing ---- */

static void hit(UiDisc *s, int what, float x, float y, float w, float h)
{
    if (s->nhits < (int)(sizeof s->hits / sizeof s->hits[0])) {
        s->hits[s->nhits].what = what;
        s->hits[s->nhits].x = x;
        s->hits[s->nhits].y = y;
        s->hits[s->nhits].w = w;
        s->hits[s->nhits].h = h;
        s->nhits++;
    }
}

/* As ui_saves.c's: a pad button and what it does, or a clickable one. */
static float pad_button(UiCanvas *c, UiDisc *s, float x, float y, int what, const char *label)
{
    const char *letter;

    if (s->launcher) {
        int main = what == UI_DISC_B_OK;
        float w = ui_text_width(c, UI_BOLD, 14, label) + 40;
        ui_round_rect(c, x, y - 24, w, 34, 8, main ? ACCENT : CARD);
        ui_round_frame(c, x, y - 24, w, 34, 8, 1, LINE);
        ui_center_text(c, UI_BOLD, 14, x, y - 24, w, 34, main ? ON_ACCENT : TEXT, label);
        hit(s, what, x, y - 24, w, 34);
        return x + w + 12;
    }
    letter = what == UI_DISC_B_UPDATE ? (s->switch_buttons ? "X" : "Y")
             : (what == UI_DISC_B_OK) == !s->switch_buttons ? "A" : "B";
    ui_circle(c, x + 11, y - 5, 11, UI_RGB(52, 54, 62));
    ui_ring(c, x + 11, y - 5, 11, 1, UI_RGB(90, 93, 108));
    ui_center_text(c, UI_BOLD, 12, x, y - 16, 22, 22, TEXT, letter);
    return ui_text(c, UI_REGULAR, 13, x + 30, y, TEXT2, label) + 26;
}

static const char *leaf_of(const char *path)
{
    const char *p, *leaf = path;

    for (p = path; *p; p++)
        if ((*p == '/' || *p == '\\') && p[1])
            leaf = p + 1;
    return leaf;
}

static void size_text(int64_t n, char *out, size_t cap)
{
    if (n >= (int64_t)1 << 30)
        snprintf(out, cap, "Disc image, %.1f GB", (double)n / 1073741824.0);
    else
        snprintf(out, cap, "Disc image, %d MB", (int)(n >> 20));
}

/* A row's name and the line beside it, in UTF-8. */
static void row_text(const UiDisc *s, const UiDiscRow *r, char *name, size_t nn, char *line, size_t ln)
{
    char up[1024];

    switch (r->kind) {
    case UI_DISC_ROW_FOUND:
        gdl_disc_shown(leaf_of(s->found[r->at]), name, nn);
        snprintf(up, sizeof up, "%s", s->found[r->at]);
        gdl_disc_parent(up);
        gdl_disc_shown(up, line, ln);
        break;
    case UI_DISC_ROW_PLACE:
        snprintf(name, nn, "%s", s->places[r->at].label);
        gdl_disc_shown(s->places[r->at].path, line, ln);
        break;
    case UI_DISC_ROW_THIS:
        snprintf(name, nn, "Use this folder");
        snprintf(line, ln, "It holds the files extracted from your disc");
        break;
    case UI_DISC_ROW_UP:
        snprintf(name, nn, "..");
        snprintf(line, ln, "Back up");
        break;
    default:
        gdl_disc_shown(s->list[r->at].name, name, nn);
        if (r->kind == UI_DISC_ROW_DIR)
            snprintf(line, ln, "Folder");
        else
            size_text(s->list[r->at].size, line, ln);
        break;
    }
}

void ui_disc_draw(UiCanvas *c, const UiDisc *cs, float w, float h)
{
    UiDisc *s = (UiDisc *)cs; /* the hits, as in ui_saves.c */
    float y = 146, bw = w - 2 * X0, x;
    char name[1200], line[1400], shown[1200], fit[500];
    int i;

    s->nhits = 0;
    ui_clear(c, BG);
    ui_text_tracked(c, UI_BOLD, 13, 3, X0, 52, EYEBROW, "GAME FILES");
    ui_text(c, UI_DISPLAY, 30, X0, 92, TITLE, "Choose your disc image");
    if (s->dir[0])
        snprintf(line, sizeof line, "In %s", gdl_disc_shown(s->dir, shown, sizeof shown));
    else if (s->set_by)
        snprintf(line, sizeof line, "%s is set (env.txt or a launch option): what you pick here lasts until the game closes.",
                 s->set_by);
    else if (s->now[0])
        snprintf(line, sizeof line, "Now: %s", gdl_disc_shown(s->now, shown, sizeof shown));
    else
        snprintf(line, sizeof line, "%s",
                 s->nfound ? "The .iso of your own US Xbox disc. Found on this device, or look in a folder:"
                           : "The .iso of your own US Xbox disc, whatever it's called. Look in:");
    ui_text(c, UI_REGULAR, 13, X0, 122, TEXT2, ui_fit_mid(c, UI_REGULAR, 13, bw - 90, line, fit, sizeof fit));
    for (i = s->top; i < s->nrows && i < s->top + UI_DISC_SHOWN; i++) {
        const UiDiscRow *r = &s->rows[i];
        int on = s->sel == i, image = r->kind == UI_DISC_ROW_FOUND || r->kind == UI_DISC_ROW_IMAGE;
        row_text(s, r, name, sizeof name, line, sizeof line);
        ui_round_rect(c, X0, y, bw, 38, 10, on ? SEL : CARD);
        ui_round_frame(c, X0, y, bw, 38, 10, on ? 2.5f : 1, on ? ACCENT : LINE);
        ui_text(c, UI_BOLD, 15, X0 + 16, y + 24, on ? TITLE : image ? TEXT : TEXT2,
                ui_fit_mid(c, UI_BOLD, 15, bw * 0.55f, name, fit, sizeof fit));
        ui_text(c, UI_REGULAR, 12, X0 + bw * 0.58f, y + 24, MUTED,
                ui_fit_mid(c, UI_REGULAR, 12, bw * 0.42f - 16, line, fit, sizeof fit));
        hit(s, ROW_HIT + i, X0, y, bw, 38);
        y += 43;
    }
    if (s->dir[0] && !s->nlist)
        ui_text(c, UI_REGULAR, 13, X0, y + 20, MUTED, "No folders or disc images here.");
    if (s->nrows > UI_DISC_SHOWN) {
        snprintf(line, sizeof line, "%d of %d", s->sel + 1, s->nrows);
        ui_text(c, UI_REGULAR, 12, w - X0 - ui_text_width(c, UI_REGULAR, 12, line), 122, MUTED, line);
    }
    if (s->leaving)
        ui_text(c, UI_BOLD, 13, X0, h - 78, ACCENT, "Press again to close the game.");
    else if (s->note[0])
        ui_text_wrap(c, UI_REGULAR, 13, X0, h - 78, bw, 17, BAD, s->note);
    x = pad_button(c, s, X0, h - 26, UI_DISC_B_OK, "Choose");
    x = pad_button(c, s, x, h - 26, UI_DISC_B_BACK, s->dir[0] || !s->quits ? "Back" : "Quit");
    if (s->update) {
        snprintf(line, sizeof line, "Update to v%s", s->update);
        pad_button(c, s, x, h - 26, UI_DISC_B_UPDATE, line);
    }
}

void ui_disc_sample(UiDisc *s, int step)
{
    static const char *const label[] = {"The game's folder", "Downloads", "Desktop", "Documents"};
    int i;

    ui_disc_close(s);
    s->list = (GdlDiscEntry *)calloc(UI_DISC_LIST, sizeof *s->list);
    s->note[0] = s->now[0] = 0;
    snprintf(s->found[0], sizeof s->found[0], "~/Downloads/My disc.iso");
    s->nfound = 1;
    s->nplaces = 4;
    for (i = 0; i < 4; i++) {
        snprintf(s->places[i].label, sizeof s->places[i].label, "%s", label[i]);
        snprintf(s->places[i].path, sizeof s->places[i].path, "~/%s", i ? label[i] : "Legacy Unbound");
    }
    first_page(s);
    if (step == 1 && s->list) {
        snprintf(s->dir, sizeof s->dir, "~/Downloads");
        snprintf(s->list[0].name, sizeof s->list[0].name, "Backups");
        s->list[0].is_dir = 1;
        snprintf(s->list[1].name, sizeof s->list[1].name, "My disc.iso");
        s->list[1].size = 7825162240LL;
        snprintf(s->list[2].name, sizeof s->list[2].name, "Some other game.iso");
        s->list[2].size = 7825162240LL;
        s->nlist = 3;
        s->nrows = 0;
        add_row(s, UI_DISC_ROW_UP, 0);
        add_row(s, UI_DISC_ROW_DIR, 0);
        add_row(s, UI_DISC_ROW_IMAGE, 1);
        add_row(s, UI_DISC_ROW_IMAGE, 2);
        s->sel = 3;
        ui_disc_refuse(s, gdl_disc_check_text(GDL_DISC_OTHER_GAME));
    }
}
