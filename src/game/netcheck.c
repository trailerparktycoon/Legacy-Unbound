/* GDL_NETCHECK=<url>: the game's own online features against a test
 * service, then exit (CI's net reach check, tools/scripts/netcheck.py;
 * docs/report.md, "Tests"). Off unless set. Runs before the game needs
 * its disc, with the same calls the start screen's pages make:
 *
 *   http     whether this build has HTTP at all (gdl_http_available)
 *   report   a report of the run files, packed and sent to <url>
 *            (gdl_report_send: the challenge, the proof of work, the POST)
 *   code     an empty .lus uploaded for a one-off code, then downloaded by
 *            that code and compared
 *   key      a new sync key pushed, pulled and compared, a pairing code
 *            made for it and redeemed for the same key, then forgotten
 *   sync     two devices (two folders in the user folder) on one sync key
 *            through launcher/saves_sync.c, as the start screen runs it
 *            when it opens and the game when it exits: A's key reaches B
 *            by a pairing code, saves go both ways, both changed asks, and
 *            each choice keeps the set it replaces in backups first (with
 *            no way to, nothing changes)
 *   update   the release feed checked (gdl_update_fetch) at GDL_UPDATE_URL;
 *            skipped when that isn't set, so the real feed is never asked
 *
 * One line each, "gdl: netcheck: <feature>: ok ..." or "...: FAILED ...",
 * then "gdl: netcheck: PASS" or "FAIL"; the exit code is 0 or 1. The
 * report and the codes go only to <url>, never to the project's service.
 * A build that isn't a release sends version 0.0.0, as the service takes
 * reports from released versions only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdl_report.h"
#include "gdl_run.h"
#include "gdl_savebundle.h"
#include "gdl_sync.h"
#include "gdl_update.h"
#include "saves_sync.h"

#ifdef __SWITCH__
int gdl_nx_sockets(void); /* nx_init.c */
#endif

static int fails;

static void line(const char *what, int ok, const char *fmt, const char *detail)
{
    printf("gdl: netcheck: %s: %s", what, ok ? "ok" : "FAILED");
    if (detail && *detail) {
        printf(" (");
        printf(fmt, detail);
        printf(")");
    }
    printf("\n");
    fflush(stdout);
    if (!ok)
        fails++;
}

static void report(const char *url, const char *version)
{
    static GdlReport r;
    const char *dirs[2];
    unsigned char *b = NULL;
    size_t n = 0;
    char code[64] = "", err[256] = "", msg[400];
    int rc;

    gdl_report_init(&r, version, "netcheck");
    dirs[0] = gdl_run_dir();
    dirs[1] = NULL;
    gdl_report_collect(&r, dirs);
    gdl_report_set_description(&r, "GDL_NETCHECK: a test report");
    if (gdl_report_pack(&r, &b, &n) != 0) {
        line("report", 0, "%s", "it didn't pack");
        gdl_report_free(&r);
        return;
    }
    rc = gdl_report_send(url, b, n, code, sizeof code, NULL, err, sizeof err);
    snprintf(msg, sizeof msg, "%s %s, %d files, %u bytes: %s", r.platform, r.version, gdl_report_count(&r),
             (unsigned)n, rc == GDL_REPORT_SENT ? code : rc == GDL_REPORT_OFF ? "sending is off" : err);
    line("report", rc == GDL_REPORT_SENT, "%s", msg);
    free(b);
    gdl_report_free(&r);
}

