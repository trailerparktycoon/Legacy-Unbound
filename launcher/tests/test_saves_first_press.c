/* The Saves pages (ui_saves.c) take a press or a click only once the page it
 * answers has been drawn: a second click on a file, or OK pressed just as a
 * download ends, can't answer "Replace all your saves?" unseen. What is typed
 * between two frames all arrives, and Back still stops a request and closes
 * the pages. The pages are drawn to a canvas; the saves' files, the service
 * and a request's thread are stand-ins, so nothing is written or sent. */
#include "gdl_disc_pick.h"
#include "ui_font.h"
#include "ui_saves.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

/* ---- stand-ins ---- */

static int replaced, exported, turned_on, answered; /* how often each was done */

/* Two files in every folder, with no characters in them. */
static int test_list(const char *const *dirs, GdlLusFile *out, int max)
{
    int i;

    (void)dirs, (void)max;
    for (i = 0; i < 2; i++) {
        snprintf(out[i].path, sizeof out[i].path, "saves/%d.lus", i);
        out[i].name = out[i].path + 6;
        out[i].time = 0;
    }
    return 2;
}

static int test_load(const char *path, GdlLus *b)
{
    (void)path;
    memset(b, 0, sizeof *b);
    return GDL_LUS_OK;
}

static int test_read(const char *user, GdlLus *b)
{
    (void)user;
    memset(b, 0, sizeof *b);
    return 1;
}

static int test_apply(const char *user, const GdlLus *b, const GdlSaveIo *io, char *backup, size_t backup_n,
                      char *err, size_t errsz)
{
    (void)user, (void)b, (void)io, (void)err, (void)errsz;
    snprintf(backup, backup_n, "backups/old.lus");
    replaced++;
    return 0;
}

static int test_export(const char *user, const char *dir, const char *prefix, char *path, size_t n)
{
    (void)user, (void)dir, (void)prefix;
    snprintf(path, n, "saves/new.lus");
    exported++;
    return 0;
}

/* A request runs in place; its page stays until ui_saves_poll. */
static SDL_Thread *test_thread(int(SDLCALL *fn)(void *), void *arg)
{
    static int thread;

    fn(arg);
    return (SDL_Thread *)&thread;
}

const char *gdl_setting(const char *env)
{
    (void)env;
    return NULL;
}

const char *gdl_sync_url(const char *setting, const char *report_setting)
{
    (void)setting, (void)report_setting;
    return "off";
}

void gdl_sync_shown(const char *code, char *out, size_t n)
{
    snprintf(out, n, "%s", code);
}

int gdl_sync_upload(const char *url, const void *lus, size_t n, char code[GDL_SYNC_CODE + 1], long long *expires,
                    volatile int *cancel, char *err, size_t errsz)
{
    (void)url, (void)lus, (void)n, (void)cancel, (void)err, (void)errsz;
    snprintf(code, GDL_SYNC_CODE + 1, "K7QM3XRA");
    *expires = 0;
    return GDL_SYNC_OK;
}

int gdl_sync_download(const char *url, const char *code, unsigned char **lus, size_t *n, char *err, size_t errsz)
{
    static const GdlLus empty;

    (void)url, (void)code, (void)err, (void)errsz;
    *lus = (unsigned char *)malloc(GDL_LUS_MAX);
    *n = *lus ? gdl_lus_pack(&empty, *lus) : 0;
    return GDL_SYNC_OK;
}

int gdl_sync_delete(const char *url, const char *code, char *err, size_t errsz)
{
    (void)url, (void)code, (void)err, (void)errsz;
    return GDL_SYNC_OK;
}

int gdl_sync_pair(const char *url, const char *key, char code[GDL_SYNC_CODE + 1], long long *expires,
                  volatile int *cancel, char *err, size_t errsz)
{
    return gdl_sync_upload(url, key, 0, code, expires, cancel, err, errsz);
}

const char *saves_sync_key(void)
{
    return "";
}

