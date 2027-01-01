/* Joining sync with a key typed by hand (saves_sync.c, docs/cross-save.md):
 * a mistyped one is refused, with nothing sent to the server and the key
 * and state this device had kept as they were; so is one that can't be
 * looked up. The right key joins, as typed. On the Saves pages (ui_saves.c)
 * a refused key stays in its boxes, to be put right. The service is in
 * memory here (gdl_http_request), and gdl.ini is one string. argv[1] is a
 * scratch folder for sync-state.txt. */
#include "gdl_disc_pick.h"
#include "gdl_platform.h"
#include "gdl_update.h"
#include "saves_sync.h"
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

#define RIGHT "K7QX2M4N8PRT3VWY5Z60"
#define WRONG "K7QX2M4N8PRT3VWY5Z61"
#define OLDER "0000011111222223333A"

/* ---- gdl.ini ---- */

static char ini_key[64];

const char *gdl_setting(const char *env)
{
    return strcmp(env, "GDL_SYNC_KEY") == 0 ? ini_key : NULL;
}

int gdl_setting_save(const char *env, const char *value)
{
    if (strcmp(env, "GDL_SYNC_KEY") == 0)
        snprintf(ini_key, sizeof ini_key, "%s", value);
    return 0;
}

/* ---- the service: one key's saves, at revision 3 ---- */

enum { UP, UNREACHABLE, SWITCHED_OFF };
static int service, uploads;
static unsigned char set[GDL_LUS_MAX];
static size_t set_n;

static char *copy_of(const void *p, size_t n)
{
    char *c = (char *)malloc(n + 1);

    if (!c)
        exit(1);
    memcpy(c, p, n);
    c[n] = 0;
    return c;
}

int gdl_http_available(void)
{
    return 1;
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    const char *say = "{\"error\":\"no such sync key\"}";

    (void)headers;
    (void)data;
    (void)n;
    (void)max;
    if (want_header && header_n)
        header_out[0] = 0;
    if (service == UNREACHABLE) {
        snprintf(err, (size_t)errsz, "no answer");
        return -1;
    }
    *status = 404;
    if (strcmp(method, "GET") == 0)
        say = "{\"error\":\"no saves for that sync key\"}";
    if (service == SWITCHED_OFF) {
        *status = 503;
        say = "{\"error\":\"cross-save is switched off\"}";
    } else if (strcmp(method, "PUT") == 0) {
        /* As the service: a key it doesn't have is a new one. */
        uploads++;
        *status = 200;
        say = "{\"revision\":1}";
    } else if (strcmp(method, "GET") == 0 && strstr(url, "/v1/pair/K7QM3XRA")) {
        *status = 200;
        say = "{\"key\":\"" RIGHT "\"}";
    } else if (strcmp(method, "GET") == 0 && strstr(url, "/v1/key/" RIGHT)) {
        *status = 200;
        if (want_header)
            snprintf(header_out, header_n, "3");
        *body = copy_of(set, set_n);
        *len = set_n;
        return 0;
    }
    *len = strlen(say);
    *body = copy_of(say, *len);
    return 0;
}

/* The rest of HTTP, which a join never asks for: all of it is here, so the
 * real one (update_http.c) isn't linked. */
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

/* ---- the Saves pages, a request run in place of its thread ---- */

static SDL_Thread *in_place(int(SDLCALL *fn)(void *), void *arg)
{
    static int thread;

    fn(arg);
    return (SDL_Thread *)&thread;
}

#undef SDL_CreateThread
#undef SDL_WaitThread
#define SDL_CreateThread(fn, name, arg) in_place(fn, arg)
#define SDL_WaitThread(t, status) ((void)(t))
#include "../ui_saves.c"

/* disc_pick.c's, for a ui_saves.c that shows its folders through it. The
 * paths here are plain ASCII, the same in every code page. */
const char *gdl_disc_shown(const char *path, char *out, size_t n)
{
    snprintf(out, n, "%s", path);
    return out;
}

/* ---- the checks ---- */

static const char *user;

/* What sync-state.txt holds: the revision this device last had. */
static long long state_rev(void)
{
    GdlSyncState st;

    gdl_sync_state_load(user, &st);
    return st.rev;
}

/* A join on a device whose gdl.ini has the key `had` ("" for none), last
 * synced at revision 7. The outcome; its words in said. */
