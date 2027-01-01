/* A sync key's steps (saves_sync.c; docs/cross-save.md, "Online: a sync
 * key") as players on made-up devices meet them. The first device's saves go
 * up and come down on the next, each side's changes reach the other, and when
 * both changed the player is asked. Then what can go wrong: another device
 * gets there first, an answer doesn't read right or never comes, the service
 * is off, the key was turned off elsewhere, a backup, a save or gdl.ini can't
 * be written. Through all of it the set that is replaced is in backups first,
 * nothing is overwritten unasked, and the words shown are true.
 *
 * Replaced here: the service (all of gdl_http_*: its keys, revisions and
 * pairing codes in memory, answering as server/report/sync.go does, with
 * faults on demand) and each device's gdl.ini (gdl_setting and
 * gdl_setting_save). The requests, the .lus files, the user folders, the
 * backups and the decision are the real code. */
#include "../../src/platform/xdk/xapi/savebundle.c" /* for play()'s put_slots */

#include "gdl_platform.h"
#include "gdl_sync.h"
#include "gdl_update.h"
#include "saves_sync.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lc_test.h"

/* ---- the devices ---- */

typedef struct Device {
    char user[GDL_LUS_PATH];
    char ini[GDL_SYNC_KEY + 1]; /* [sync] key in its gdl.ini */
    char key[GDL_SYNC_KEY + 1]; /* and as the running program has it */
    int ini_locked;             /* gdl.ini can't be written */
    const GdlSaveIo *io;        /* the game's writer of saves, or NULL: the launcher's */
    SavesSync r;
} Device;

static Device a, b, c;
static Device *on; /* the one whose program is running */

const char *gdl_setting(const char *env)
{
    return on && !strcmp(env, "GDL_SYNC_KEY") && on->key[0] ? on->key : NULL;
}

/* As config.c: the running program has the new value even when the file
 * can't be written. */
int gdl_setting_save(const char *env, const char *value)
{
    if (!on || strcmp(env, "GDL_SYNC_KEY") != 0)
        return -1;
    snprintf(on->key, sizeof on->key, "%s", value ? value : "");
    if (on->ini_locked)
        return -1;
    snprintf(on->ini, sizeof on->ini, "%s", on->key);
    return 0;
}

/* ---- the service ---- */

#define URL "http://sync.test"
#define CHALLENGE "00112233445566778899aabbccddeeff"
#define PAIRING "K7QM3XRA"
#define NO_SAVES "{\"error\":\"no saves for that sync key\"}"

enum {
    FINE,
    NO_ANSWER, /* it can't be reached */
    OFF,       /* cross-save is turned off at the service */
    BUSY,      /* the key's limit for today */
    WEB_PAGE,  /* something else answers: a network's sign-in page */
    LOST,      /* it does what it is asked, but the answer never comes */
    DAMAGED,   /* the saves it sends have a byte changed */
    NEWER      /* ... or come from a newer version of the game */
};

typedef struct Stored {
    char key[GDL_SYNC_KEY + 1]; /* "" when there is none */
    long long rev;
    size_t n;
    unsigned char lus[GDL_LUS_MAX];
} Stored;

static struct {
    Stored keys[4];
    char paired[GDL_SYNC_KEY + 1]; /* the key PAIRING stands for, until it is used */
    int puts, deletes;             /* asked of it, whatever came of them */
    int fault;
    const char *fault_on; /* the method that goes wrong, or NULL: all */
    /* What happens just before the next PUT arrives, once. */
    void (*before_put)(void);
} service;

static Stored *stored(const char *key)
{
    for (int i = 0; i < 4; i++)
        if (key[0] && !strcmp(service.keys[i].key, key))
            return &service.keys[i];
    return NULL;
}

/* How many keys have saves on the server. */
static int keys_stored(void)
{
    int n = 0;

    for (int i = 0; i < 4; i++)
        n += service.keys[i].key[0] != 0;
    return n;
}

static int send_back(int code, const void *data, size_t n, int *status, char **body, size_t *len)
{
    *body = (char *)malloc(n + 1);
    if (!*body)
        return -1;
    memcpy(*body, data, n);
    (*body)[n] = 0;
    *len = n;
    *status = code;
    return 0;
}

static int say(int code, const char *text, int *status, char **body, size_t *len)
{
    return send_back(code, text, strlen(text), status, body, len);
}

static int send_saves(int code, const Stored *s, int fault, int *status, char **body, size_t *len)
{
    int r = send_back(code, s->lus, s->n, status, body, len);

    if (r == 0 && fault == DAMAGED)
        (*body)[*len - 100] ^= 0x40;
    if (r == 0 && fault == NEWER)
        (*body)[4] = 2;
    return r;
}

static int no_answer(char *err, int errsz)
{
    snprintf(err, (size_t)errsz, "no connection");
    return -1;
}

