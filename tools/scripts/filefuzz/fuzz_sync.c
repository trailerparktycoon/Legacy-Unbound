/* Cross-save's client (launcher/saves_sync.c, src/report/sync_net.c): any
 * sync-state.txt, any key in gdl.ini, anything typed as a code, and any
 * answer from the network - status, revision and body, a .lus with its
 * check put right among them.
 *
 * Whatever comes back: the saves here only change when the step says so,
 * and then a backup holds the old ones; what is sent is this device's saves
 * whole; no saves, or fewer because one can't be read, are never sent over
 * the service's without asking; the key is only forgotten on the service's
 * own word; and no message has the key in it.
 *
 * An input: a byte for the step, one for the device's saves (saves_are) and
 * what it last synced (state_is), a string for the state file, one for the
 * key, one for what is typed, then the answers, each a status, a header
 * string, two bytes of length, a byte of flags and the body. A string is a
 * length byte and its text.
 *
 * SOURCES: launcher/saves_sync.c src/report/sync_net.c src/platform/xdk/xapi/savebundle.c src/platform/xdk/xapi/charrec.c
 * FLAGS: -Ilauncher
 * LIBS: -lm
 */
#include "filefuzz.h"
#include "gdl_platform.h"
#include "gdl_report.h"
#include "gdl_update.h"
#include "saves_sync.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MUST(c)                                                                                                        \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            fprintf(stderr, "%s:%d: not so: %s\n", __FILE__, __LINE__, #c);                                            \
            abort();                                                                                                   \
        }                                                                                                              \
    } while (0)
#define KEY "8D2KXQ7MNP4RT0VW3YZ6"

enum { RUN, RUN_AT_EXIT, JOIN, TURN_ON, TURN_OFF, CODES, STEPS };

static const uint8_t *in;
static size_t left;
static char user[300], ini_key[300];
static GdlLus full, half, older, none, theirs; /* the device's saves; what the service last answered */
static int sent_whole, told_gone, echoed;  /* what this input's answers did */
static int step, asked;
static const GdlLus *here;

static unsigned byte(void)
{
    return left ? (left--, *in++) : 0;
}

static size_t string(char *out, size_t n)
{
    size_t k = byte(), got = k < left ? k : left, keep = got < n ? got : n - 1;

    memcpy(out, in, keep);
    out[keep] = 0;
    in += got;
    left -= got;
    return keep;
}

const char *gdl_setting(const char *env)
{
    return !strcmp(env, "GDL_SYNC_KEY") ? ini_key : NULL;
}

int gdl_setting_save(const char *env, const char *value)
{
    char k[GDL_SYNC_KEY + 1];

    MUST(!strcmp(env, "GDL_SYNC_KEY") && value);
    MUST(!*value || gdl_sync_norm(value, GDL_SYNC_KEY, k));
    if (!*value && step != TURN_OFF)
        MUST(told_gone);
    snprintf(ini_key, sizeof ini_key, "%s", value);
    return 0;
}

const char *gdl_report_url(const char *setting)
{
    (void)setting;
    return "https://service.test";
}

int gdl_report_pow_solve(const char *challenge, int bits, uint64_t *nonce, volatile int *cancel)
{
    MUST(strlen(challenge) < 80 && bits >= 0 && bits <= 32);
    (void)cancel;
    *nonce = ~0ull;
    return 0;
}

int gdl_http_available(void) { return 1; }

/* What may never go over the service's set without asking: no saves, saves
 * with none of its characters, or with one that can't be read here. */
static void wrong_to_send(const GdlLus *sent)
{
    int n = 0, kept = 0;

    for (int i = 0; i < GDL_CHAR_SLOTS; i++) {
        char a[9], b[9];
        if (!theirs.present[i])
            continue;
        n++;
        MUST(i != 2 || (here != &half && here != &older));
        gdl_char_name(theirs.body[i], a);
        gdl_char_name(sent->body[i], b);
        kept += sent->present[i] && !strcmp(a, b);
    }
    MUST(!n || kept);
}

static uint32_t fnv(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    while (n--)
        h = (h ^ *p++) * 16777619u;
    return h;
}