static int join(const char *had, const char *typed, char *said, size_t said_n)
{
    static SavesSync r;
    GdlSyncState st = {7, 0};
    int got;

    memset(&r, 0, sizeof r);
    snprintf(r.url, sizeof r.url, "https://saves.example");
    snprintf(r.user, sizeof r.user, "%s", user);
    snprintf(ini_key, sizeof ini_key, "%s", had);
    gdl_sync_state_save(user, &st);
    uploads = 0;
    got = saves_sync_join(&r, typed);
    snprintf(said, said_n, "%s", r.err);
    saves_sync_free(&r);
    return got;
}

static UiSaves s;

/* A press (0: none), then the page it leads to, drawn. */
static void press(unsigned b)
{
    static uint32_t px[240 * 150];
    UiCanvas c;

    ui_saves_input(&s, b);
    ui_saves_poll(&s);
    ui_canvas_init(&c, px, 240, 150, 0.25f);
    ui_saves_draw(&c, &s, 960, 600);
}

/* The sync page on a device whose gdl.ini has the key `had`. */
static void open_sync(const char *had)
{
    snprintf(ini_key, sizeof ini_key, "%s", had);
    ui_saves_open(&s, user, NULL, UI_SAVES_SYNC);
    press(0);
}

static void on_the_page(void)
{
    GdlSyncState st = {7, 0};
    const char *k;

    open_sync("");
    press(UI_SAVES_B_DOWN);
    press(UI_SAVES_B_OK); /* Join sync */
    press(UI_SAVES_B_X);  /* Type the key instead */
    for (k = WRONG; *k; k++)
        ui_saves_type(&s, *k);
    press(UI_SAVES_B_OK);
    CHECK(s.step == UI_SAVES_ENTRY);
    CHECK(strcmp(s.entry, WRONG) == 0);
    CHECK(s.note && strstr(s.note, "no saves on the server"));
    CHECK(strcmp(ini_key, "") == 0);
    /* The wrong symbol typed again, and it joins. */
    ui_saves_type(&s, RIGHT[GDL_SYNC_KEY - 1]);
    press(UI_SAVES_B_OK);
    CHECK(s.step == UI_SAVES_DONE && s.ok);
    CHECK(strcmp(ini_key, RIGHT) == 0);

    /* A key in use that has gone from the server: a page of its own. */
    gdl_sync_state_save(user, &st);
    open_sync(OLDER);
    press(UI_SAVES_B_OK); /* Sync now */
    CHECK(s.step == UI_SAVES_DONE && !s.ok);
    CHECK(strstr(s.done_line, "no saves on the server any more") != NULL);
    CHECK(strcmp(ini_key, "") == 0);
    ui_saves_close(&s);
}

int main(int argc, char **argv)
{
    static GdlLus none;
    char said[400];

    user = argc > 1 ? argv[1] : ".";
    set_n = gdl_lus_pack(&none, set);

    /* One symbol wrong: said so, nothing sent, nothing kept. */
    service = UP;
    CHECK(join("", WRONG, said, sizeof said) == SAVES_SYNC_GONE);
    CHECK(strstr(said, "no saves on the server") != NULL);
    CHECK(uploads == 0);
    CHECK(strcmp(ini_key, "") == 0);
    CHECK(state_rev() == 7);
    /* The key this device had stays its key. */
    CHECK(join(OLDER, WRONG, said, sizeof said) == SAVES_SYNC_GONE);
    CHECK(uploads == 0);
    CHECK(strcmp(ini_key, OLDER) == 0);

    /* The right one, as a person types it. */
    CHECK(join("", "k7qx2-m4n8p rt3vw-y5z6o", said, sizeof said) == SAVES_SYNC_SAME);
    CHECK(strcmp(ini_key, RIGHT) == 0);
    CHECK(state_rev() == 3);
    CHECK(uploads == 0);

    /* No answer, or a service switched off: not joined, whatever the key. */
    service = UNREACHABLE;
    CHECK(join("", RIGHT, said, sizeof said) == SAVES_SYNC_FAILED);
    CHECK(strstr(said, "couldn't be reached") != NULL);
    CHECK(strcmp(ini_key, "") == 0);
    CHECK(state_rev() == 7);
    service = SWITCHED_OFF;
    CHECK(join(OLDER, RIGHT, said, sizeof said) == SAVES_SYNC_OFF);
    CHECK(strcmp(ini_key, OLDER) == 0);

    /* A pairing code brings the key itself, and joins as before. */
    service = UP;
    CHECK(join("", "k7qm-3xra", said, sizeof said) == SAVES_SYNC_SAME);
    CHECK(strcmp(ini_key, RIGHT) == 0);

    CHECK(ui_font_init() == 0);
    on_the_page();
    ui_font_flush();

    if (failures) {
        fprintf(stderr, "sync_join: %d check(s) failed\n", failures);
        return 1;
    }
    printf("sync_join: ok\n");
    return 0;
}