static int put_key(const char *key, const char *headers, const void *data, size_t n, int fault, char *rev_out,
                   size_t rev_n, int *status, char **body, size_t *len)
{
    static GdlLus got;
    const char *m = headers ? strstr(headers, "If-Match: ") : NULL;
    long long want = m ? strtoll(m + 10, NULL, 10) : -1;
    void (*first)(void) = service.before_put;
    char text[64];
    Stored *s;

    service.puts++;
    service.before_put = NULL;
    if (first)
        first();
    s = stored(key);
    if (gdl_lus_parse((const unsigned char *)data, n, &got) != GDL_LUS_OK)
        return say(400, "{\"error\":\"not a saves file\"}", status, body, len);
    if (want < 0)
        return say(428, "{\"error\":\"If-Match: the revision this push replaces\"}", status, body, len);
    if (!s && want != 0)
        return say(404, NO_SAVES, status, body, len);
    if (s && want != s->rev) {
        snprintf(rev_out, rev_n, "%lld", s->rev);
        return send_saves(409, s, fault, status, body, len);
    }
    for (int i = 0; i < 4 && !s; i++)
        if (!service.keys[i].key[0]) {
            s = &service.keys[i];
            snprintf(s->key, sizeof s->key, "%s", key);
            s->rev = 0;
        }
    if (!s)
        return say(507, "{\"error\":\"the service is full, try again later\"}", status, body, len);
    memcpy(s->lus, data, n);
    s->n = n;
    s->rev++;
    snprintf(text, sizeof text, "{\"revision\":%lld}", s->rev);
    return say(200, text, status, body, len);
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    int fault = !service.fault_on || !strcmp(service.fault_on, method) ? service.fault : FINE;
    const char *path, *key;
    char none[8], text[80];
    Stored *s;

    (void)max;
    if (strncmp(url, URL "/v1/", strlen(URL "/v1/")) != 0) {
        CHECK(!"a request to another address");
        return no_answer(err, errsz);
    }
    path = url + strlen(URL);
    if (!want_header || strcmp(want_header, "X-LU-Revision") != 0) {
        header_out = none;
        header_n = sizeof none;
    }
    header_out[0] = 0;
    *status = 0;
    *body = NULL;
    *len = 0;
    service.deletes += !strcmp(method, "DELETE");
    if (fault == NO_ANSWER)
        return no_answer(err, errsz);
    if (fault == OFF)
        return say(503, "{\"error\":\"cross-save is off\"}", status, body, len);
    if (fault == BUSY)
        return say(429, "{\"error\":\"this sync key has pulled enough today, try again tomorrow\"}", status,
                   body, len);
    if (fault == WEB_PAGE)
        return say(200, "<html><body>Sign in to use this network</body></html>", status, body, len);
    if (!strcmp(path, "/v1/challenge"))
        return say(200, "{\"challenge\":\"" CHALLENGE "\",\"bits\":4,\"expires\":600}", status, body, len);
    if (!strcmp(path, "/v1/pair") && !strcmp(method, "POST")) {
        if (!headers || !strstr(headers, "X-LU-Challenge: " CHALLENGE) || !strstr(headers, "X-LU-Nonce: "))
            return say(403, "{\"error\":\"the upload check failed, try again\"}", status, body, len);
        snprintf(service.paired, sizeof service.paired, "%.20s", (const char *)data + strlen("{\"key\":\""));
        if (!stored(service.paired))
            return say(404, NO_SAVES, status, body, len);
        return say(200, "{\"code\":\"" PAIRING "\",\"expires\":1800000000}", status, body, len);
    }
    if (!strncmp(path, "/v1/pair/", 9)) {
        if (strcmp(path + 9, PAIRING) != 0 || !service.paired[0])
            return say(404, "{\"error\":\"no pairing for that code: it lasts 10 minutes and works once\"}",
                       status, body, len);
        snprintf(text, sizeof text, "{\"key\":\"%s\"}", service.paired);
        service.paired[0] = 0;
        return say(200, text, status, body, len);
    }
    if (strncmp(path, "/v1/key/", strlen("/v1/key/")) != 0)
        return say(404, "{\"error\":\"not found\"}", status, body, len);
    key = path + strlen("/v1/key/");
    if (!strcmp(method, "PUT")) {
        int r = put_key(key, headers, data, n, fault, header_out, header_n, status, body, len);
        if (fault != LOST)
            return r;
        free(*body);
        *body = NULL;
        *status = 0;
        return no_answer(err, errsz);
    }
    s = stored(key);
    if (!s)
        return say(404, NO_SAVES, status, body, len);
    if (!strcmp(method, "DELETE")) {
        s->key[0] = 0;
        return say(204, "", status, body, len);
    }
    snprintf(header_out, header_n, "%lld", s->rev);
    return send_saves(200, s, fault, status, body, len);
}

int gdl_http_available(void)
{
    return 1;
}

/* Sync never uses the rest; the libraries it is linked with name them. */
int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    (void)url, (void)accept, (void)token, (void)save_path, (void)body, (void)len, (void)progress, (void)user;
    CHECK(!"gdl_http_get isn't sync's");
    return no_answer(err, errsz);
}

int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz)
{
    (void)url, (void)headers, (void)data, (void)n, (void)status, (void)body, (void)len;
    CHECK(!"gdl_http_post isn't sync's");
    return no_answer(err, errsz);
}

int gdl_http_token_allowed(const char *url)
{
    (void)url;
    return 0;
}

