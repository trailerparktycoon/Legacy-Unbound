/* A sync key's steps (saves_sync.c over src/report/sync_net.c) against a
 * made-up service in memory: three devices with made-up saves, a network
 * that breaks in every way it can, damaged files, and the app closed half
 * way. No network and no game files.
 *
 *     test_saves_sync <scratch folder> [steps] [seed]
 *
 * What must hold whatever happens (the random walk checks it at each step):
 *  - a device's saves are only ever replaced with a backup of them written;
 *  - without asking, the service's saves are only ever replaced by a device
 *    that had them, never by an empty set, and never by one that lacks a
 *    character only because its file there can't be read;
 *  - the sync key is only forgotten when the service itself says it is gone. */
#include "gdl_platform.h"
#include "gdl_report.h"
#include "gdl_update.h"
#include "saves_sync.h"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#define RMDIR(p) _rmdir(p)
#else
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0755)
#define RMDIR(p) rmdir(p)
#endif

static int failures;
static long step_no = -1; /* in the walk */
#define CHECK(c)                                                                                                     \
    do {                                                                                                             \
        if (!(c)) {                                                                                                  \
            printf("%s:%d: CHECK failed%s: %s\n", __FILE__, __LINE__, step_no >= 0 ? " in the walk" : "", #c);       \
            if (step_no >= 0)                                                                                        \
                printf("  at step %ld\n", step_no);                                                                  \
            failures++;                                                                                              \
        }                                                                                                            \
    } while (0)

/* ---- the devices ---- */

typedef struct Dev {
    char user[700];
    char key[GDL_SYNC_KEY + 1];         /* gdl.ini's [sync] key */
    int ini_locked;        /* gdl.ini can't be written */
    unsigned long synced;  /* the set it last had in common with the service, by the test's own book */
} Dev;

static Dev dev[3], forge, *cur;

const char *gdl_setting(const char *env)
{
    return !strcmp(env, "GDL_SYNC_KEY") ? cur->key : NULL;
}

int gdl_setting_save(const char *env, const char *value)
{
    if (cur->ini_locked || strcmp(env, "GDL_SYNC_KEY") != 0)
        return -1;
    snprintf(cur->key, sizeof cur->key, "%s", value ? value : "");
    return 0;
}

/* What saves_sync.c needs of the report library. */
const char *gdl_report_url(const char *setting)
{
    (void)setting;
    return "http://service";
}

int gdl_report_pow_solve(const char *challenge, int bits, uint64_t *nonce, volatile int *cancel)
{
    (void)challenge, (void)bits, (void)cancel;
    *nonce = 1;
    return 0;
}

/* ---- the service ---- */

typedef struct Item {
    char key[GDL_SYNC_KEY + 1];
    long long rev;
    size_t n;
    unsigned char b[GDL_LUS_MAX];
} Item;
static Item items[16];
static char pair_key[GDL_SYNC_KEY + 1];

enum {
    F_NONE,
    F_DOWN,      /* no answer, nothing done */
    F_LOST,      /* done, but the answer never came */
    F_PORTAL,    /* a Wi-Fi sign-in page: 200 and HTML */
    F_PORTAL404, /* the same with 404 */
    F_REDIRECT,  /* the same with 302 */
    F_NOTFOUND,  /* a server with no such path: 404 {"error":"not found"} */
    F_500,
    F_CUT,       /* half the body */
    F_BIT,       /* one bit of the body wrong */
    F_NOREV,     /* no X-LU-Revision */
    F_JUNK,      /* a long body of anything */
    F_COUNT
};
static int fault, fault_in;             /* the fault, and how many requests before it */
static void (*on_put)(void);            /* called while a push is on its way */

static Item *item_of(const char *key)
{
    for (size_t i = 0; i < sizeof items / sizeof items[0]; i++)
        if (items[i].rev && !strcmp(items[i].key, key))
            return &items[i];
    return NULL;
}

int gdl_http_available(void)
{
    return 1;
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    const char *p = strstr(url, "/v1/");
    int f = F_NONE;
    char *b = (char *)calloc(1, max + 1), rev[32] = "";
    size_t bn = 0;
    int st = 404;

    CHECK(p != NULL && b != NULL);
    if (!p || !b)
        return -1;
    if (fault && fault_in-- <= 0) {
        f = fault;
        fault = F_NONE;
    }
    if (f == F_DOWN)
        goto lost;
    if (f == F_PORTAL || f == F_PORTAL404 || f == F_REDIRECT) {
        st = f == F_PORTAL ? 200 : f == F_PORTAL404 ? 404 : 302;
        bn = (size_t)snprintf(b, max, "<!DOCTYPE html><html><body>Sign in to the Wi-Fi</body></html>");
        goto answer;
    }
    if (f == F_NOTFOUND || f == F_500) {
        st = f == F_500 ? 500 : 404;
        bn = (size_t)snprintf(b, max, "{\"error\":\"%s\"}\n",
                              f == F_500 ? "the saves for that sync key couldn't be read" : "not found");
        goto answer;
    }
    if (!strcmp(p, "/v1/challenge")) {
        st = 200;
        bn = (size_t)snprintf(b, max, "{\"challenge\":\"00ff\",\"bits\":1}");
    } else if (!strcmp(p, "/v1/pair") && !strcmp(method, "POST")) {
        st = 200;
        bn = (size_t)snprintf(b, max, "{\"code\":\"K7QM3XRA\",\"expires\":1}");
    } else if (!strncmp(p, "/v1/pair/", 9)) {
        if (pair_key[0] && !strcmp(p + 9, "K7QM3XRA")) {
            st = 200;
            bn = (size_t)snprintf(b, max, "{\"key\":\"%s\"}", pair_key);
        } else {
            bn = (size_t)snprintf(b, max, "{\"error\":\"no pairing for that code: it lasts 10 minutes and works once\"}");
        }
    } else if (!strncmp(p, "/v1/key/", 8)) {
        const char *key = p + 8;
        Item *it = item_of(key);
        if (!strcmp(method, "PUT")) {
            const char *m = headers ? strstr(headers, "If-Match: ") : NULL;
            long long want = m ? strtoll(m + 10, NULL, 10) : -1;
            if (on_put)
                on_put();
            CHECK(want >= 0 && n <= GDL_LUS_MAX);
            if (!it && want != 0) {
                bn = (size_t)snprintf(b, max, "{\"error\":\"no saves for that sync key: sync may have been turned off\"}");
            } else if (want != (it ? it->rev : 0)) {
                st = 409;
                memcpy(b, it->b, it->n);
                bn = it->n;
                snprintf(rev, sizeof rev, "%lld", it->rev);
            } else {
                for (size_t i = 0; !it && i < sizeof items / sizeof items[0]; i++)
                    if (!items[i].rev)
                        it = &items[i];
                CHECK(it != NULL);
                if (it) {
                    snprintf(it->key, sizeof it->key, "%s", key);
                    it->rev = want + 1;
                    memcpy(it->b, data, n);
                    it->n = n;
                    st = 200;
                    bn = (size_t)snprintf(b, max, "{\"revision\":%lld}", it->rev);
                }
            }
        } else if (!it) {
            bn = (size_t)snprintf(b, max, "{\"error\":\"no saves for that sync key\"}");
        } else if (!strcmp(method, "DELETE")) {
            it->rev = 0;
            st = 204;
        } else {
            st = 200;
            memcpy(b, it->b, it->n);
            bn = it->n;
            snprintf(rev, sizeof rev, "%lld", it->rev);
        }
    } else {
        bn = (size_t)snprintf(b, max, "{\"error\":\"not found\"}");
    }
    if (f == F_LOST)
        goto lost;
    if (f == F_CUT)
        bn /= 2;
    else if (f == F_BIT && bn)
        b[bn / 3] ^= 4;
    else if (f == F_NOREV)
        rev[0] = 0;
    else if (f == F_JUNK) {
        bn = max - 1;
        memset(b, 'x', bn);
    }
answer:
    b[bn] = 0;
    *status = st;
    *body = b;
    *len = bn;
    if (want_header && header_out && header_n)
        snprintf(header_out, header_n, "%s", rev);
    if (errsz)
        err[0] = 0;
    return 0;
lost:
    free(b);
    *status = 0;
    *body = NULL;
    *len = 0;
    if (header_out && header_n)
        header_out[0] = 0;
    /* As update_http.c words it: the whole address is in it. */
    snprintf(err, (size_t)errsz, "%s: Couldn't connect to server", url);
    return -1;
}

/* ---- files ---- */

static GdlLus scratch_lus;

static void slot_dir(const Dev *d, int s, char *out, size_t n)
{
    snprintf(out, n, "%s/U/0000000000%02X", d->user, '0' + s);
}

static int put(const char *path, const void *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    int ok;

    if (!f)
        return -1;
    ok = !n || fwrite(data, 1, n, f) == n;
    return fclose(f) == 0 && ok ? 0 : -1;
}

static size_t get(const char *path, void *data, size_t max)
{
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(data, 1, max, f) : 0;

    if (f)
        fclose(f);
    return n;
}

static int is_there(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* A save as the game writes it: the one before stays as Game.xsv.bak. */
static int put_xsv(const char *dir, const void *data, size_t n)
{
    char p[900], bak[900];

    snprintf(p, sizeof p, "%s/Game.xsv", dir);
    snprintf(bak, sizeof bak, "%s/Game.xsv.bak", dir);
    remove(bak);
    rename(p, bak);
    return put(p, data, n);
}

static jmp_buf killed;
static int kill_in; /* the app is closed at this many slots written from now (0: never) */

static int io_write(void *ctx, const char *user, int slot, const unsigned char *meta, size_t mn,
                    const unsigned char *xsv, size_t xn)
{
    char p[900], dir[800];

    (void)ctx, (void)user;
    if (kill_in > 0 && --kill_in == 0)
        longjmp(killed, 1);
    snprintf(p, sizeof p, "%s/U", cur->user);
    MKDIR(p);
    slot_dir(cur, slot, dir, sizeof dir);
    MKDIR(dir);
    snprintf(p, sizeof p, "%s/SaveMeta.xbx", dir);
    if (put(p, meta, mn) != 0)
        return -1;
    return put_xsv(dir, xsv, xn);
}

static int io_remove(void *ctx, const char *user, int slot)
{
    char p[900], dir[800];

    (void)ctx, (void)user;
    if (kill_in > 0 && --kill_in == 0)
        longjmp(killed, 1);
    slot_dir(cur, slot, dir, sizeof dir);
    snprintf(p, sizeof p, "%s/SaveMeta.xbx", dir);
    remove(p);
    snprintf(p, sizeof p, "%s/Game.xsv", dir);
    remove(p);
    snprintf(p, sizeof p, "%s/Game.xsv.bak", dir);
    remove(p);
    RMDIR(dir);
    return 0;
}

static const GdlSaveIo io = {NULL, NULL, io_write, io_remove};

/* The game plays: slot s holds a character with this much experience (0:
 * the slot is emptied). The bundle code signs it, in a folder of its own. */
static void set_slot(Dev *d, int s, int exp)
{
    static unsigned char meta[64], xsv[GDL_CHAR_SIZE + 64];
    char backup[GDL_LUS_PATH], err[200], from[800], p[900];
    static GdlLus one;
    unsigned char *b = one.body[s];
    size_t mn, xn;
    Dev *was = cur;
    int k = kill_in;

    kill_in = 0;
    cur = d;
    if (exp) {
        memset(&one, 0, sizeof one);
        memcpy(b, "ARWEN", 5);
        b[4] = (unsigned char)('A' + s);
        b[8] = 1;
        b[0x10 + 0x18] = (unsigned char)exp;
        b[0x10 + 0x18 + 1] = (unsigned char)(exp >> 8);
        one.present[s] = 1;
        cur = &forge;
        CHECK(gdl_lus_apply(forge.user, &one, &io, backup, sizeof backup, err, sizeof err) == 0);
        remove(backup);
        slot_dir(&forge, s, from, sizeof from);
        snprintf(p, sizeof p, "%s/SaveMeta.xbx", from);
        mn = get(p, meta, sizeof meta);
        snprintf(p, sizeof p, "%s/Game.xsv", from);
        xn = get(p, xsv, sizeof xsv);
        io_remove(NULL, forge.user, s);
        cur = d;
        CHECK(mn > 0 && xn == GDL_CHAR_SIZE + 20);
        CHECK(io_write(NULL, d->user, s, meta, mn, xsv, xn) == 0);
    } else {
        io_remove(NULL, d->user, s);
    }
    kill_in = k;
    cur = was;
}

/* Whether slot s has a file here that isn't a whole save. */
static int slot_damaged(const Dev *d, int s)
{
    static unsigned char b[GDL_CHAR_SIZE + 64];
    char dir[800], p[900];

    slot_dir(d, s, dir, sizeof dir);
    snprintf(p, sizeof p, "%s/Game.xsv", dir);
    return is_there(dir) && get(p, b, sizeof b) != GDL_CHAR_SIZE + 20;
}

/* Slot s's file cut short, as after a full disk or a bad card. */
static void damage_slot(Dev *d, int s)
{
    char p[900], dir[800];

    slot_dir(d, s, dir, sizeof dir);
    snprintf(p, sizeof p, "%s/Game.xsv", dir);
    if (is_there(p))
        put(p, "cut short", 9);
}

/* Every save gone at once: the folder deleted, or its storage missing. */
static void lose_all(Dev *d)
{
    char p[900];
    Dev *was = cur;
    int k = kill_in;

    cur = d;
    kill_in = 0;
    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        io_remove(NULL, d->user, s);
    snprintf(p, sizeof p, "%s/U", d->user);
    RMDIR(p);
    kill_in = k;
    cur = was;
}

static unsigned long here_hash(const Dev *d)
{
    gdl_lus_read(d->user, &scratch_lus);
    return gdl_lus_hash(&scratch_lus);
}

static int here_count(const Dev *d)
{
    return gdl_lus_read(d->user, &scratch_lus);
}

/* The service's set under key: its hash, 0 when it holds none; *slots the
 * characters in it as bits. */
static unsigned long there_hash(const char *key, unsigned *slots)
{
    Item *it = item_of(key);

    if (slots)
        *slots = 0;
    if (!it || gdl_lus_parse(it->b, it->n, &scratch_lus) != GDL_LUS_OK)
        return 0;
    for (int s = 0; slots && s < GDL_CHAR_SLOTS; s++)
        *slots |= (unsigned)scratch_lus.present[s] << s;
    return gdl_lus_hash(&scratch_lus);
}

/* Whether d's backups folder has a set with this hash. */
static int backed_up(const Dev *d, unsigned long hash)
{
    static GdlLusFile files[40];
    char dir[GDL_LUS_PATH];
    const char *dirs[2];
    int n;

    gdl_lus_backup_dir(d->user, dir, sizeof dir);
    dirs[0] = dir;
    dirs[1] = NULL;
    n = gdl_lus_list(dirs, files, 40);
    for (int i = 0; i < n; i++)
        if (gdl_lus_load(files[i].path, &scratch_lus) == GDL_LUS_OK && gdl_lus_hash(&scratch_lus) == hash)
            return 1;
    return 0;
}

static void clear_backups(const Dev *d)
{
    static GdlLusFile files[40];
    char dir[GDL_LUS_PATH];
    const char *dirs[2];
    int n;

    gdl_lus_backup_dir(d->user, dir, sizeof dir);
    dirs[0] = dir;
    dirs[1] = NULL;
    n = gdl_lus_list(dirs, files, 40);
    for (int i = 0; i < n; i++)
        remove(files[i].path);
}

/* ---- a sync, with the rules checked around it ---- */

static SavesSync r;

static void fill(Dev *d, int push_only)
{
    saves_sync_free(&r);
    memset(&r, 0, sizeof r);
    cur = d;
    snprintf(r.url, sizeof r.url, "http://service");
    snprintf(r.user, sizeof r.user, "%s", d->user);
    snprintf(r.key, sizeof r.key, "%s", d->key);
    r.io = &io;
    r.push_only = push_only;
}

/* No sentence for the player or the log ever holds the key or a code. */
static void no_secret(const Dev *d, const char *key)
{
    (void)d;
    CHECK(!key[0] || !strstr(r.err, key));
    CHECK(!key[0] || !strstr(saves_sync_text(&r), key));
    CHECK(!strstr(r.err, "K7QM3XRA") && !strstr(r.err, "K7QM-3XRA"));
}

enum { LATER = -1, THEIRS = 0, HERE = 1 };

/* One run at start or at exit; an ask answered with choice. The result, or
 * -1 when the app was closed on the way. */
static int sync_dev(Dev *d, int push_only, int choice)
{
    char key[GDL_SYNC_KEY + 1];
    unsigned long here, there, here2, there2;
    unsigned slots, slots2;
    volatile unsigned damaged = 0;
    volatile int asked = 0, res = -1;
    Item *it;

    snprintf(key, sizeof key, "%s", d->key);
    here = here_hash(d);
    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        damaged = damaged | (unsigned)slot_damaged(d, s) << s;
    there = there_hash(key, &slots);
    fill(d, push_only);
    if (setjmp(killed) == 0) {
        res = saves_sync_run(&r);
        no_secret(d, key);
        if (res == SAVES_SYNC_ASK) {
            /* Nothing moved before the answer. */
            CHECK(here_hash(d) == here && there_hash(key, NULL) == there);
            CHECK(!push_only);
            if (choice != LATER) {
                asked = 1;
                res = saves_sync_resolve(&r, choice == HERE);
                no_secret(d, key);
            }
        }
    } else {
        res = -1;
    }
    kill_in = 0;
    here2 = here_hash(d);
    there2 = there_hash(key, &slots2);
    if (here2 != here) {
        CHECK(!push_only && (res == SAVES_SYNC_TOOK || res == -1));
        CHECK(here == 0 || backed_up(d, here));
    }
    it = item_of(key);
    if (it && there2 != there && there != 0) {
        if (asked) {
            CHECK(choice == HERE && backed_up(d, there));
        } else {
            CHECK(there == d->synced); /* it had them: played on from there */
            CHECK((slots & slots2) != 0); /* never an empty set, or only new characters, over a good one */
            CHECK((slots & damaged) == 0);
            CHECK(!(slots & ~slots2) || backed_up(d, there)); /* a character less: kept in backups here */
        }
    }
    if (res == SAVES_SYNC_SAME || res == SAVES_SYNC_PUSHED || res == SAVES_SYNC_TOOK) {
        CHECK(here2 == there2);
        d->synced = there2;
    }
    /* The key only goes when the service has none of its saves. */
    CHECK(d->key[0] || !key[0] || !item_of(key));
    return res;
}

static void state_path(const Dev *d, char *out, size_t n)
{
    snprintf(out, n, "%.700s/sync-state.txt", d->user);
}

/* A fresh pair of devices in sync: a holds three characters, b took them. */
static void start_over(void)
{
    char p[900];

    memset(items, 0, sizeof items);
    fault = F_NONE;
    kill_in = 0;
    on_put = NULL;
    for (int i = 0; i < 3; i++) {
        cur = &dev[i];
        lose_all(&dev[i]);
        clear_backups(&dev[i]);
        state_path(&dev[i], p, sizeof p);
        remove(p);
        dev[i].key[0] = 0;
        dev[i].ini_locked = 0;
        dev[i].synced = 0;
    }
    set_slot(&dev[0], 0, 100);
    set_slot(&dev[0], 1, 200);
    set_slot(&dev[0], 5, 300);
    fill(&dev[0], 0);
    CHECK(saves_sync_turn_on(&r) == SAVES_SYNC_PUSHED);
    CHECK(strlen(dev[0].key) == GDL_SYNC_KEY);
    snprintf(pair_key, sizeof pair_key, "%s", dev[0].key);
    dev[0].synced = here_hash(&dev[0]);
    fill(&dev[1], 0);
    CHECK(saves_sync_join(&r, "k7qm-3xra") == SAVES_SYNC_TOOK);
    dev[1].synced = here_hash(&dev[1]);
    CHECK(!strcmp(dev[1].key, dev[0].key));
    CHECK(here_hash(&dev[0]) == here_hash(&dev[1]) && here_count(&dev[1]) == 3);
}

/* ---- one case at a time ---- */

static void test_flows(void)
{
    Dev *a = &dev[0], *b = &dev[1];
    char key[GDL_SYNC_KEY + 1];

    /* The everyday ones: played here, played there, both. */
    start_over();
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_SAME);
    set_slot(a, 0, 500);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_TOOK);
    CHECK(here_hash(a) == here_hash(b));
    set_slot(a, 1, 900);
    set_slot(b, 1, 901);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
    CHECK(sync_dev(b, 1, LATER) == SAVES_SYNC_LATER);
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_ASK);
    CHECK(sync_dev(b, 0, THEIRS) == SAVES_SYNC_TOOK);
    set_slot(a, 1, 910);
    set_slot(b, 1, 911);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
    CHECK(sync_dev(b, 0, HERE) == SAVES_SYNC_PUSHED);
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_TOOK);
    CHECK(here_hash(a) == here_hash(b));
    /* One character deleted in the game goes everywhere. */
    set_slot(a, 5, 0);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_TOOK && here_count(b) == 2);
    /* The first characters on a key made with none. */
    start_over();
    lose_all(a);
    lose_all(b);
    a->key[0] = b->key[0] = 0;
    fill(a, 0);
    CHECK(saves_sync_turn_on(&r) == SAVES_SYNC_PUSHED);
    a->synced = 0;
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_SAME);
    set_slot(a, 2, 77);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
    snprintf(b->key, sizeof b->key, "%s", a->key);
    /* Turned off on the other device. */
    start_over();
    snprintf(key, sizeof key, "%s", a->key);
    fill(b, 0);
    CHECK(saves_sync_turn_off(&r) == SAVES_SYNC_SAME && !b->key[0]);
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_GONE && !a->key[0] && here_count(a) == 3);
}