/* The next answer of the input: 0, or -1 for none. */
static int next_answer(int *status, char *header, size_t hn, char **body, size_t *len)
{
    static const int statuses[] = {200, 200, 200, 409, 404, 404, 204, 503, 500, 302, 400, 413, 429, 0, -1, 99999};
    unsigned s, flags;
    size_t bn;
    char *b;

    header[0] = 0;
    if (!left || (s = byte()) == 255)
        return -1;
    *status = statuses[s % (sizeof statuses / sizeof statuses[0])];
    string(header, hn);
    bn = byte();
    bn |= (size_t)byte() << 8;
    flags = byte();
    bn = bn < left ? bn : left;
    MUST((b = (char *)malloc(bn + 1)) != NULL);
    memcpy(b, in, bn);
    b[bn] = 0;
    in += bn;
    left -= bn;
    if (flags & 1 && bn >= 16) { /* the check put right */
        uint32_t h = fnv((uint8_t *)b + 16, bn - 16);
        for (int i = 0; i < 4; i++)
            b[8 + i] = (char)(h >> (8 * i));
    }
    *body = b;
    *len = bn;
    return 0;
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    char header[256];

    MUST(++asked < 100);
    MUST(strstr(url, "/v1/") && (!data || n <= GDL_LUS_MAX));
    if (!strcmp(method, "PUT")) {
        static GdlLus sent;
        const char *m = strstr(headers, "If-Match: ");
        MUST(m && strtoll(m + 10, NULL, 10) >= 0);
        MUST(gdl_lus_parse((const unsigned char *)data, n, &sent) == GDL_LUS_OK);
        MUST(gdl_lus_hash(&sent) == gdl_lus_hash(here));
        if (step == RUN || step == RUN_AT_EXIT || step == JOIN)
            wrong_to_send(&sent);
        sent_whole = 1;
    }
    *body = NULL;
    *len = 0;
    if (header_n)
        header_out[0] = 0;
    if (next_answer(status, header, sizeof header, body, len) != 0) {
        snprintf(err, (size_t)errsz, "%s: Couldn't connect to server", url);
        return -1;
    }
    MUST(*len <= max);
    if (want_header && header_n)
        snprintf(header_out, header_n, "%s", header);
    if (*status == 404 && (strstr(*body, "no saves for") || strstr(*body, "no pairing for")))
        told_gone = 1;
    if (strstr(*body, KEY))
        echoed = 1;
    if (*status == 200 && !strcmp(method, "GET") && strstr(url, "/v1/key/") &&
        gdl_lus_parse((unsigned char *)*body, *len, &theirs) != GDL_LUS_OK)
        theirs = none;
    err[0] = 0;
    return 0;
}

/* ---- the device ---- */

static void remove_in(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char p[700];

    while (d && (e = readdir(d)) != NULL)
        if (e->d_name[0] != '.') {
            snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
            unlink(p);
        }
    if (d)
        closedir(d);
}

static void path_in(char *out, size_t n, const char *name)
{
    snprintf(out, n, "%s/%s", user, name);
}

/* Made-up characters. */
static void make_full(void)
{
    memset(&full, 0, sizeof full);
    for (int s = 0; s < 3; s++) {
        full.present[s] = 1;
        full.time[s] = 1700000000 + s;
        memcpy(full.body[s], "ARWEN", 5);
        full.body[s][4] = (unsigned char)('A' + s);
        full.body[s][8] = 1;
        full.body[s][0x28] = (unsigned char)(10 + s);
    }
}

