/* Sync that is off stays off, and no save is left out of it (saves_sync.c,
 * ui_saves.c, docs/cross-save.md):
 * - Cancel while sync is being turned on: nothing stays on the server, and
 *   no key here.
 * - gdl.ini can't be written: turning on or joining says so, and sync is off
 *   in this run too. A key that couldn't be taken out of it isn't a new one
 *   to the next start, which would send the saves again.
 * - A save made while the one before is on its way up goes up next.
 * The service is in memory here (gdl_http_request), gdl.ini is one string,
 * and the page's request runs in place, not on a thread. argv[1] is a
 * scratch folder, made and removed here. */
#include "gdl_disc_pick.h"
#include "gdl_platform.h"
#include "gdl_update.h"
#include "ui_font.h"
#include "ui_saves.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define remove_dir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0777)
#define remove_dir(p) rmdir(p)
#endif

static void *in_place(SDL_ThreadFunction fn, void *arg)
{
    fn(arg);
    return arg;
}

#undef SDL_CreateThread
#define SDL_CreateThread(fn, name, arg) in_place(fn, arg)
#define SDL_WaitThread(thread, status) (void)(thread)
#include "../ui_saves.c"

/* disc_pick.c's, for a ui_saves.c that shows its folders through it. The
 * paths here are plain ASCII, the same in every code page. */
const char *gdl_disc_shown(const char *path, char *out, size_t n)
{
    snprintf(out, n, "%s", path);
    return out;
}

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

/* ---- gdl.ini, and the key this run goes by (config.c keeps both) ---- */

static char ini_key[64], run_key[64];
static int ini_locked;

const char *gdl_setting(const char *env)
{
    if (strcmp(env, "GDL_SYNC_KEY") == 0)
        return run_key;
    return strcmp(env, "GDL_SYNC_URL") == 0 ? "https://saves.example" : "";
}

int gdl_setting_save(const char *env, const char *value)
{
    if (strcmp(env, "GDL_SYNC_KEY") != 0)
        return -1;
    snprintf(run_key, sizeof run_key, "%s", value);
    if (ini_locked)
        return -1;
    snprintf(ini_key, sizeof ini_key, "%s", value);
    return 0;
}

/* ---- this device ---- */

static const char *user;
static UiSaves page;
static SavesSync r;

/* The game saves: its one character has this experience now. */
static void play(int experience)
{
    static GdlLus s;
    char backup[GDL_LUS_PATH], err[400];
    unsigned char *p = s.body[0];

    memset(&s, 0, sizeof s);
    s.present[0] = 1;
    memcpy(p, "ARWEN", 5);
    p[0x8] = 1; /* the Valkyrie */
    p[0xB] = 1;
    p[0x28] = (unsigned char)experience;
    p[0x29] = (unsigned char)(experience >> 8);
    backup[0] = 0;
    CHECK(gdl_lus_apply(user, &s, NULL, backup, sizeof backup, err, sizeof err) == 0);
    if (backup[0])
        remove(backup);
}

/* The program starts: the key is gdl.ini's. */
static SavesSync *started(void)
{
    saves_sync_free(&r);
    memset(&r, 0, sizeof r);
    snprintf(run_key, sizeof run_key, "%s", ini_key);
    snprintf(r.url, sizeof r.url, "https://saves.example");
    snprintf(r.user, sizeof r.user, "%s", user);
    snprintf(r.key, sizeof r.key, "%s", saves_sync_key());
    return &r;
}

/* ---- the service: one key's saves ---- */

static struct {
    char key[GDL_SYNC_KEY + 1]; /* "": none */
    int revision, uploads;
    unsigned char set[GDL_LUS_MAX];
    size_t set_n;
} server;
/* Once, while a request with this in its method and address is answered:
 * Cancel is pressed, the game saves, gdl.ini can't be written from then on,
 * or no answer comes. */
static const char *cancel_at, *save_at, *lock_at, *silent_at;
static int save_what;

static int now(const char **at, const char *request)
{
    if (!*at || !strstr(request, *at))
        return 0;
    *at = NULL;
    return 1;
}