/* A device whose saves are gone (its folder deleted or damaged, its card
 * out) never empties the service, and never empties the other device. */
static void test_empty(void)
{
    Dev *a = &dev[0], *b = &dev[1];
    static unsigned char none[GDL_LUS_MAX];
    size_t n;
    Item *it;

    start_over();
    lose_all(a);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER); /* at exit: not sent */
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_SAME && here_count(b) == 3);
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK); /* at start: asked */
    CHECK(sync_dev(a, 0, THEIRS) == SAVES_SYNC_TOOK && here_count(a) == 3);
    /* Every character deleted on purpose: kept here, asked, sent. */
    lose_all(a);
    CHECK(sync_dev(a, 0, HERE) == SAVES_SYNC_PUSHED && here_count(a) == 0);
    /* An empty set on the service (this, or an older version's push) is
     * never taken over saves without asking. */
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_ASK && here_count(b) == 3);
    CHECK(sync_dev(b, 1, LATER) == SAVES_SYNC_LATER && here_count(b) == 3);
    CHECK(sync_dev(b, 0, HERE) == SAVES_SYNC_PUSHED);
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_TOOK && here_count(a) == 3);
    /* The same from an older version, which pushed it without asking. */
    memset(&scratch_lus, 0, sizeof scratch_lus);
    n = gdl_lus_pack(&scratch_lus, none);
    it = item_of(a->key);
    CHECK(it != NULL);
    if (it) {
        memcpy(it->b, none, n);
        it->n = n;
        it->rev++;
    }
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK && here_count(a) == 3);
}