void gdl_http_cleanup(void)
{
}

static void goes_wrong(int fault, const char *method)
{
    service.fault = fault;
    service.fault_on = method;
}

/* ---- the game's own writer of saves (GdlSaveIo), with faults ---- */

static int bad_slot = -1; /* this slot can't be written, once: putting the old saves back goes through */
static int online;        /* a netplay session is on */

static void save_path(const char *user, int slot, const char *file, char *out, size_t n)
{
    snprintf(out, n, "%s/U/00000000003%d%s", user, slot, file);
}

static int writer_busy(void *ctx)
{
    (void)ctx;
    return online;
}

static int writer_write(void *ctx, const char *user, int slot, const unsigned char *meta, size_t meta_n,
                        const unsigned char *xsv, size_t xsv_n)
{
    char path[GDL_LUS_PATH + 64];

    (void)ctx, (void)meta, (void)meta_n; /* the name in the game's own list: not looked at here */
    if (slot == bad_slot) {
        bad_slot = -1;
        return -1;
    }
    save_path(user, slot, "/Game.xsv", path, sizeof path);
    lt_write_bytes(path, xsv, xsv_n);
    return 0;
}

static int writer_remove(void *ctx, const char *user, int slot)
{
    char path[GDL_LUS_PATH + 64];

    (void)ctx;
    save_path(user, slot, "", path, sizeof path);
    if (lt_exists(path))
        lt_remove(path);
    return 0;
}

static const GdlSaveIo game_io = {NULL, writer_busy, writer_write, writer_remove};

/* ---- saves, as the player sees them ---- */

/* "NAME experience" for a slot, "" for an empty one; good until 8 more calls. */
static const char *in_set(const GdlLus *s, int slot)
{
    static char ring[8][32];
    static int at;
    const unsigned char *exp = s->body[slot] + 0x28; /* the Valkyrie's, as play() leaves it */
    GdlLusSlotInfo i;

    at = (at + 1) % 8;
    ring[at][0] = 0;
    gdl_lus_slot_info(s, slot, &i);
    if (i.present)
        snprintf(ring[at], sizeof ring[at], "%s %d", i.name, exp[0] | exp[1] << 8);
    return ring[at];
}

static const char *who(const Device *d, int slot)
{
    static GdlLus s;

    gdl_lus_read(d->user, &s);
    return in_set(&s, slot);
}

static const char *on_server(const char *key, int slot)
{
    static GdlLus s;
    const Stored *k = stored(key);

    return k && gdl_lus_parse(k->lus, k->n, &s) == GDL_LUS_OK ? in_set(&s, slot) : "no saves there";
}

/* In the backup the last sync on d names, which must be in d's own backups. */
static const char *in_backup(const Device *d, int slot)
{
    static GdlLus s;
    char dir[GDL_LUS_PATH];

    gdl_lus_backup_dir(d->user, dir, sizeof dir);
    if (!d->r.backup[0] || strncmp(d->r.backup, dir, strlen(dir)) != 0 ||
        gdl_lus_load(d->r.backup, &s) != GDL_LUS_OK)
        return "no backup";
    return in_set(&s, slot);
}

static int backups(const Device *d)
{
    static GdlLusFile f[GDL_LUS_KEEP + 2];
    char dir[GDL_LUS_PATH];
    const char *dirs[2] = {NULL, NULL};

    gdl_lus_backup_dir(d->user, dir, sizeof dir);
    dirs[0] = dir;
    return gdl_lus_list(dirs, f, GDL_LUS_KEEP + 2);
}

/* A game on d: the character in slot has this experience now (name NULL:
 * it was deleted). */
static void play(Device *d, int slot, const char *name, int exp)
{
    static GdlLus s;
    unsigned char *p = s.body[slot];

    gdl_lus_read(d->user, &s);
    memset(p, 0, GDL_CHAR_SIZE);
    s.present[slot] = name != NULL;
    if (name) {
        memcpy(p, name, strlen(name));
        p[0x8] = 1; /* the Valkyrie */
        p[0xB] = 1;
        p[0x28] = (unsigned char)exp;
        p[0x29] = (unsigned char)(exp >> 8);
    }
    CHECK_INT(put_slots(d->user, &s, (1u << GDL_CHAR_SLOTS) - 1, &game_io), -1); /* no slot failed */
}

/* A device as it is, to see that a sync changed nothing of it. */
typedef struct Snap {
    unsigned long saves;
    char ini[GDL_SYNC_KEY + 1], key[GDL_SYNC_KEY + 1];
    GdlSyncState state;
    int backups;
} Snap;

static Snap look(const Device *d)
{
    static GdlLus s;
    Snap n;

    gdl_lus_read(d->user, &s);
    n.saves = gdl_lus_hash(&s);
    snprintf(n.ini, sizeof n.ini, "%s", d->ini);
    snprintf(n.key, sizeof n.key, "%s", d->key);
    gdl_sync_state_load(d->user, &n.state);
    n.backups = backups(d);
    return n;
}