static int say(int status, const void *p, size_t n, int *status_out, char **body, size_t *len)
{
    *body = (char *)malloc(n + 1);
    if (!*body)
        exit(1);
    memcpy(*body, p, n);
    (*body)[n] = 0;
    *len = n;
    *status_out = status;
    return 0;
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    char request[700], text[80];
    const char *key = strstr(url, "/v1/key/");
    int known = key && server.key[0] && strcmp(key + 8, server.key) == 0;

    (void)headers, (void)max;
    if (want_header && header_n)
        header_out[0] = 0;
    snprintf(request, sizeof request, "%s %s", method, url);
    if (now(&cancel_at, request))
        ui_saves_input(&page, UI_SAVES_B_BACK);
    if (now(&save_at, request))
        play(save_what);
    if (now(&lock_at, request))
        ini_locked = 1;
    if (now(&silent_at, request)) {
        snprintf(err, (size_t)errsz, "no answer");
        return -1;
    }
    if (strstr(url, "/v1/challenge")) {
        snprintf(text, sizeof text, "{\"challenge\":\"00ff\",\"bits\":18}");
        return say(200, text, strlen(text), status, body, len);
    }
    if (strstr(url, "/v1/pair")) {
        snprintf(text, sizeof text, "{\"code\":\"K7QM3XRA\",\"expires\":0}");
        return say(200, text, strlen(text), status, body, len);
    }
    if (key && strcmp(method, "PUT") == 0) {
        server.uploads++;
        server.revision = known ? server.revision + 1 : 1;
        snprintf(server.key, sizeof server.key, "%s", key + 8);
        if (n > sizeof server.set)
            exit(1);
        memcpy(server.set, data, n);
        server.set_n = n;
        snprintf(text, sizeof text, "{\"revision\":%d}", server.revision);
        return say(200, text, strlen(text), status, body, len);
    }
    if (known && strcmp(method, "GET") == 0) {
        if (want_header)
            snprintf(header_out, header_n, "%d", server.revision);
        return say(200, server.set, server.set_n, status, body, len);
    }
    if (known && strcmp(method, "DELETE") == 0) {
        server.key[0] = 0;
        return say(204, "", 0, status, body, len);
    }
    snprintf(text, sizeof text, "{\"error\":\"no saves for that sync key\"}");
    return say(404, text, strlen(text), status, body, len);
}

/* The rest of HTTP, which nothing here asks for: all of it is here, so the
 * real one (update_http.c) isn't linked. */
int gdl_http_available(void)
{
    return 1;
}

int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user_data, char *err, int errsz)
{
    (void)url, (void)accept, (void)token, (void)save_path, (void)body, (void)len, (void)progress, (void)user_data;
    snprintf(err, (size_t)errsz, "not in this test");
    return -1;
}

int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz)
{
    (void)url, (void)headers, (void)data, (void)n, (void)status, (void)body, (void)len;
    snprintf(err, (size_t)errsz, "not in this test");
    return -1;
}

int gdl_http_token_allowed(const char *url)
{
    (void)url;
    return 0;
}

void gdl_http_cleanup(void)
{
}

/* Whether the server has exactly this device's saves now. */
static int server_has_ours(void)
{
    static GdlLus here, there;

    gdl_lus_read(user, &here);
    return server.key[0] && gdl_lus_parse(server.set, server.set_n, &there) == GDL_LUS_OK &&
           gdl_lus_hash(&here) == gdl_lus_hash(&there);
}

/* ---- the checks ---- */

/* A device with saves, on sync or not, in step with the server. */
static void device(int on)
{
    memset(&server, 0, sizeof server);
    ini_key[0] = 0;
    ini_locked = 0;
    play(500);
    if (on) {
        CHECK(saves_sync_turn_on(started()) == SAVES_SYNC_PUSHED);
        CHECK(ini_key[0] && server_has_ours());
    }
    started();
}

/* The page as the player sees it before pressing. */
static void drawn(void)
{
    static uint32_t px[240 * 150];
    UiCanvas c;

    ui_canvas_init(&c, px, 240, 150, 0.25f);
    ui_saves_draw(&c, &page, 960, 600);
}