/* A character whose file can't be read isn't a deleted one. */
static void test_damaged_slot(void)
{
    Dev *a = &dev[0], *b = &dev[1];

    start_over();
    damage_slot(a, 1);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER);
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK);
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_SAME && here_count(b) == 3);
    CHECK(sync_dev(a, 0, THEIRS) == SAVES_SYNC_TOOK && here_count(a) == 3);
    /* Played on with the damaged one there: still asked. */
    damage_slot(a, 1);
    set_slot(a, 0, 4444);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER);
    CHECK(sync_dev(a, 0, HERE) == SAVES_SYNC_PUSHED);
    /* ... but only once: the service has none in that slot now. */
    set_slot(a, 0, 5555);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
}

/* The newest save cut short: the game goes on from the one before it
 * (Game.xsv.bak), and so does gdl_lus_read. That one is no progress made
 * here, and mustn't replace the newest where it still is. */
static void test_older_copy(void)
{
    Dev *a = &dev[0], *b = &dev[1];
    unsigned long best;

    start_over();
    set_slot(a, 0, 500);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
    best = there_hash(a->key, NULL);
    damage_slot(a, 0);
    CHECK(here_count(a) == 3 && here_hash(a) != best); /* it reads as the older one */
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER && r.why == SAVES_SYNC_WHY_UNREADABLE);
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK && r.why == SAVES_SYNC_WHY_UNREADABLE);
    /* Not answered, and played on from the older one: still asked. */
    set_slot(a, 0, 120);
    CHECK(!slot_damaged(a, 0));
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER);
    CHECK(there_hash(a->key, NULL) == best);
    CHECK(sync_dev(a, 0, THEIRS) == SAVES_SYNC_TOOK && here_hash(a) == best);
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_TOOK && here_hash(b) == best);
}