#define CHECK_KEPT(d, was)                          \
    do {                                            \
        Snap kept = look(d);                        \
        CHECK(kept.saves == (was).saves);           \
        CHECK_STR(kept.ini, (was).ini);             \
        CHECK_STR(kept.key, (was).key);             \
        CHECK_INT(kept.state.rev, (was).state.rev); \
        CHECK(kept.state.hash == (was).state.hash); \
        CHECK_INT(kept.backups, (was).backups);     \
    } while (0)

/* A sync that didn't work says so, never that all is well. */
#define CHECK_SAYS(d, part)                                       \
    do {                                                          \
        CHECK_HAS(saves_sync_text(&(d)->r), part);                \
        CHECK(!strstr(saves_sync_text(&(d)->r), "up to date"));   \
        CHECK(!strstr(saves_sync_text(&(d)->r), "went to the"));  \
        CHECK(!strstr(saves_sync_text(&(d)->r), "are here now")); \
    } while (0)

/* ---- what the player does ---- */

static SavesSync *ready(Device *d, int push_only)
{
    SavesSync *r = &d->r;

    on = d;
    saves_sync_free(r);
    memset(r, 0, sizeof *r);
    snprintf(r->url, sizeof r->url, "%s", URL);
    snprintf(r->user, sizeof r->user, "%s", d->user);
    snprintf(r->key, sizeof r->key, "%s", saves_sync_key());
    r->io = d->io;
    r->push_only = push_only;
    return r;
}

/* The game starts: gdl.ini is read, and the start screen syncs. */
static int start(Device *d)
{
    snprintf(d->key, sizeof d->key, "%s", d->ini);
    return saves_sync_run(ready(d, 0));
}

static int quit_game(Device *d)
{
    return saves_sync_run(ready(d, 1));
}

/* The answer to "Which saves do you keep?". */
static int keep_mine(Device *d)
{
    on = d;
    return saves_sync_resolve(&d->r, 1);
}

static int take_theirs(Device *d)
{
    on = d;
    return saves_sync_resolve(&d->r, 0);
}

static void new_device(Device *d, const char *name)
{
    saves_sync_free(&d->r);
    memset(d, 0, sizeof *d);
    snprintf(d->user, sizeof d->user, "%.900s", lt_path(name));
    d->io = &game_io;
    lt_remove(d->user);
    lt_mkdirs(d->user);
}

static void new_devices(void)
{
    memset(&service, 0, sizeof service);
    new_device(&a, "a");
    new_device(&b, "b");
    new_device(&c, "c");
}

/* A and B on one key, in step: ARWEN 500 in the first slot. */
static void pair_up(void)
{
    new_devices();
    play(&a, 0, "ARWEN", 500);
    play(&b, 0, "ARWEN", 500);
    CHECK_INT(saves_sync_turn_on(ready(&a, 0)), SAVES_SYNC_PUSHED);
    CHECK_INT(saves_sync_join(ready(&b, 0), a.key), SAVES_SYNC_SAME);
}

/* With a file where the folder goes no backup can be written, as on a full
 * drive. */
static void block_backups(Device *d, int block)
{
    char dir[GDL_LUS_PATH];

    gdl_lus_backup_dir(d->user, dir, sizeof dir);
    lt_remove(dir);
    if (block)
        lt_write(dir, "");
}

/* ---- the checks ---- */

/* The first device turns sync on; the next two get its saves, one with the
 * pairing code and one with the key typed by hand. */
static void turned_on_and_joined(void)
{
    char code[GDL_SYNC_CODE + 1], typed[32], err[300];
    long long expires;
    int puts;

    new_devices();
    play(&a, 0, "ARWEN", 500);
    play(&a, 3, "BRUNO", 90);
    CHECK_INT(saves_sync_turn_on(ready(&a, 0)), SAVES_SYNC_PUSHED);
    CHECK_HAS(saves_sync_text(&a.r), "This device's saves went to the server");
    CHECK_INT(strlen(a.ini), GDL_SYNC_KEY);
    CHECK_STR(a.r.key, a.ini); /* the one the page shows */
    CHECK_STR(on_server(a.ini, 0), "ARWEN 500");
    CHECK_STR(on_server(a.ini, 3), "BRUNO 90");
    CHECK_STR(on_server(a.ini, 1), "");

    CHECK_INT(gdl_sync_pair(URL, a.r.key, code, &expires, NULL, err, sizeof err), GDL_SYNC_OK);
    gdl_sync_shown(code, typed, sizeof typed);
    CHECK_INT(saves_sync_join(ready(&b, 0), typed), SAVES_SYNC_TOOK);
    CHECK_HAS(saves_sync_text(&b.r), "from your other device are here now");
    CHECK_STR(b.ini, a.ini);
    CHECK_STR(who(&b, 0), "ARWEN 500");
    CHECK_STR(who(&b, 3), "BRUNO 90");

    /* The code works once; what isn't a code or a key is told so. Neither
     * turns sync on. */
    CHECK_INT(saves_sync_join(ready(&c, 0), typed), SAVES_SYNC_FAILED);
    CHECK_SAYS(&c, "works once");
    CHECK_INT(saves_sync_join(ready(&c, 0), "K7QM-3XR"), SAVES_SYNC_FAILED);
    CHECK_SAYS(&c, "A pairing code is 8 letters and numbers, a sync key 20.");
    CHECK_STR(c.key, "");

    gdl_sync_shown(a.ini, typed, sizeof typed);
    for (char *p = typed; *p; p++)
        *p = (char)tolower((unsigned char)*p);
    CHECK_INT(saves_sync_join(ready(&c, 0), typed), SAVES_SYNC_TOOK);
    CHECK_STR(c.ini, a.ini);
    CHECK_STR(who(&c, 3), "BRUNO 90");

    /* With nothing changed nothing is sent or replaced, and it says so. */
    puts = service.puts;
    CHECK_INT(start(&a), SAVES_SYNC_SAME);
    CHECK_STR(saves_sync_text(&a.r), "Your saves are up to date.");
    CHECK_INT(quit_game(&a), SAVES_SYNC_SAME);
    CHECK_INT(start(&b), SAVES_SYNC_SAME);
    CHECK_INT(quit_game(&c), SAVES_SYNC_SAME);
    CHECK_INT(service.puts, puts);
    CHECK_INT(backups(&a), 0);
    CHECK_INT(backups(&b), 1); /* from joining */
}