/* On the page: Turn on sync, and Cancel while this request is answered. */
static void turn_on_and_cancel(const char *at)
{
    device(0);
    ui_saves_open(&page, user, NULL, UI_SAVES_SYNC);
    drawn();
    cancel_at = at;
    ui_saves_input(&page, UI_SAVES_B_OK);
    ui_saves_poll(&page);
    CHECK(!cancel_at);
}

static void cancelled(void)
{
    /* The saves on their way up, then the pairing code's two requests. */
    static const char *const at[] = {"PUT ", "/v1/challenge", "POST "};

    for (size_t i = 0; i < sizeof at / sizeof at[0]; i++) {
        turn_on_and_cancel(at[i]);
        CHECK(page.step == UI_SAVES_DONE && !page.ok);
        CHECK(strcmp(page.done_title, "Sync wasn't turned on") == 0);
        CHECK(strcmp(page.done_line, "Cancelled.") == 0);
        CHECK(!server.key[0]);
        CHECK(!ini_key[0] && !saves_sync_key()[0]);
        ui_saves_close(&page);
    }
    /* The server doesn't answer when it is asked to delete them: sync is on,
     * and the page has no pairing code, also when one came. */
    for (size_t i = 1; i < sizeof at / sizeof at[0]; i++) {
        silent_at = "DELETE ";
        turn_on_and_cancel(at[i]);
        CHECK(!silent_at);
        silent_at = NULL;
        CHECK(page.step == UI_SAVES_PAIR && !page.code[0]);
        CHECK(ini_key[0] && strcmp(ini_key, server.key) == 0);
        CHECK(strcmp(saves_sync_key(), ini_key) == 0);
        ui_saves_close(&page);
    }
    /* They are deleted, and then the key can't be taken out of gdl.ini. */
    lock_at = "DELETE ";
    turn_on_and_cancel("POST ");
    CHECK(!lock_at);
    lock_at = NULL;
    CHECK(page.step == UI_SAVES_DONE && strcmp(page.done_line, "Cancelled.") == 0);
    CHECK(!server.key[0] && !saves_sync_key()[0]);
    ui_saves_close(&page);
    CHECK(saves_sync_run(started()) == SAVES_SYNC_GONE);
    CHECK(!server.key[0]);
    /* Before it began: nothing is sent at all. */
    device(0);
    r.cancel = 1;
    CHECK(saves_sync_turn_on(&r) == SAVES_SYNC_FAILED);
    CHECK(strcmp(r.err, "Cancelled.") == 0);
    CHECK(server.uploads == 0);
    CHECK(!ini_key[0]);
}