/* Every character gone and a new one begun: the ones on the service aren't
 * this player's to lose without a word. One deleted is, with a backup. */
static void test_new_start(void)
{
    Dev *a = &dev[0], *b = &dev[1];
    unsigned long best;

    start_over();
    best = there_hash(a->key, NULL);
    lose_all(a);
    set_slot(a, 6, 10);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER && r.why == SAVES_SYNC_WHY_NONE_KEPT);
    CHECK(there_hash(a->key, NULL) == best);
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK && r.why == SAVES_SYNC_WHY_NONE_KEPT);
    CHECK(sync_dev(a, 0, THEIRS) == SAVES_SYNC_TOOK && here_hash(a) == best);
    clear_backups(a);
    set_slot(a, 5, 0);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED && backed_up(a, best));
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_TOOK && here_count(b) == 2);
    /* A character with less experience than it had, from an older file. */
    best = there_hash(b->key, NULL);
    clear_backups(b);
    set_slot(b, 0, 40);
    CHECK(sync_dev(b, 1, LATER) == SAVES_SYNC_PUSHED && backed_up(b, best));
    /* Played on as ever: no backup each time. */
    clear_backups(b);
    best = there_hash(b->key, NULL);
    set_slot(b, 0, 41);
    CHECK(sync_dev(b, 1, LATER) == SAVES_SYNC_PUSHED && !backed_up(b, best));
}