/* Another device got there first, every time: the question comes back. */
int saves_sync_resolve(SavesSync *r, int keep_here)
{
    (void)keep_here;
    answered++;
    return r->result = SAVES_SYNC_ASK;
}

int saves_sync_turn_on(SavesSync *r)
{
    turned_on++;
    return r->result = SAVES_SYNC_PUSHED;
}

int saves_sync_run(SavesSync *r)
{
    return r->result = SAVES_SYNC_SAME;
}

int saves_sync_join(SavesSync *r, const char *code_or_key)
{
    (void)code_or_key;
    return r->result = SAVES_SYNC_SAME;
}

int saves_sync_turn_off(SavesSync *r)
{
    return r->result = SAVES_SYNC_SAME;
}

void saves_sync_free(SavesSync *r)
{
    free(r->here);
    free(r->theirs);
    r->here = r->theirs = NULL;
}

const char *saves_sync_text(const SavesSync *r)
{
    (void)r;
    return "";
}

#undef SDL_CreateThread
#undef SDL_WaitThread
#define SDL_CreateThread(fn, name, arg) test_thread(fn, arg)
#define SDL_WaitThread(t, status) ((void)(t))
#define gdl_lus_list test_list
#define gdl_lus_load test_load
#define gdl_lus_read test_read
#define gdl_lus_apply test_apply
#define gdl_lus_write_saves test_export
#include "../ui_saves.c"

/* disc_pick.c's, for a ui_saves.c that shows its folders through it. The
 * paths here are plain ASCII, the same in every code page. */
const char *gdl_disc_shown(const char *path, char *out, size_t n)
{
    snprintf(out, n, "%s", path);
    return out;
}

/* ---- the player ---- */

static UiSaves s;

static void draw(void)
{
    static uint32_t px[240 * 150];
    UiCanvas c;

    ui_canvas_init(&c, px, 240, 150, 0.25f);
    ui_saves_draw(&c, &s, 960, 600);
}

/* Opens the pages on an item (-1: the menu), and draws. */
static void open_at(int item)
{
    s.launcher = 1;
    ui_saves_open(&s, "saves", NULL, item);
    draw();
}

/* n clicks before the next draw, on a button (a UI_SAVES_B_*) or a row (256
 * and up) of the page last drawn. */
static void click(int what, int n)
{
    float x, y;
    int i;

    for (i = 0; i < s.nhits && s.hits[i].what != what; i++)
        ;
    CHECK(i < s.nhits);
    if (i == s.nhits)
        return;
    x = s.hits[i].x + s.hits[i].w / 2;
    y = s.hits[i].y + s.hits[i].h / 2;
    while (n-- > 0)
        ui_saves_click(&s, x, y);
}

static void press(unsigned b, int n)
{
    while (n-- > 0)
        ui_saves_input(&s, b);
}

static void type(const char *keys)
{
    while (*keys)
        ui_saves_type(&s, *keys++);
}

/* ---- the checks ---- */

/* A second click or OK, before the page the first one opened is drawn. */
static void twice_on_a_file(void)
{
    open_at(UI_SAVES_IMPORT);
    click(256, 2);
    CHECK(s.step == UI_SAVES_CONFIRM && replaced == 0);
    draw();
    press(UI_SAVES_B_BACK, 1);
    draw();
    press(UI_SAVES_B_OK, 2);
    CHECK(s.step == UI_SAVES_CONFIRM && replaced == 0);
    draw();
    click(UI_SAVES_B_OK, 1);
    CHECK(s.step == UI_SAVES_DONE && replaced == 1);
    ui_saves_close(&s);
    replaced = 0;
}

