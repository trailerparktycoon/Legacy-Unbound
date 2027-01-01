/* "Saves" (docs/cross-save.md): moving a player's saves between devices,
 * the same pages in the game's start screen (src/game/net_screen.c) and
 * the launcher (launcher_gui.c). Export saves writes a .lus file; Import
 * saves and Restore a backup pick one, show this device's slots against
 * the incoming ones, and replace all eight (a backup first). Upload saves
 * and Download saves move one through the online service with a code;
 * Sync keeps devices in step with a sync key (saves_sync.h). The files are
 * include/gdl_savebundle.h's. */
#ifndef UI_SAVES_H
#define UI_SAVES_H

#include "gdl_savebundle.h"
#include "saves_sync.h"
#include "ui_draw.h"

enum {
    UI_SAVES_MENU,
    UI_SAVES_PICK,
    UI_SAVES_CONFIRM,
    UI_SAVES_DONE,
    UI_SAVES_WORK,     /* a request on its thread */
    UI_SAVES_CODE,     /* an upload's code */
    UI_SAVES_ENTRY,    /* typing a code or key */
    UI_SAVES_SYNCPAGE, /* sync on or off, and what to do */
    UI_SAVES_PAIR,     /* a pairing code */
    UI_SAVES_ASK       /* both devices changed: which set */
};

/* The menu's items. */
enum {
    UI_SAVES_EXPORT,
    UI_SAVES_IMPORT,
    UI_SAVES_RESTORE,
    UI_SAVES_UPLOAD,
    UI_SAVES_DOWNLOAD,
    UI_SAVES_SYNC,
    UI_SAVES_ITEMS
};

/* Buttons: ui_report.h's places. */
enum {
    UI_SAVES_B_UP = 1,
    UI_SAVES_B_DOWN = 2,
    UI_SAVES_B_OK = 4,
    UI_SAVES_B_BACK = 8,
    UI_SAVES_B_START = 16,
    UI_SAVES_B_X = 32,
    UI_SAVES_B_LEFT = 64,
    UI_SAVES_B_RIGHT = 128
};

/* What the caller does after ui_saves_input. */
enum { UI_SAVES_KEEP, UI_SAVES_CLOSE };

#define UI_SAVES_FILES 40
#define UI_SAVES_MAX_HITS 48

typedef struct UiSaves {
    int step;
    int drawn;          /* the step last drawn, -1 none: only a page that shows takes presses */
    int sel;            /* the menu's item */
    int restoring;      /* the pick: backups, not files to import */
    int switch_buttons;
    int launcher;       /* in the launcher: clickable buttons */
    int phone;          /* Android: files in the app's folder only */
    double t;
    char user[GDL_LUS_PATH];
    const GdlSaveIo *io; /* NULL: the C library */
    /* UI_SAVES_PICK: the files, the one picked and the first shown. */
    GdlLusFile files[UI_SAVES_FILES];
    int nfiles, file_sel, file_top;
    /* UI_SAVES_CONFIRM: this device's saves and the file's. */
    GdlLus *here, *incoming;
    char from[GDL_LUS_PATH];
    /* UI_SAVES_DONE: what happened. */
    int ok;
    char done_title[80], done_line[600], done_path[GDL_LUS_PATH];
    /* Online (gdl_sync.h): the service, the request on its thread, and
     * what it gave. */
    char url[600];
    void *thread; /* SDL_Thread */
    volatile int work_done;
    int work, work_from;
    SavesSync sync;
    char code[GDL_SYNC_CODE + 1]; /* UI_SAVES_CODE: the upload's; UI_SAVES_PAIR: the pairing code */
    long long expires;
    /* UI_SAVES_ENTRY: the symbols typed (0 where none yet), how many it
     * takes (8, or 20 for a key), the box the cursor is on and what for. */
    char entry[GDL_SYNC_KEY + 1];
    int entry_n, entry_pos, entry_for;
    const char *note; /* under the entry: why the last try failed */
    int sync_sel;     /* UI_SAVES_SYNCPAGE's row */
    int ask_keep;     /* UI_SAVES_ASK: 1 keep this device's, 0 the other's */
    int nhits;
    struct {
        int what; /* a UI_SAVES_B_* press, or 256 + a row */
        float x, y, w, h;
    } hits[UI_SAVES_MAX_HITS];
} UiSaves;

/* Opens on the menu (item < 0) or straight on an item's first page. user is
 * the user folder; io the game's writer (gdl_xapi_save_io), or NULL. */
void ui_saves_open(UiSaves *s, const char *user, const GdlSaveIo *io, int item);
void ui_saves_close(UiSaves *s);
/* Opens on the ask page for a sync the start screen ran that found both
 * devices changed (r->result SAVES_SYNC_ASK); r's saves move into s. */
void ui_saves_open_ask(UiSaves *s, const char *user, const GdlSaveIo *io, SavesSync *r);
/* Presses since the last call. Until the page is drawn they are for the one
 * before it and do nothing, but Back stops a request or closes the menu. */
int ui_saves_input(UiSaves *s, unsigned buttons);
/* A key typed (a letter or digit, '\b' to rub out): the entry page's. */
void ui_saves_type(UiSaves *s, int c);
/* Call every frame: a finished request's next page. */
void ui_saves_poll(UiSaves *s);
/* Whether a request is running (the caller keeps drawing). */
int ui_saves_busy(const UiSaves *s);
/* A click at (x, y) in the canvas's units. */
int ui_saves_click(UiSaves *s, float x, float y);
/* The page, in a w x h area of units at the canvas's origin. */
void ui_saves_draw(UiCanvas *c, const UiSaves *s, float w, float h);

/* For screenshots: a confirm page from two made-up sets of saves. */
void ui_saves_sample(UiSaves *s, int step);

#endif