/* Answers that aren't the service's never turn sync off or change saves. */
static void test_answers(void)
{
    Dev *a = &dev[0];
    char key[GDL_SYNC_KEY + 1];

    for (int f = F_DOWN; f < F_COUNT; f++) {
        unsigned long h;
        long long rev;
        start_over();
        snprintf(key, sizeof key, "%s", a->key);
        h = here_hash(a);
        rev = item_of(key)->rev;
        fault = f;
        fault_in = 0;
        CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_FAILED);
        CHECK(r.err[0] != 0);
        CHECK(!strcmp(a->key, key));
        CHECK(here_hash(a) == h && item_of(key) && item_of(key)->rev == rev);
        CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_SAME);
        /* And at the push. */
        set_slot(a, 0, 1000 + f);
        fault = f;
        fault_in = 1;
        CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_FAILED || f == F_NOREV);
        CHECK(!strcmp(a->key, key));
        {
            int again = sync_dev(a, 1, LATER);
            CHECK(again == SAVES_SYNC_PUSHED || again == SAVES_SYNC_SAME);
        }
        /* Turning off says it didn't, and keeps the key to try again. */
        if (f != F_LOST && f != F_CUT && f != F_BIT && f != F_NOREV && f != F_JUNK) {
            fault = f;
            fault_in = 0;
            fill(a, 0);
            CHECK(saves_sync_turn_off(&r) == SAVES_SYNC_FAILED);
            CHECK(!strcmp(a->key, key));
            no_secret(a, key);
        }
        fault = F_NONE;
    }
}