static void ini_not_written(void)
{
    char key[GDL_SYNC_KEY + 1];

    /* Turning on. */
    device(0);
    ini_locked = 1;
    CHECK(saves_sync_turn_on(&r) == SAVES_SYNC_FAILED);
    CHECK(strstr(r.err, "so sync stays off") != NULL);
    CHECK(!saves_sync_key()[0]);
    CHECK(!server.key[0]);

    /* Joining. */
    device(1);
    snprintf(key, sizeof key, "%s", ini_key);
    ini_key[0] = 0;
    started();
    ini_locked = 1;
    CHECK(saves_sync_join(&r, key) == SAVES_SYNC_FAILED);
    CHECK(strstr(r.err, "couldn't be written to gdl.ini") != NULL);
    CHECK(!saves_sync_key()[0]);

    /* Turning off: the server's copy goes, and doesn't come back. */
    device(1);
    ini_locked = 1;
    CHECK(saves_sync_turn_off(&r) == SAVES_SYNC_FAILED);
    CHECK(!server.key[0]);
    CHECK(saves_sync_run(started()) == SAVES_SYNC_GONE);
    CHECK(!server.key[0]);

    /* ... whatever is tried before the next start: joining another key, */
    device(1);
    ini_locked = 1;
    CHECK(saves_sync_turn_off(&r) == SAVES_SYNC_FAILED);
    snprintf(server.key, sizeof server.key, "0123456789ABCDEFGHJK");
    server.uploads = 0;
    CHECK(saves_sync_join(&r, server.key) == SAVES_SYNC_FAILED);
    CHECK(saves_sync_run(started()) == SAVES_SYNC_GONE);
    CHECK(server.uploads == 0);
    /* or turning on again, with no answer from the server. */
    device(1);
    ini_locked = 1;
    CHECK(saves_sync_turn_off(&r) == SAVES_SYNC_FAILED);
    ini_locked = 0;
    silent_at = "PUT ";
    CHECK(saves_sync_turn_on(&r) == SAVES_SYNC_FAILED);
    silent_at = NULL;
    server.uploads = 0;
    CHECK(saves_sync_run(started()) == SAVES_SYNC_GONE);
    CHECK(server.uploads == 0);
    /* The page says what is off and what went wrong. */
    device(1);
    ui_saves_open(&page, user, NULL, UI_SAVES_SYNC);
    drawn();
    ini_locked = 1;
    ui_saves_input(&page, UI_SAVES_B_DOWN);
    ui_saves_input(&page, UI_SAVES_B_DOWN);
    ui_saves_input(&page, UI_SAVES_B_OK); /* Turn off sync */
    ui_saves_poll(&page);
    CHECK(!server.key[0] && !saves_sync_key()[0]);
    CHECK(page.step == UI_SAVES_DONE && !page.ok);
    CHECK(strcmp(page.done_title, "Sync is off") == 0);
    CHECK(strcmp(page.done_line, "The server's copy is deleted, but gdl.ini couldn't be written.") == 0);
    ui_saves_close(&page);

    /* Turned off on another device: the same, at every start. */
    device(1);
    ini_locked = 1;
    server.key[0] = 0;
    CHECK(saves_sync_run(started()) == SAVES_SYNC_GONE);
    CHECK(saves_sync_run(started()) == SAVES_SYNC_GONE);
    CHECK(!server.key[0]);
    /* Written again, the key is gone for good. */
    ini_locked = 0;
    CHECK(saves_sync_run(started()) == SAVES_SYNC_GONE);
    CHECK(saves_sync_run(started()) == SAVES_SYNC_OFF);
}

static void saved_meanwhile(void)
{
    device(1);
    play(600);
    save_at = "PUT ";
    save_what = 650;
    CHECK(saves_sync_run(started()) == SAVES_SYNC_PUSHED);
    CHECK(!server_has_ours());
    CHECK(saves_sync_run(started()) == SAVES_SYNC_PUSHED);
    CHECK(server_has_ours());
    CHECK(saves_sync_run(started()) == SAVES_SYNC_SAME);

    /* While it is found that both have the same saves already. */
    server.revision++;
    save_at = "GET ";
    save_what = 700;
    CHECK(saves_sync_run(started()) == SAVES_SYNC_SAME);
    CHECK(saves_sync_run(started()) == SAVES_SYNC_PUSHED);
    CHECK(server_has_ours());
}

int main(int argc, char **argv)
{
    /* What the checks leave in the folder, and then the folders. */
    static const char *const files[] = {"/U/000000000030/Game.xsv", "/U/000000000030/Game.xsv.bak",
                                        "/U/000000000030/SaveMeta.xbx", "/U/000000000030/SaveMeta.xbx.bak",
                                        "/sync-state.txt"};
    static const char *const dirs[] = {"/U/000000000030", "/U", "/backups", ""};
    char path[GDL_LUS_PATH];

    user = argc > 1 ? argv[1] : "test_sync_stays_off_data";
    make_dir(user);
    CHECK(ui_font_init() == 0);
    cancelled();
    ini_not_written();
    saved_meanwhile();
    saves_sync_free(&r);
    ui_font_flush();
    for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
        snprintf(path, sizeof path, "%s%s", user, files[i]);
        remove(path);
    }
    for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
        snprintf(path, sizeof path, "%s%s", user, dirs[i]);
        remove_dir(path);
    }
    if (failures) {
        fprintf(stderr, "sync_stays_off: %d check(s) failed\n", failures);
        return 1;
    }
    printf("sync_stays_off: ok\n");
    return 0;
}