static void codes(const char *url)
{
    static GdlLus lus;
    static unsigned char out[GDL_LUS_MAX];
    unsigned char *got = NULL, *theirs = NULL;
    size_t n, gn = 0, tn = 0;
    char code[GDL_SYNC_CODE + 1] = "", key[GDL_SYNC_KEY + 1], key2[GDL_SYNC_KEY + 1] = "", err[256] = "";
    char msg[400];
    long long exp = 0, rev = 0, rev2 = 0;
    int rc;

    memset(&lus, 0, sizeof lus);
    n = gdl_lus_pack(&lus, out);

    /* A one-off code: up, then down by the code. */
    rc = gdl_sync_upload(url, out, n, code, &exp, NULL, err, sizeof err);
    if (rc == GDL_SYNC_OK)
        rc = gdl_sync_download(url, code, &got, &gn, err, sizeof err);
    if (rc == GDL_SYNC_OK && (gn != n || memcmp(got, out, n) != 0)) {
        snprintf(err, sizeof err, "the saves came back different");
        rc = GDL_SYNC_FAILED;
    }
    snprintf(msg, sizeof msg, "%s%s%s", code, code[0] ? ": " : "", rc == GDL_SYNC_OK ? "uploaded and redeemed" : err);
    line("code", rc == GDL_SYNC_OK, "%s", msg);
    free(got);
    got = NULL;

    /* A sync key: push, pull, pair, redeem the pairing, forget. */
    err[0] = 0;
    if (gdl_sync_new_key(key) != 0) {
        line("key", 0, "%s", "no system randomness for a key");
        return;
    }
    rc = gdl_sync_push(url, key, 0, out, n, &rev, &theirs, &tn, err, sizeof err);
    if (rc == GDL_SYNC_OK)
        rc = gdl_sync_pull(url, key, &got, &gn, &rev2, err, sizeof err);
    if (rc == GDL_SYNC_OK && (gn != n || memcmp(got, out, n) != 0 || rev2 != rev)) {
        snprintf(err, sizeof err, "the pull isn't the push (revision %lld, pushed %lld)", rev2, rev);
        rc = GDL_SYNC_FAILED;
    }
    if (rc == GDL_SYNC_OK)
        rc = gdl_sync_pair(url, key, code, &exp, NULL, err, sizeof err);
    if (rc == GDL_SYNC_OK)
        rc = gdl_sync_paired(url, code, key2, err, sizeof err);
    if (rc == GDL_SYNC_OK && strcmp(key, key2) != 0) {
        snprintf(err, sizeof err, "the pairing code gave another key");
        rc = GDL_SYNC_FAILED;
    }
    if (rc == GDL_SYNC_OK)
        rc = gdl_sync_forget(url, key, err, sizeof err);
    snprintf(msg, sizeof msg, "revision %lld: %s", rev,
             rc == GDL_SYNC_OK ? "pushed, pulled, paired and forgotten" : err[0] ? err : "no such key");
    line("key", rc == GDL_SYNC_OK, "%s", msg);
    free(got);
    free(theirs);
}

/* ---- sync: two devices on one key ---- */

const char *gdl_xapi_user_dir(void); /* src/platform/xdk/xapi/file.c */

/* A made-up character in slot (sync_e2e.py's): a name, a class, its
 * experience. */
static void sync_char(GdlLus *b, int slot, const char *name, int cls, int exp)
{
    unsigned char *c = b->body[slot];
    short k = (short)cls;

    memset(c, 0, GDL_CHAR_SIZE);
    memcpy(c, name, strlen(name));
    memcpy(c + 8, &k, 2);
    memcpy(c + 0x10 + cls * 0x18, &exp, 4);
    b->present[slot] = 1;
    b->time[slot] = 1797000000 + slot;
}

static unsigned long sync_hash(const char *user)
{
    static GdlLus b;

    gdl_lus_read(user, &b);
    return gdl_lus_hash(&b);
}

/* Each device's own saves, replaced as an import does. */
static int sync_put(const char *user, const GdlLus *b, char *err, size_t n)
{
    char bk[GDL_LUS_PATH];

    return gdl_lus_apply(user, b, NULL, bk, sizeof bk, err, n);
}

/* A run on device user: push_only at exit, else the start screen's. Its
 * outcome; r holds the rest. */
static int sync_run(SavesSync *r, const char *url, const char *user, const char *key, int push_only)
{
    saves_sync_free(r);
    memset(r, 0, sizeof *r);
    snprintf(r->url, sizeof r->url, "%s", url);
    snprintf(r->user, sizeof r->user, "%s", user);
    snprintf(r->key, sizeof r->key, "%s", key);
    r->push_only = push_only;
    return saves_sync_run(r);
}

/* The backup a run named is in user's backups and holds the saves hashed
 * want. */
static int sync_backed_up(const SavesSync *r, const char *user, unsigned long want)
{
    static GdlLus b;
    char dir[GDL_LUS_PATH];
    size_t n;

    gdl_lus_backup_dir(user, dir, sizeof dir);
    n = strlen(dir);
    return r->backup[0] && strncmp(r->backup, dir, n) == 0 && (r->backup[n] == '/' || r->backup[n] == '\\') &&
           gdl_lus_load(r->backup, &b) == GDL_LUS_OK && gdl_lus_hash(&b) == want;
}

/* No way to write a backup in user: a file where its backups folder goes.
 * on 0 puts the folder back. */