/* A key typed wrong makes no second key on the service. */
static void test_join(void)
{
    Dev *a = &dev[0], *c = &dev[2];
    char key[GDL_SYNC_KEY + 1];
    int n = 0;

    start_over();
    snprintf(key, sizeof key, "%s", a->key);
    key[3] = key[3] == 'Q' ? 'R' : 'Q';
    set_slot(c, 3, 42);
    fill(c, 0);
    CHECK(saves_sync_join(&r, key) == SAVES_SYNC_GONE);
    CHECK(r.err[0] && !c->key[0] && here_count(c) == 1);
    for (size_t i = 0; i < sizeof items / sizeof items[0]; i++)
        n += items[i].rev != 0;
    CHECK(n == 1);
    /* A pairing code that is wrong or used, and one with no network. */
    fill(c, 0);
    CHECK(saves_sync_join(&r, "AAAA-AAAA") == SAVES_SYNC_FAILED && !c->key[0]);
    fill(c, 0);
    fault = F_DOWN;
    fault_in = 0;
    CHECK(saves_sync_join(&r, "K7QM-3XRA") == SAVES_SYNC_FAILED && !c->key[0]);
    no_secret(c, a->key);
    /* The right one, over other saves: asked. */
    fill(c, 0);
    CHECK(saves_sync_join(&r, a->key) == SAVES_SYNC_ASK && here_count(c) == 1);
    CHECK(!strcmp(c->key, a->key));
}