/* Each side's changes arrive on the other: a level gained, a new character,
 * a deleted one. The set they replace is in backups. */
static void changes_travel(void)
{
    Snap was;
    int puts;

    pair_up();
    a.io = b.io = NULL; /* synced from the launcher */
    play(&a, 0, "ARWEN", 800);
    play(&a, 5, "ELFIE", 5);
    CHECK_INT(quit_game(&a), SAVES_SYNC_PUSHED);
    was = look(&b);
    CHECK_INT(quit_game(&b), SAVES_SYNC_LATER); /* nothing comes down at exit */
    CHECK_SAYS(&b, "the next start syncs them");
    CHECK_KEPT(&b, was);
    CHECK_INT(start(&b), SAVES_SYNC_TOOK);
    CHECK_STR(who(&b, 0), "ARWEN 800");
    CHECK_STR(who(&b, 5), "ELFIE 5");
    CHECK_STR(in_backup(&b, 0), "ARWEN 500");
    CHECK_STR(in_backup(&b, 5), "");

    play(&b, 0, NULL, 0);
    play(&b, 5, "ELFIE", 20);
    CHECK_INT(quit_game(&b), SAVES_SYNC_PUSHED);
    CHECK_INT(start(&a), SAVES_SYNC_TOOK);
    CHECK_STR(who(&a, 0), "");
    CHECK_STR(who(&a, 5), "ELFIE 20");
    CHECK_STR(in_backup(&a, 0), "ARWEN 800");
    CHECK_STR(in_backup(&a, 5), "ELFIE 5");

    /* Both came to the same saves: there is nothing to ask or send, and the
     * next change goes up as any other. */
    play(&a, 5, "ELFIE", 60);
    play(&b, 5, "ELFIE", 60);
    CHECK_INT(quit_game(&a), SAVES_SYNC_PUSHED);
    puts = service.puts;
    CHECK_INT(start(&b), SAVES_SYNC_SAME);
    CHECK_INT(service.puts, puts);
    play(&b, 5, "ELFIE", 70);
    CHECK_INT(quit_game(&b), SAVES_SYNC_PUSHED);
    CHECK_STR(on_server(a.ini, 5), "ELFIE 70");
}

/* When B's own set goes up, A's must be in B's backups already, all of it. */
static void theirs_is_kept_by_now(void)
{
    CHECK_STR(in_backup(&b, 0), "ARWEN 900");
    CHECK_STR(in_backup(&b, 6), "GWEN 40");
}

/* Both changed: at exit it waits, at the start the player is asked, and
 * nothing moves before the answer. */
static void both_changed(void)
{
    Snap was;

    pair_up();
    play(&a, 0, "ARWEN", 800);
    play(&b, 0, "ARWEN", 700);
    play(&b, 1, "CASS", 10);
    CHECK_INT(quit_game(&a), SAVES_SYNC_PUSHED);
    was = look(&b);
    CHECK_INT(quit_game(&b), SAVES_SYNC_LATER);
    CHECK_SAYS(&b, "the next start syncs them");
    CHECK_KEPT(&b, was);
    CHECK_STR(on_server(b.ini, 0), "ARWEN 800");

    CHECK_INT(start(&b), SAVES_SYNC_ASK);
    CHECK_SAYS(&b, "Both devices changed these saves");
    CHECK_STR(in_set(b.r.here, 0), "ARWEN 700");
    CHECK_STR(in_set(b.r.here, 1), "CASS 10");
    CHECK_STR(in_set(b.r.theirs, 0), "ARWEN 800");
    CHECK_STR(in_set(b.r.theirs, 1), "");
    CHECK_KEPT(&b, was);
    CHECK_STR(on_server(b.ini, 0), "ARWEN 800");

    /* Decide later: asked again at the next start. */
    CHECK_INT(start(&b), SAVES_SYNC_ASK);
    CHECK_INT(take_theirs(&b), SAVES_SYNC_TOOK);
    CHECK_STR(who(&b, 0), "ARWEN 800");
    CHECK_STR(who(&b, 1), "");
    CHECK_STR(in_backup(&b, 0), "ARWEN 700");
    CHECK_STR(in_backup(&b, 1), "CASS 10");
    CHECK_INT(start(&b), SAVES_SYNC_SAME);

    /* Again, keeping this device's: it goes up, the other's to backups. */
    play(&a, 0, "ARWEN", 900);
    play(&a, 6, "GWEN", 40);
    play(&b, 0, "ARWEN", 850);
    CHECK_INT(quit_game(&a), SAVES_SYNC_PUSHED);
    CHECK_INT(start(&b), SAVES_SYNC_ASK);
    service.before_put = theirs_is_kept_by_now;
    CHECK_INT(keep_mine(&b), SAVES_SYNC_PUSHED);
    CHECK(!service.before_put);
    CHECK_STR(who(&b, 0), "ARWEN 850");
    CHECK_STR(on_server(b.ini, 0), "ARWEN 850");
    CHECK_STR(on_server(b.ini, 6), "");
    CHECK_INT(start(&a), SAVES_SYNC_TOOK);
    CHECK_STR(who(&a, 0), "ARWEN 850");
    CHECK_STR(in_backup(&a, 0), "ARWEN 900");
}