static int sync_block(const char *user, int on)
{
    char dir[GDL_LUS_PATH], moved[GDL_LUS_PATH + 8];
    FILE *f;

    gdl_lus_backup_dir(user, dir, sizeof dir);
    snprintf(moved, sizeof moved, "%s.moved", dir);
    if (!on)
        return remove(dir) == 0 && rename(moved, dir) == 0 ? 0 : -1;
    if (rename(dir, moved) != 0 || !(f = fopen(dir, "w")))
        return -1;
    fclose(f);
    return 0;
}

static void sync2(const char *url)
{
    static GdlLus la, lb, none;
    static SavesSync r;
    char a[GDL_LUS_PATH], b[GDL_LUS_PATH], key[GDL_SYNC_KEY + 1] = "", key2[GDL_SYNC_KEY + 1] = "";
    char code[GDL_SYNC_CODE + 1] = "", err[256] = "", msg[600] = "";
    const char *step = "start";
    GdlSyncState zero = {0, 0};
    long long exp = 0;
    unsigned long h, ha;
    int ok = 0;

    /* The devices' own folders, not the game's: so their writer is the C
     * library's (io NULL), and gdl.ini is left alone (each run is handed
     * the key, as saves_sync_key() hands the start screen gdl.ini's). */
    snprintf(a, sizeof a, "%s/netcheck-sync-a", gdl_xapi_user_dir());
    snprintf(b, sizeof b, "%s/netcheck-sync-b", gdl_xapi_user_dir());
    memset(&la, 0, sizeof la);
    sync_char(&la, 0, "ARWEN", 1, 40000);
    sync_char(&la, 1, "BRUNO", 2, 90000);
#define STEP(name, cond)                                                                                               \
    do {                                                                                                               \
        step = (name);                                                                                                 \
        if (!(cond))                                                                                                   \
            goto done;                                                                                                 \
    } while (0)
    STEP("A's saves", sync_put(a, &la, err, sizeof err) == 0 && gdl_sync_state_save(a, &zero) == 0);
    STEP("B with none", sync_put(b, &none, err, sizeof err) == 0 && gdl_sync_state_save(b, &zero) == 0);

    /* A turns sync on (saves_sync_turn_on: a new key, A's saves pushed under
     * it) and shows a pairing code; B joins with it (saves_sync_join). */
    STEP("a new key", gdl_sync_new_key(key) == 0);
    STEP("A turns sync on", sync_run(&r, url, a, key, 0) == SAVES_SYNC_PUSHED);
    STEP("a pairing code", gdl_sync_pair(url, key, code, &exp, NULL, err, sizeof err) == GDL_SYNC_OK);
    STEP("B joins with it", gdl_sync_paired(url, code, key2, err, sizeof err) == GDL_SYNC_OK && !strcmp(key, key2));
    STEP("the code twice", gdl_sync_paired(url, code, key2, err, sizeof err) == GDL_SYNC_NONE);
    err[0] = 0;
    h = sync_hash(b);
    STEP("B takes A's", sync_run(&r, url, b, key, 0) == SAVES_SYNC_TOOK && sync_backed_up(&r, b, h) &&
                            sync_hash(b) == sync_hash(a));

    /* Only A changed: A's exit pushes, B's start takes. */
    sync_char(&la, 5, "ELFIE", 6, 5);
    STEP("A changes", sync_put(a, &la, err, sizeof err) == 0);
    STEP("A's exit", sync_run(&r, url, a, key, 1) == SAVES_SYNC_PUSHED);
    h = sync_hash(b);
    STEP("B's start", sync_run(&r, url, b, key, 0) == SAVES_SYNC_TOOK && sync_backed_up(&r, b, h) &&
                          sync_hash(b) == sync_hash(a));
    STEP("B's start again", sync_run(&r, url, b, key, 0) == SAVES_SYNC_SAME);
    /* ... and only B: B's exit pushes, A's start takes. */
    memset(&lb, 0, sizeof lb);
    gdl_lus_read(b, &lb);
    sync_char(&lb, 3, "DUNK", 3, 7);
    STEP("B changes", sync_put(b, &lb, err, sizeof err) == 0);
    STEP("B's exit", sync_run(&r, url, b, key, 1) == SAVES_SYNC_PUSHED);
    h = sync_hash(a);
    STEP("A's start", sync_run(&r, url, a, key, 0) == SAVES_SYNC_TOOK && sync_backed_up(&r, a, h) &&
                          sync_hash(a) == sync_hash(b));

    /* Both changed: B's exit waits (the server's is newer), B's start
     * asks; B takes the server's. */
    gdl_lus_read(a, &la);
    sync_char(&la, 0, "ARWEN", 1, 99999);
    sync_char(&lb, 4, "FINN", 5, 6789);
    STEP("both change", sync_put(a, &la, err, sizeof err) == 0 && sync_put(b, &lb, err, sizeof err) == 0);
    STEP("A's exit", sync_run(&r, url, a, key, 1) == SAVES_SYNC_PUSHED);
    STEP("B's exit waits", sync_run(&r, url, b, key, 1) == SAVES_SYNC_LATER);
    STEP("B's start asks", sync_run(&r, url, b, key, 0) == SAVES_SYNC_ASK);
    h = sync_hash(b);
    STEP("no backup: B's kept", sync_block(b, 1) == 0 && saves_sync_resolve(&r, 0) == SAVES_SYNC_FAILED &&
                                    sync_block(b, 0) == 0 && sync_hash(b) == h);
    STEP("B takes the server's", sync_run(&r, url, b, key, 0) == SAVES_SYNC_ASK &&
                                     saves_sync_resolve(&r, 0) == SAVES_SYNC_TOOK && sync_backed_up(&r, b, h) &&
                                     sync_hash(b) == sync_hash(a));

    /* Both again; this time B keeps its own, the server's set to B's
     * backups first, and A's start takes B's. */
    gdl_lus_read(a, &la);
    gdl_lus_read(b, &lb);
    sync_char(&la, 1, "BRUNO", 2, 12345);
    sync_char(&lb, 6, "GWEN", 7, 4321);
    STEP("both change again", sync_put(a, &la, err, sizeof err) == 0 && sync_put(b, &lb, err, sizeof err) == 0);
    STEP("A's exit", sync_run(&r, url, a, key, 1) == SAVES_SYNC_PUSHED);
    ha = sync_hash(a);
    STEP("B's start asks", sync_run(&r, url, b, key, 0) == SAVES_SYNC_ASK);
    STEP("no backup: nothing pushed", sync_block(b, 1) == 0 && saves_sync_resolve(&r, 1) == SAVES_SYNC_FAILED &&
                                          sync_block(b, 0) == 0 &&
                                          sync_run(&r, url, a, key, 0) == SAVES_SYNC_SAME);
    STEP("B keeps its own", sync_run(&r, url, b, key, 0) == SAVES_SYNC_ASK &&
                                saves_sync_resolve(&r, 1) == SAVES_SYNC_PUSHED && sync_backed_up(&r, b, ha));
    STEP("A's start takes B's", sync_run(&r, url, a, key, 0) == SAVES_SYNC_TOOK && sync_backed_up(&r, a, ha) &&
                                    sync_hash(a) == sync_hash(b));
#undef STEP
    ok = 1;
    snprintf(msg, sizeof msg, "revision %lld: paired, both ways, both changed, each choice backed up first", r.rev);
done:
    if (!ok)
        snprintf(msg, sizeof msg, "%s: %s%s%s", step, r.err[0] ? r.err : saves_sync_text(&r), err[0] ? "; " : "",
                 err);
    if (key[0])
        gdl_sync_forget(url, key, err, sizeof err);
    saves_sync_free(&r);
    line("sync", ok, "%s", msg);
}