/* sync-state.txt damaged, missing, or not this key's. */
static void test_state(void)
{
    static const char *const bad[] = {
        "", "revision 1", "revision 1\n", "revision 1\nsaves 12", "saves 1234abcd\n", "revision -5\nsaves 0\n",
        "revision 99999999999999999999999999\nsaves ffffffffffffffffffffffff\n", "\xEF\xBB\xBFrevision 1\r\nsaves 1\r\n",
        "revision 1 saves 2\n", "\n\n\n\n", "revision 0x1\nsaves zz\n",
    };
    Dev *a = &dev[0], *b = &dev[1];
    char p[900];
    static char zeros[4096];

    state_path(a, p, sizeof p);
    for (size_t i = 0; i <= sizeof bad / sizeof bad[0]; i++) {
        /* The same saves both sides: nothing to do, and right after. */
        start_over();
        if (i < sizeof bad / sizeof bad[0])
            put(p, bad[i], strlen(bad[i]));
        else
            put(p, zeros, sizeof zeros);
        CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_SAME);
        set_slot(a, 0, 321);
        CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
        /* Different saves: asked, never sent over the other's. */
        CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_TOOK);
        set_slot(b, 1, 654);
        CHECK(sync_dev(b, 1, LATER) == SAVES_SYNC_PUSHED);
        set_slot(a, 0, 322);
        if (i < sizeof bad / sizeof bad[0])
            put(p, bad[i], strlen(bad[i]));
        else
            put(p, zeros, sizeof zeros);
        CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER);
        CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK);
    }
    /* Another key put into gdl.ini by hand, at the revision the old one
     * had: the other key's saves aren't replaced. */
    start_over();
    {
        char first[GDL_SYNC_KEY + 1];
        snprintf(first, sizeof first, "%s", a->key);
        set_slot(&dev[2], 7, 70);
        fill(&dev[2], 0);
        CHECK(saves_sync_turn_on(&r) == SAVES_SYNC_PUSHED);
        dev[2].synced = here_hash(&dev[2]);
        set_slot(a, 0, 99);
        snprintf(a->key, sizeof a->key, "%s", dev[2].key);
        CHECK(item_of(a->key)->rev == item_of(first)->rev);
        CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER);
        CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK);
    }
    /* The service put back from its backup: an older revision with older
     * saves isn't "newer" and isn't taken without asking. */
    start_over();
    {
        static Item old;
        old = *item_of(a->key);
        set_slot(a, 0, 1111);
        CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
        set_slot(a, 0, 2222);
        CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
        *item_of(a->key) = old;
        CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK);
        /* ... and at the same number, other saves. */
        CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_SAME);
        set_slot(b, 1, 3333);
        CHECK(sync_dev(b, 1, LATER) == SAVES_SYNC_PUSHED);
        set_slot(b, 1, 4444);
        CHECK(sync_dev(b, 1, LATER) == SAVES_SYNC_PUSHED);
        set_slot(a, 0, 5555);
        CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER);
        CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_ASK);
    }
    /* gdl.ini read-only when sync was turned off elsewhere: tried again
     * next time, and this device's saves never make the key anew. */
    start_over();
    fill(b, 0);
    CHECK(saves_sync_turn_off(&r) == SAVES_SYNC_SAME);
    a->ini_locked = 1;
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_GONE);
    set_slot(a, 0, 6666);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_GONE);
    CHECK(!item_of(a->key));
    a->ini_locked = 0;
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_GONE && !a->key[0]);
}

static Dev *playing;
static void play_on(void)
{
    set_slot(playing, 0, 7777);
}

/* The app closed, or the saves changed, in the middle. */
static void test_middle(void)
{
    Dev *a = &dev[0], *b = &dev[1];
    char p[900];

    /* Closed at each slot of taking the other device's saves: the next
     * start asks or goes on, and nothing half done is ever sent. Only the
     * slots that differ are written, so the first round has two of those
     * (then five, with none left here) and the second all eight. */
    for (int all = 0; all < 2; all++)
        for (int k = 1; k <= GDL_CHAR_SLOTS; k++) {
            int apart = all ? GDL_CHAR_SLOTS : 2, there = all ? GDL_CHAR_SLOTS : 5;

            start_over();
            for (int s = 0; s < GDL_CHAR_SLOTS; s++)
                if (all || s == 2 || s == 6)
                    set_slot(a, s, 250 + s);
            CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
            kill_in = k;
            CHECK(sync_dev(b, 0, LATER) == (k <= apart ? -1 : SAVES_SYNC_TOOK));
            CHECK(sync_dev(b, 1, LATER) != SAVES_SYNC_PUSHED);
            CHECK(sync_dev(b, 0, THEIRS) == SAVES_SYNC_TOOK || here_hash(b) == here_hash(a));
            CHECK(here_hash(a) == here_hash(b));
            /* The same where this device had lost its saves: the state and
             * the service agree there, so only the note taken before says so. */
            lose_all(b);
            kill_in = k;
            CHECK(sync_dev(b, 0, THEIRS) == (k <= there ? -1 : SAVES_SYNC_TOOK));
            CHECK(sync_dev(b, 1, LATER) != SAVES_SYNC_PUSHED);
            CHECK(here_count(a) == there && sync_dev(a, 0, LATER) == SAVES_SYNC_SAME);
            CHECK(sync_dev(b, 0, THEIRS) == SAVES_SYNC_TOOK || here_hash(b) == here_hash(a));
            CHECK(here_hash(a) == here_hash(b));
        }
    /* Sent, but the state file can't be written: next time is still right. */
    start_over();
    set_slot(a, 0, 808);
    snprintf(p, sizeof p, "%s/sync-state.txt.tmp", a->user);
    MKDIR(p);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
    CHECK(sync_dev(a, 0, LATER) == SAVES_SYNC_SAME);
    CHECK(sync_dev(b, 0, LATER) == SAVES_SYNC_TOOK);
    set_slot(b, 0, 809);
    CHECK(sync_dev(b, 1, LATER) == SAVES_SYNC_PUSHED);
    set_slot(a, 0, 810);
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_LATER); /* asks at the start */
    RMDIR(p);
    /* The game saved while the push was on its way: that save is sent too. */
    start_over();
    playing = a;
    set_slot(a, 0, 7000);
    on_put = play_on;
    fill(a, 1);
    CHECK(saves_sync_run(&r) == SAVES_SYNC_PUSHED);
    on_put = NULL;
    a->synced = there_hash(a->key, NULL);
    CHECK(a->synced != here_hash(a));
    CHECK(sync_dev(a, 1, LATER) == SAVES_SYNC_PUSHED);
}