/* A device with saves of its own joins: it is asked, never overwritten. That
 * its saves are as they were at the last sync with an earlier key means
 * nothing to the new one. */
static void joined_with_other_saves(void)
{
    Snap was;

    pair_up();
    CHECK_INT(saves_sync_turn_off(ready(&b, 0)), SAVES_SYNC_SAME);
    CHECK_INT(start(&a), SAVES_SYNC_GONE);
    play(&a, 0, "ARWEN", 800);
    CHECK_INT(saves_sync_turn_on(ready(&a, 0)), SAVES_SYNC_PUSHED);
    was = look(&b);
    CHECK_INT(saves_sync_join(ready(&b, 0), a.ini), SAVES_SYNC_ASK);
    CHECK_STR(b.ini, a.ini);
    CHECK(look(&b).saves == was.saves);
    CHECK_STR(on_server(a.ini, 0), "ARWEN 800");
    CHECK_INT(take_theirs(&b), SAVES_SYNC_TOOK);
    CHECK_STR(who(&b, 0), "ARWEN 800");
    CHECK_STR(in_backup(&b, 0), "ARWEN 500");
}

/* No backup, no change: on this device or on the server. */
static void no_room_for_a_backup(void)
{
    Snap was;
    int puts;

    pair_up();
    play(&a, 0, "ARWEN", 800);
    CHECK_INT(quit_game(&a), SAVES_SYNC_PUSHED);
    block_backups(&b, 1);
    was = look(&b);
    CHECK_INT(start(&b), SAVES_SYNC_FAILED);
    CHECK_SAYS(&b, "nothing was changed");
    CHECK_KEPT(&b, was);

    play(&b, 0, "ARWEN", 700); /* now both changed */
    was = look(&b);
    puts = service.puts;
    CHECK_INT(start(&b), SAVES_SYNC_ASK);
    CHECK_INT(take_theirs(&b), SAVES_SYNC_FAILED);
    CHECK_SAYS(&b, "nothing was changed");
    CHECK_KEPT(&b, was);
    CHECK_INT(start(&b), SAVES_SYNC_ASK);
    CHECK_INT(keep_mine(&b), SAVES_SYNC_FAILED);
    CHECK_SAYS(&b, "nothing was changed");
    CHECK_KEPT(&b, was);
    CHECK_INT(service.puts, puts);
    CHECK_STR(on_server(b.ini, 0), "ARWEN 800");

    /* With room again the question is still there. */
    block_backups(&b, 0);
    CHECK_INT(start(&b), SAVES_SYNC_ASK);
    CHECK_INT(take_theirs(&b), SAVES_SYNC_TOOK);
    CHECK_STR(in_backup(&b, 0), "ARWEN 700");
}

/* A save that can't be written puts the old ones back, and during an online
 * game none change. The next sync still brings the new ones. */
static void a_save_cant_be_written(void)
{
    Snap was;

    pair_up();
    play(&a, 0, "ARWEN", 800);
    play(&a, 4, "ELFIE", 5);
    CHECK_INT(quit_game(&a), SAVES_SYNC_PUSHED);
    was = look(&b);
    online = 1;
    CHECK_INT(start(&b), SAVES_SYNC_FAILED);
    CHECK_SAYS(&b, "during an online");
    CHECK_KEPT(&b, was);
    online = 0;
    bad_slot = 4;
    CHECK_INT(start(&b), SAVES_SYNC_FAILED);
    CHECK_SAYS(&b, "put back as they were");
    CHECK_INT(bad_slot, -1);
    was.backups++; /* the one made first stays */
    CHECK_KEPT(&b, was);
    CHECK_INT(start(&b), SAVES_SYNC_TOOK);
    CHECK_STR(who(&b, 0), "ARWEN 800");
    CHECK_STR(who(&b, 4), "ELFIE 5");
    CHECK_STR(in_backup(&b, 0), "ARWEN 500");
}

/* C, in step till now, plays on and closes its game while B's saves are on
 * their way up. */
static int c_plays_to;