static void set_up(void)
{
    struct stat st;

    snprintf(user, sizeof user, "%s/filefuzz-sync-XXXXXX",
             stat("/dev/shm", &st) == 0 ? "/dev/shm" : getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
    MUST(mkdtemp(user) != NULL);
    make_full();
}

static void put_text(const char *name, const void *d, size_t n)
{
    char p[700];
    FILE *f;

    path_in(p, sizeof p, name);
    MUST((f = fopen(p, "wb")) != NULL && fwrite(d, 1, n, f) == n);
    MUST(fclose(f) == 0);
}

/* The device's saves: 0 none, 1 three, 2 three with the last one's files
 * cut short, 3 the same with the save before it still whole beside it. */
static void saves_are(int what)
{
    static int now = -1;
    static GdlLus seen;
    char err[300], backup[GDL_LUS_PATH];

    here = what == 0 ? &none : what == 1 ? &full : what == 2 ? &half : &older;
    if (now == what && (gdl_lus_read(user, &seen), gdl_lus_hash(&seen) == gdl_lus_hash(here)))
        return;
    now = what;
    if (what == 3) { /* the game keeps the one before as Game.xsv.bak */
        older = full;
        older.body[2][0x28] = 3;
        MUST(gdl_lus_apply(user, &older, NULL, backup, sizeof backup, err, sizeof err) == 0);
    }
    MUST(gdl_lus_apply(user, what ? &full : &none, NULL, backup, sizeof backup, err, sizeof err) == 0);
    if (what >= 2)
        put_text("U/000000000032/Game.xsv", "cut short", 9);
    if (what == 2) {
        put_text("U/000000000032/Game.xsv.bak", "", 0);
        half = full;
        half.present[2] = 0;
        half.time[2] = 0;
        memset(half.body[2], 0, sizeof half.body[2]);
    }
    gdl_lus_read(user, &seen);
    MUST(gdl_lus_hash(&seen) == gdl_lus_hash(here));
}

static void state_file(const char *text, size_t n)
{
    GdlSyncState a, b;

    put_text("sync-state.txt", text, n);
    gdl_sync_state_load(user, &a);
    MUST(a.rev >= 0 && a.hash <= 0xFFFFFFFFul && a.key <= 0xFFFFFFFFul && (a.rev || (!a.hash && !a.key)));
    if (a.rev) {
        MUST(gdl_sync_state_save(user, &a) == 0);
        gdl_sync_state_load(user, &b);
        MUST(a.rev == b.rev && a.hash == b.hash && a.key == b.key);
    }
}

/* What the device last synced: 0 the input's own text, 1 what the service
 * has now, 2 the device's own saves at the service's revision before. No
 * input would come upon those hashes. */
static void state_is(int what)
{
    const uint8_t *at = in;
    size_t was = left, n = 0;
    static GdlLus next;
    char header[256], *b = NULL;
    GdlSyncState st = {0, 0, 0};
    int status;

    if (what == 0 || next_answer(&status, header, sizeof header, &b, &n) != 0)
        return;
    in = at;
    left = was;
    st.rev = strtoll(header, NULL, 10);
    if (st.rev > 1 && gdl_lus_parse((unsigned char *)b, n, &next) == GDL_LUS_OK) {
        st.rev -= what == 2;
        st.hash = gdl_lus_hash(what == 2 ? here : &next);
        MUST(gdl_sync_state_save(user, &st) == 0);
    }
    free(b);
}

/* The key is in no message. */
static void hush(const SavesSync *r)
{
    const char *t = saves_sync_text(r);

    MUST(t && *t && strlen(t) < 420 && memchr(r->err, 0, sizeof r->err));
    MUST(echoed || (!strstr(r->err, KEY) && !strstr(t, KEY)));
}

static void check(const SavesSync *r, unsigned long before)
{
    static GdlLus now, kept;
    unsigned long after;

    gdl_lus_read(user, &now);
    after = gdl_lus_hash(&now);
    hush(r);
    if (r->result != SAVES_SYNC_TOOK) {
        MUST(after == before);
        return;
    }
    MUST(after == gdl_lus_hash(r->theirs));
    if (before) {
        MUST(r->backup[0] && gdl_lus_load(r->backup, &kept) == GDL_LUS_OK);
        MUST(gdl_lus_hash(&kept) == before);
    }
}

/* Upload, download, pairing: the pieces the Saves pages call themselves. */
static void codes(const char *typed)
{
    char code[GDL_SYNC_CODE + 1], key[GDL_SYNC_KEY + 1], shown[40], err[400];
    unsigned char *lus = NULL;
    size_t n = 0;
    long long expires = 0;
    int r;

    r = gdl_sync_upload("https://service.test/", "LUSV", 4, code, &expires, NULL, err, sizeof err);
    MUST(r != GDL_SYNC_OK || strlen(code) == GDL_SYNC_CODE);
    gdl_sync_shown(code, shown, sizeof shown);
    MUST(r != GDL_SYNC_OK || strlen(shown) == 9);
    r = gdl_sync_download("https://service.test", typed, &lus, &n, err, sizeof err);
    MUST(r == GDL_SYNC_OK || err[0]);
    free(lus);
    r = gdl_sync_delete("https://service.test", typed, err, sizeof err);
    MUST(r == GDL_SYNC_OK || err[0]);
    r = gdl_sync_pair("https://service.test", KEY, code, &expires, NULL, err, sizeof err);
    MUST(r != GDL_SYNC_OK || strlen(code) == GDL_SYNC_CODE);
    MUST(echoed || !strstr(err, KEY));
    r = gdl_sync_paired("https://service.test", typed, key, err, sizeof err);
    MUST(strlen(key) == (r == GDL_SYNC_OK ? GDL_SYNC_KEY : 0));
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t size)
{
    SavesSync r;
    char text[256], typed[256], dir[400];
    unsigned long before;
    unsigned saves;
    size_t n;

    if (!user[0])
        set_up();
    in = d;
    left = size;
    step = (int)(byte() % STEPS);
    saves = byte();
    saves_are((int)(saves % 4));
    before = gdl_lus_hash(here);
    theirs = none;
    asked = sent_whole = told_gone = echoed = 0;
    n = string(text, sizeof text);
    state_file(text, n);
    if (!string(ini_key, sizeof ini_key))
        snprintf(ini_key, sizeof ini_key, "%s", KEY);
    string(typed, sizeof typed);
    state_is((int)(saves / 4 % 3));
    if (step == CODES) {
        codes(typed);
        return 0;
    }
    memset(&r, 0, sizeof r);
    snprintf(r.url, sizeof r.url, "https://service.test/");
    snprintf(r.user, sizeof r.user, "%s", user);
    snprintf(r.key, sizeof r.key, "%s", saves_sync_key());
    r.push_only = step == RUN_AT_EXIT;
    switch (step) {
    case JOIN: saves_sync_join(&r, typed); break;
    case TURN_ON: saves_sync_turn_on(&r); break;
    case TURN_OFF: saves_sync_turn_off(&r); break;
    default: saves_sync_run(&r); break;
    }
    MUST(r.result != SAVES_SYNC_PUSHED || sent_whole);
    MUST(step != RUN_AT_EXIT || (r.result != SAVES_SYNC_TOOK && r.result != SAVES_SYNC_ASK));
    MUST(r.result != SAVES_SYNC_GONE || told_gone);
    check(&r, before);
    if (r.result == SAVES_SYNC_ASK) { /* the player's pick */
        int keep = saves >> 7;
        MUST(r.here && r.theirs && r.their_rev > 0);
        step = STEPS;
        saves_sync_resolve(&r, keep);
        MUST(!keep || r.result != SAVES_SYNC_TOOK);
        MUST(r.result != SAVES_SYNC_PUSHED || r.backup[0]);
        check(&r, before);
    }
    saves_sync_free(&r);
    snprintf(dir, sizeof dir, "%s/backups", user);
    if (asked)
        remove_in(dir);
    return 0;
}

/* ---- seeds ---- */

static uint8_t *seed_p;
static size_t seed_n, seed_max;

static void add(const void *p, size_t n)
{
    if (seed_n + n <= seed_max)
        memcpy(seed_p + seed_n, p, n);
    seed_n += n;
}

static void add_byte(unsigned v)
{
    uint8_t b = (uint8_t)v;
    add(&b, 1);
}

static void add_string(const char *s)
{
    add_byte((unsigned)strlen(s));
    add(s, strlen(s));
}

static void add_answer(unsigned status, const char *header, const void *body, size_t n, unsigned flags)
{
    add_byte(status);
    add_string(header);
    add_byte((unsigned)(n & 255));
    add_byte((unsigned)(n >> 8));
    add_byte(flags);
    add(body, n);
}

static void add_json(unsigned status, const char *s)
{
    add_answer(status, "", s, strlen(s), 0);
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    static const struct {
        unsigned step, saves, characters; /* the service's set: how many, + 10 the device's own, + 20 more played */
        const char *state, *typed;
    } s[] = {
        {RUN, 1, 2, "revision 3\nsaves 00000001\n", ""}, /* both changed */
        {RUN, 0x81, 1, "", ""},
        {RUN, 0, 3, "", ""},                       /* a new device: it takes them */
        {RUN, 0, 2, "revision 6\nsaves 1234abcd\n", ""}, /* its saves are gone */
        {RUN, 2, 3, "revision 7\nsaves 1234abcd\nkey 00000001\n", ""},
        {RUN_AT_EXIT, 1, 0, "revision 7\nsaves 00000000\n", ""},
        {JOIN, 0, 2, "", "8D2KX-Q7MNP-4RT0V-W3YZ6"},
        {JOIN, 1, 0, "", KEY},
        {TURN_OFF, 1, 1, "revision 9223372036854775807\nsaves ffffffff\n", ""},
        {RUN_AT_EXIT, 3 + 4, 23, "", ""}, /* only this device changed: by an older copy, ... */
        {RUN, 2 + 4, 13, "", ""},         /* a file that can't be read, */
        {RUN_AT_EXIT, 1 + 4, 23, "", ""}, /* less experience, */
        {RUN_AT_EXIT, 1 + 4, 12, "", ""}, /* a character more, */
        {RUN, 1 + 4, 14, "", ""},         /* one less */
        {RUN_AT_EXIT, 1 + 4, 2, "", ""},  /* and others altogether */
        {RUN, 1 + 4, 13, "", ""},         /* neither */
        {RUN, 1, 13, "", ""},             /* the same, not known yet */
        {RUN, 1 + 8, 23, "", ""},         /* only the service's */
        {RUN_AT_EXIT, 1 + 8, 23, "", ""},
        {RUN, 1 + 4, 0, "", ""},
    };
    static uint8_t lus[GDL_LUS_MAX];
    GdlLus *set;
    size_t n;

    seed_p = out;
    seed_max = max;
    seed_n = 0;
    if (i < sizeof s / sizeof s[0]) {
        set = (GdlLus *)calloc(1, sizeof *set);
        if (!set)
            return 0;
        make_full();
        for (unsigned c = 0; c < s[i].characters % 10; c++) {
            set->present[c] = 1;
            if (s[i].characters >= 10 && c < 3) {
                memcpy(set->body[c], full.body[c], GDL_CHAR_SIZE);
                set->body[c][0x29] = s[i].characters >= 20;
                continue;
            }
            memcpy(set->body[c], "BORIN", 5);
            set->body[c][8] = (unsigned char)(c + 2);
            set->body[c][0x28] = 40;
        }
        n = gdl_lus_pack(set, lus);
        free(set);
        add_byte(s[i].step);
        add_byte(s[i].saves);
        add_string(s[i].state);
        add_string("");
        add_string(s[i].typed);
        if (s[i].step == TURN_OFF) {
            add_byte(6), add_string(""), add_byte(0), add_byte(0), add_byte(0);
        } else {
            add_answer(0, "7", lus, n, 1);
            add_json(0, "{\"revision\":8}");
        }
    } else if (i == sizeof s / sizeof s[0]) { /* every piece, by pairing code */
        add_byte(CODES), add_byte(1), add_string(""), add_string(""), add_string("K7QM-3XRA");
        add_json(0, "{\"challenge\":\"00ff\",\"bits\":18}");
        add_json(0, "{\"code\":\"K7QM3XRA\",\"expires\":1700000000}");
        add_json(4, "{\"error\":\"no saves for that code: it lasts 3 days\"}");
        add_json(6, "");
        add_json(0, "{\"challenge\":\"00ff\",\"bits\":1}");
        add_json(0, "{\"code\": \"K7QM-3XRA\", \"expires\": -1}");
        add_json(0, "{\"key\":\"" KEY "\"}");
    } else if (i == sizeof s / sizeof s[0] + 1) { /* turned on, then the key's saves gone */
        add_byte(TURN_ON), add_byte(1), add_string(""), add_string(""), add_string("");
        add_json(0, "{\"revision\":1}");
    } else if (i == sizeof s / sizeof s[0] + 2) {
        add_byte(RUN), add_byte(1), add_string("revision 2\nsaves 00000001\n"), add_string(""), add_string("");
        add_json(4, "{\"error\":\"no saves for that sync key\"}");
    } else if (i == sizeof s / sizeof s[0] + 3) { /* a sign-in page */
        add_byte(RUN), add_byte(1), add_string("revision 2\n"), add_string("8d2kx q7mnp 4rt0v w3yz6"), add_string("");
        add_json(0, "<!DOCTYPE html><html><body>Sign in to the Wi-Fi</body></html>");
    } else if (i == sizeof s / sizeof s[0] + 4) { /* a push another device was faster than */
        add_byte(RUN), add_byte(1), add_string(""), add_string(""), add_string("");
        add_json(4, "{\"error\":\"no saves for that sync key\"}");
        n = gdl_lus_pack(&none, lus);
        add_answer(3, "4", lus, n, 1);
    } else {
        return 0;
    }
    return seed_n <= max ? seed_n : 0;
}