static void twice_on_the_menu(void)
{
    open_at(-1);
    click(256 + UI_SAVES_SYNC, 2);
    CHECK(s.step == UI_SAVES_SYNCPAGE && turned_on == 0);
    open_at(-1);
    click(256 + UI_SAVES_IMPORT, 2);
    CHECK(s.step == UI_SAVES_PICK && s.file_sel == 0); /* the second click marks no file */
    /* A press before anything is drawn, but Back closes. */
    ui_saves_open(&s, "saves", NULL, -1);
    press(UI_SAVES_B_OK, 1);
    CHECK(s.step == UI_SAVES_MENU && exported == 0);
    CHECK(ui_saves_input(&s, UI_SAVES_B_BACK) == UI_SAVES_CLOSE);
    ui_saves_close(&s);
}

/* A press in the same turn as a request ends (the game's loop: poll, then
 * the presses, then the draw). */
static void as_a_request_ends(void)
{
    open_at(UI_SAVES_DOWNLOAD);
    type("K7QM3XRA");
    press(UI_SAVES_B_OK, 1);
    draw();
    ui_saves_poll(&s);
    press(UI_SAVES_B_OK, 1);
    CHECK(s.step == UI_SAVES_CONFIRM && replaced == 0);
    draw();
    press(UI_SAVES_B_OK, 1);
    CHECK(s.step == UI_SAVES_DONE && replaced == 1);
    replaced = 0;
    /* An upload that Back came too late for: its code is still shown. */
    open_at(UI_SAVES_UPLOAD);
    ui_saves_poll(&s);
    press(UI_SAVES_B_BACK, 1);
    CHECK(s.step == UI_SAVES_CODE);
    ui_saves_close(&s);
}

/* The sync question the start screen opens on, and the same page again with
 * the saves another device sent meanwhile. */
static void asked_again(void)
{
    static SavesSync r;

    r.here = (GdlLus *)calloc(1, sizeof *r.here);
    r.theirs = (GdlLus *)calloc(1, sizeof *r.theirs);
    ui_saves_open_ask(&s, "saves", NULL, &r);
    press(UI_SAVES_B_OK, 1);
    CHECK(s.step == UI_SAVES_ASK && answered == 0);
    draw();
    press(UI_SAVES_B_OK, 1);
    CHECK(answered == 1);
    ui_saves_poll(&s);
    press(UI_SAVES_B_OK, 1);
    CHECK(s.step == UI_SAVES_ASK && answered == 1);
    draw();
    press(UI_SAVES_B_OK, 1);
    CHECK(answered == 2);
    ui_saves_close(&s);
}

/* Symbols typed, or stepped to with a pad, between two frames all arrive. */
static void typing(void)
{
    ui_saves_open(&s, "saves", NULL, UI_SAVES_DOWNLOAD);
    type("k7");
    CHECK(!strcmp(s.entry, "K7"));
    draw();
    type("qm");
    press(UI_SAVES_B_UP, 3);
    press(UI_SAVES_B_RIGHT, 1);
    press(UI_SAVES_B_UP, 2);
    CHECK(!strcmp(s.entry, "K7QM21"));
    /* From a pairing code to the key: one page to another, once. */
    open_at(UI_SAVES_SYNC);
    click(256 + 1, 1);
    draw();
    click(UI_SAVES_B_X, 2);
    CHECK(s.step == UI_SAVES_ENTRY && s.entry_n == GDL_SYNC_KEY);
    ui_saves_close(&s);
}

/* Back right after OK, before the request's page is drawn. */
static void back_stops_a_request(void)
{
    open_at(-1);
    s.sel = UI_SAVES_UPLOAD;
    press(UI_SAVES_B_OK, 1);
    CHECK(ui_saves_busy(&s) && !s.sync.cancel);
    press(UI_SAVES_B_BACK, 1);
    CHECK(ui_saves_busy(&s) && s.sync.cancel);
    ui_saves_close(&s);
}

int main(void)
{
    CHECK(ui_font_init() == 0);
    twice_on_a_file();
    twice_on_the_menu();
    as_a_request_ends();
    asked_again();
    typing();
    back_stops_a_request();
    ui_font_flush();
    if (failures) {
        fprintf(stderr, "saves_first_press: %d failed\n", failures);
        return 1;
    }
    printf("saves_first_press: ok\n");
    return 0;
}