static void c_gets_there_first(void)
{
    play(&c, 0, "ARWEN", c_plays_to);
    CHECK_INT(quit_game(&c), SAVES_SYNC_PUSHED);
    on = &b;
}

/* Another device's saves arrive between B's pull and its push: they aren't
 * overwritten. */
static void beaten_to_it(void)
{
    Snap was;

    pair_up();
    CHECK_INT(saves_sync_join(ready(&c, 0), a.ini), SAVES_SYNC_TOOK);
    play(&b, 0, "ARWEN", 600);
    was = look(&b);
    service.before_put = c_gets_there_first;
    c_plays_to = 1000;
    CHECK_INT(start(&b), SAVES_SYNC_ASK);
    CHECK_KEPT(&b, was);
    CHECK_STR(on_server(b.ini, 0), "ARWEN 1000");
    CHECK_STR(in_set(b.r.here, 0), "ARWEN 600");
    CHECK_STR(in_set(b.r.theirs, 0), "ARWEN 1000");

    /* And again while the player made up their mind: asked about those. */
    service.before_put = c_gets_there_first;
    c_plays_to = 1100;
    CHECK_INT(keep_mine(&b), SAVES_SYNC_ASK);
    CHECK_STR(on_server(b.ini, 0), "ARWEN 1100");
    CHECK_STR(in_set(b.r.theirs, 0), "ARWEN 1100");
    CHECK_INT(keep_mine(&b), SAVES_SYNC_PUSHED);
    CHECK_STR(on_server(b.ini, 0), "ARWEN 600");
    CHECK_STR(in_backup(&b, 0), "ARWEN 1100");

    /* At exit it waits for the next start. */
    CHECK_INT(start(&c), SAVES_SYNC_TOOK);
    play(&b, 0, "ARWEN", 650);
    was = look(&b);
    service.before_put = c_gets_there_first;
    c_plays_to = 1200;
    CHECK_INT(quit_game(&b), SAVES_SYNC_LATER);
    CHECK_KEPT(&b, was);
    CHECK_STR(on_server(b.ini, 0), "ARWEN 1200");
    CHECK_INT(start(&b), SAVES_SYNC_ASK);
}

/* Answers that can't be right change nothing here, and the next sync still
 * sees what there is to do. */
static void answers_that_dont_read(void)
{
    static const struct {
        int fault;
        const char *says;
    } bad[] = {{DAMAGED, "came from the server are damaged"},
               {NEWER, "newer version of the game"},
               {WEB_PAGE, "didn't come from the cross-save service"}};
    Snap was;
    int puts;

    pair_up();
    CHECK_INT(saves_sync_join(ready(&c, 0), a.ini), SAVES_SYNC_TOOK);
    play(&a, 0, "ARWEN", 800);
    CHECK_INT(quit_game(&a), SAVES_SYNC_PUSHED);
    was = look(&b);
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        goes_wrong(bad[i].fault, "GET");
        CHECK_INT(start(&b), SAVES_SYNC_FAILED);
        CHECK_SAYS(&b, bad[i].says);
        CHECK_KEPT(&b, was);
    }
    goes_wrong(FINE, NULL);
    CHECK_INT(start(&b), SAVES_SYNC_TOOK);
    CHECK_STR(who(&b, 0), "ARWEN 800");

    /* Going up: something else answered, then the service's own answer was
     * lost. B can't know they arrived ... */
    play(&b, 0, "ARWEN", 900);
    was = look(&b);
    goes_wrong(WEB_PAGE, "PUT");
    CHECK_INT(quit_game(&b), SAVES_SYNC_FAILED);
    CHECK_SAYS(&b, "didn't come from the cross-save service");
    CHECK_KEPT(&b, was);
    goes_wrong(LOST, "PUT");
    CHECK_INT(quit_game(&b), SAVES_SYNC_FAILED);
    CHECK_SAYS(&b, "couldn't be reached");
    CHECK_KEPT(&b, was);
    /* ... and the next sync finds them there: nothing to ask or send. */
    goes_wrong(FINE, NULL);
    puts = service.puts;
    CHECK_INT(start(&b), SAVES_SYNC_SAME);
    CHECK_INT(service.puts, puts);
    CHECK_STR(on_server(b.ini, 0), "ARWEN 900");

    /* Beaten to it, and the other's saves come back damaged. */
    CHECK_INT(start(&c), SAVES_SYNC_TOOK);
    play(&b, 0, "ARWEN", 950);
    was = look(&b);
    service.before_put = c_gets_there_first;
    c_plays_to = 1000;
    goes_wrong(DAMAGED, "PUT");
    CHECK_INT(start(&b), SAVES_SYNC_FAILED);
    CHECK_SAYS(&b, "came from the server are damaged");
    CHECK_KEPT(&b, was);
    goes_wrong(FINE, NULL);
    CHECK_INT(start(&b), SAVES_SYNC_ASK);
}

/* No service: whatever is tried, everything here stays as it was, sync isn't
 * half on or half off, and the reason is given. */
