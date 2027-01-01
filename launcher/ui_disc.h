/* "Game files" (include/gdl_disc_pick.h): the player picks their disc
 * image, whatever it is called, or a folder of the files extracted from
 * one. The same page in the game's start screen (src/game/net_screen.c),
 * driven by a pad, and in the launcher where the system has no file window
 * of its own to open (launcher_gui.c). It lists the images of the game it
 * found, then the places to look in; a folder shows its folders and disc
 * images. */
#ifndef UI_DISC_H
#define UI_DISC_H

#include "gdl_disc_pick.h"
#include "ui_draw.h"

/* Buttons: ui_saves.h's places. */
enum {
    UI_DISC_B_UP = 1,
    UI_DISC_B_DOWN = 2,
    UI_DISC_B_OK = 4,
    UI_DISC_B_BACK = 8,
    UI_DISC_B_START = 16,
    UI_DISC_B_UPDATE = 32, /* drawn only: the caller's, on the Xbox Y's place */
    UI_DISC_B_LEFT = 64,   /* a page up */
    UI_DISC_B_RIGHT = 128  /* a page down */
};

/* What the caller does after input or a click. PICKED: picked holds game
 * files gdl_disc_check took. */
enum { UI_DISC_KEEP, UI_DISC_CLOSE, UI_DISC_PICKED };

enum { UI_DISC_ROW_FOUND, UI_DISC_ROW_PLACE, UI_DISC_ROW_THIS, UI_DISC_ROW_UP, UI_DISC_ROW_DIR, UI_DISC_ROW_IMAGE };

#define UI_DISC_SHOWN 7
#define UI_DISC_FOUND 8
#define UI_DISC_PLACES 24
#define UI_DISC_LIST GDL_DISC_LIST_MAX

typedef struct UiDiscRow {
    int kind, at; /* and its index in found, places or list */
} UiDiscRow;

typedef struct UiDisc {
    int switch_buttons;
    int launcher; /* clickable buttons */
    int quits;    /* backing out closes the game: there are no game files yet */
    int leaving;  /* quits: Back was pressed once, a second press closes it */
    const char *set_by; /* the variable that names the game files at every start, over a pick; NULL none */
    char base[1024];
    char found[UI_DISC_FOUND][1024];
    int nfound;
    GdlDiscPlace places[UI_DISC_PLACES];
    int nplaces;
    char dir[1024]; /* the folder shown, "" the first page */
    GdlDiscEntry *list;
    int nlist;
    UiDiscRow rows[UI_DISC_LIST + UI_DISC_FOUND + UI_DISC_PLACES];
    int nrows, sel, top;
    char note[400]; /* why the last pick was refused, or what is wrong now */
    const char *update; /* a newer release's version, its page on the Xbox Y's place (the caller's); NULL none */
    char now[1024]; /* the game files in use, "" none */
    char picked[1024];
    int nhits;
    struct {
        int what; /* a UI_DISC_B_* press, or 256 + a row */
        float x, y, w, h;
    } hits[UI_DISC_SHOWN + 4];
    int clicked; /* 1 + the last mouse click's place in hits, -1 none of them, 0 no click yet */
} UiDisc;

/* base: the game's folder. now: the game files in use, or "". note: what is
 * wrong with them, or NULL. */
void ui_disc_open(UiDisc *s, const char *base, const char *now, const char *note);
void ui_disc_close(UiDisc *s);
int ui_disc_input(UiDisc *s, unsigned buttons);
int ui_disc_click(UiDisc *s, float x, float y);
/* A mouse click, with SDL's count of quick clicks: the second of a double
 * click on a row does nothing, as the first has opened or picked it. */
int ui_disc_mouse(UiDisc *s, float x, float y, int clicks);
/* A mouse press once the page has closed: 1 for the second of the double
 * click that closed it, which isn't for what was behind the page. */
int ui_disc_second(UiDisc *s, int clicks);
/* The wheel: rows down (negative: up). */
void ui_disc_scroll(UiDisc *s, int rows);
void ui_disc_draw(UiCanvas *c, const UiDisc *s, float w, float h);
/* The picked files refused by the caller's own check: back on the list. */
void ui_disc_refuse(UiDisc *s, const char *why);
/* For screenshots: made-up files. step 0: the first page; 1: a folder. */
void ui_disc_sample(UiDisc *s, int step);

#endif