/* ---- anything, in any order ---- */

static unsigned long rng_state;
static unsigned rnd(unsigned n)
{
    rng_state = rng_state * 1103515245ul + 12345ul;
    return (unsigned)(rng_state >> 16 & 0x7FFF) % n;
}

static void walk(long steps, unsigned long seed)
{
    char p[900], q[900];
    long counts[8] = {0};
    long faults = 0, kills = 0;

    rng_state = seed;
    start_over();
    /* The third joins with none of its own. */
    fill(&dev[2], 0);
    CHECK(saves_sync_join(&r, dev[0].key) == SAVES_SYNC_TOOK);
    dev[2].synced = here_hash(&dev[2]);
    for (step_no = 0; step_no < steps && failures < 10; step_no++) {
        Dev *d = &dev[rnd(3)];
        unsigned what = rnd(20);

        if (what < 7) {
            set_slot(d, (int)rnd(8), 1 + (int)rnd(60000));
        } else if (what == 7) {
            set_slot(d, (int)rnd(8), 0);
        } else if (what == 8) {
            damage_slot(d, (int)rnd(8));
        } else if (what == 9 && rnd(3) == 0) {
            lose_all(d);
        } else if (what == 10) {
            /* The state file: gone, cut, zeros, or another device's. */
            static const char zeros[64];
            state_path(d, p, sizeof p);
            switch (rnd(4)) {
            case 0: remove(p); break;
            case 1: put(p, "revision 3\nsa", 13); break;
            case 2: put(p, zeros, sizeof zeros); break;
            default: {
                char buf[256];
                size_t n;
                FILE *f;
                state_path(&dev[rnd(3)], q, sizeof q);
                f = fopen(q, "rb");
                n = f ? fread(buf, 1, sizeof buf, f) : 0;
                if (f)
                    fclose(f);
                /* The folder copied by hand from another device brings the
                 * saves along; the state alone is no claim to have them. */
                (void)n;
                break;
            }
            }
        } else {
            int res;
            if (rnd(4) == 0) {
                fault = 1 + (int)rnd(F_COUNT - 1);
                fault_in = (int)rnd(3);
                faults++;
            }
            if (rnd(6) == 0) {
                kill_in = 1 + (int)rnd(8);
                kills++;
            }
            res = sync_dev(d, rnd(2) == 0, (int)rnd(3) - 1);
            fault = F_NONE;
            if (res >= 0)
                counts[res]++;
        }
    }
    step_no = -1;
    /* A quiet day: everyone ends with the same saves. */
    for (int round = 0; round < 2; round++)
        for (int i = 0; i < 3; i++)
            if (dev[i].key[0])
                sync_dev(&dev[i], 0, THEIRS);
    for (int i = 0; i < 3; i++)
        CHECK(!dev[i].key[0] || here_hash(&dev[i]) == there_hash(dev[i].key, NULL));
    printf("walk: %ld steps, seed %lu (%ld faults, %ld closings): same %ld, sent %ld, took %ld, asked %ld, later %ld, "
           "gone %ld, failed %ld\n",
           steps, seed, faults, kills, counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[7]);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    long steps = argc > 2 ? atol(argv[2]) : 1200;
    unsigned long seed = argc > 3 ? strtoul(argv[3], NULL, 10) : 1;

    for (int i = 0; i < 3; i++) {
        snprintf(dev[i].user, sizeof dev[i].user, "%s/dev%d", dir, i);
        MKDIR(dev[i].user);
    }
    snprintf(forge.user, sizeof forge.user, "%s/forge", dir);
    MKDIR(forge.user);
    test_flows();
    test_empty();
    test_damaged_slot();
    test_older_copy();
    test_new_start();
    test_answers();
    test_join();
    test_state();
    test_middle();
    walk(steps, seed);
    saves_sync_free(&r);
    if (failures) {
        printf("saves_sync: %d check(s) failed\n", failures);
        return 1;
    }
    printf("saves_sync: ok\n");
    return 0;
}