static void update(void)
{
    static GdlRelease rel;
    const char *feed = getenv("GDL_UPDATE_URL");
    char err[256] = "", msg[400];
    int newer = 0;

    if (!feed || !*feed) {
        printf("gdl: netcheck: update: skipped (no GDL_UPDATE_URL)\n");
        return;
    }
    if (gdl_update_fetch(gdl_update_url(feed), NULL, &rel, &newer, err, (int)sizeof err) != 0) {
        line("update", 0, "%s", err);
        return;
    }
    snprintf(msg, sizeof msg, "the feed has v%s, %s than v%s", rel.version, newer ? "newer" : "not newer",
             gdl_update_current());
    line("update", 1, "%s", msg);
}

int gdl_netcheck_run(const char *url)
{
    const char *v = gdl_update_current();
    const char *version = gdl_version_is_release(v) ? v : "0.0.0";

    printf("gdl: netcheck: against %s, version %s, platform %s\n", url, version, gdl_report_platform());
#ifdef __SWITCH__
    if (gdl_nx_sockets() != 0)
        printf("gdl: netcheck: the Switch's sockets didn't start\n");
#endif
    line("http", gdl_http_available(), "%s", gdl_http_available() ? "" : "this build has no HTTP");
    if (gdl_http_available()) {
        report(url, version);
        codes(url);
        sync2(url);
        update();
    }
    gdl_http_cleanup();
    printf("gdl: netcheck: %s\n", fails ? "FAIL" : "PASS");
    fflush(stdout);
    return fails ? 1 : 0;
}