static void no_service(void)
{
    static const struct {
        int fault, result;
        const char *says;
    } down[] = {{NO_ANSWER, SAVES_SYNC_FAILED, "couldn't be reached"},
                {OFF, SAVES_SYNC_OFF, "service is off right now"},
                {BUSY, SAVES_SYNC_FAILED, "try again tomorrow"}};
    Snap was, was_c;

    pair_up();
    play(&a, 0, "ARWEN", 800);
    CHECK_INT(quit_game(&a), SAVES_SYNC_PUSHED);
    play(&b, 0, "ARWEN", 700);
    play(&c, 2, "DUNK", 7);
    was = look(&b);
    was_c = look(&c);
    for (size_t i = 0; i < sizeof down / sizeof down[0]; i++) {
        goes_wrong(down[i].fault, NULL);
        CHECK_INT(start(&b), down[i].result);
        CHECK_SAYS(&b, down[i].says);
        CHECK_INT(quit_game(&b), down[i].result);
        CHECK_SAYS(&b, down[i].says);
        CHECK_KEPT(&b, was);
        CHECK_INT(saves_sync_turn_off(ready(&b, 0)), down[i].result);
        CHECK_SAYS(&b, down[i].says);
        CHECK_KEPT(&b, was);
        CHECK_INT(saves_sync_turn_on(ready(&c, 0)), down[i].result);
        CHECK_SAYS(&c, down[i].says);
        CHECK_INT(saves_sync_join(ready(&c, 0), PAIRING), down[i].result);
        CHECK_SAYS(&c, down[i].says);
        CHECK_KEPT(&c, was_c);
    }
    goes_wrong(FINE, NULL);
    CHECK_INT(keys_stored(), 1);
    CHECK_STR(on_server(a.ini, 0), "ARWEN 800");
    CHECK_INT(start(&b), SAVES_SYNC_ASK);

    /* [sync] url = off never asks anything of anyone. */
    was = look(&b);
    snprintf(ready(&b, 0)->url, sizeof b.r.url, "off");
    CHECK_INT(saves_sync_run(&b.r), SAVES_SYNC_OFF);
    CHECK_SAYS(&b, "off in this game's settings");
    CHECK_KEPT(&b, was);
}

static void a_turns_off(void)
{
    CHECK_INT(saves_sync_turn_off(ready(&a, 0)), SAVES_SYNC_SAME);
    on = &b;
}

/* Turned off on one device: the server's copy goes, the other is told and
 * goes off too. Both keep their saves, and none go up again. */
static void turned_off(void)
{
    for (int in_between = 0; in_between < 2; in_between++) {
        pair_up();
        play(&b, 0, "ARWEN", 600);
        if (in_between)
            service.before_put = a_turns_off; /* B's saves were on their way */
        else
            a_turns_off();
        CHECK_INT(quit_game(&b), SAVES_SYNC_GONE);
        CHECK_SAYS(&b, "so sync is off here too");
        CHECK_STR(a.ini, "");
        CHECK_STR(b.ini, "");
        CHECK_INT(keys_stored(), 0);
        CHECK_STR(who(&a, 0), "ARWEN 500");
        CHECK_STR(who(&b, 0), "ARWEN 600");
        CHECK_INT(start(&b), SAVES_SYNC_OFF);
        CHECK_SAYS(&b, "Sync is off.");
        CHECK_INT(keys_stored(), 0);
    }
    /* Off here when it is gone there already: simply off. */
    pair_up();
    a_turns_off();
    CHECK_INT(saves_sync_turn_off(ready(&b, 0)), SAVES_SYNC_SAME);
    CHECK_STR(b.ini, "");
    CHECK_STR(who(&b, 0), "ARWEN 500");
}

/* gdl.ini can't be written: sync doesn't come on, no saves change and none
 * are left on the server under a key nobody has. */
static void gdl_ini_cant_be_written(void)
{
    pair_up();
    play(&c, 2, "DUNK", 7);
    c.ini_locked = 1;
    CHECK_INT(saves_sync_turn_on(ready(&c, 0)), SAVES_SYNC_FAILED);
    CHECK_SAYS(&c, "couldn't be written to gdl.ini, so sync stays off");
    CHECK_INT(service.deletes, 1);
    CHECK_INT(keys_stored(), 1); /* A's and B's */
    CHECK_INT(start(&c), SAVES_SYNC_OFF);

    CHECK_INT(saves_sync_join(ready(&c, 0), a.ini), SAVES_SYNC_FAILED);
    CHECK_SAYS(&c, "couldn't be written to gdl.ini");
    CHECK_STR(c.ini, "");
    CHECK_STR(who(&c, 0), "");
    CHECK_STR(who(&c, 2), "DUNK 7");
    CHECK_STR(on_server(a.ini, 0), "ARWEN 500");
    CHECK_STR(on_server(a.ini, 2), "");
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "saves_sync");
    turned_on_and_joined();
    changes_travel();
    both_changed();
    joined_with_other_saves();
    no_room_for_a_backup();
    a_save_cant_be_written();
    beaten_to_it();
    answers_that_dont_read();
    no_service();
    turned_off();
    gdl_ini_cant_be_written();
    saves_sync_free(&a.r);
    saves_sync_free(&b.r);
    saves_sync_free(&c.r);
    return lt_end("saves_sync");
}
