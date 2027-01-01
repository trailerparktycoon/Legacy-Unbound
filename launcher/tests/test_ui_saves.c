/* The Saves pages (ui_saves.c, docs/cross-save.md), used as a player does:
 * buttons, keys and clicks on made-up devices, each a user folder of its
 * own. Export, import and restore: they ask before saves are replaced, Back
 * leaves every save as it was, and yes keeps the old ones in a backup first
 * and says where. The one-off code, sync, pairing and the question when two
 * devices disagree go through the real requests (saves_sync.c, sync_net.c).
 *
 * Stand-ins: the online service is a small one in memory (every gdl_http_*
 * call); gdl.ini is a sync key per device (gdl_setting); a request's thread
 * runs in place, at once or when the test says (th.hold); Export's drive can
 * be full (drive_full). The pages draw through noted_text and the like, which
 * keep the words and where they are, so the checks read a page as a player
 * does and a click goes to its words. */
#include "lc_test.h"

#include "gdl_disc_pick.h"
#include "gdl_platform.h"
#include "gdl_update.h"
#include "ui_font.h"
#include "ui_saves.h"

#include <SDL.h>
#include <time.h>
#ifdef _WIN32
#include <sys/utime.h>
#else
#include <utime.h>
#endif

/* ---- a request's thread, in place ---- */

static struct {
    int(SDLCALL *fn)(void *);
    void *arg;
    int hold; /* a request waits for finish_request, or for the page to wait for it */
    int fail; /* no thread can be made */
    int open; /* made, and not waited for yet */
    int ran;
} th;

static void finish_request(void)
{
    if (th.open && !th.ran) {
        th.ran = 1;
        th.fn(th.arg);
    }
}

static SDL_Thread *test_thread(int(SDLCALL *fn)(void *), const char *name, void *arg)
{
    (void)name;
    CHECK(!th.open); /* one request at a time */
    if (th.fail)
        return NULL;
    th.fn = fn;
    th.arg = arg;
    th.ran = 0;
    th.open = 1;
    if (!th.hold)
        finish_request();
    return (SDL_Thread *)&th;
}

static void test_wait(SDL_Thread *t, int *status)
{
    (void)status;
    CHECK(t == (SDL_Thread *)&th && th.open);
    finish_request();
    th.open = 0;
}

/* ---- what the page drew, and where ---- */

typedef struct Spot {
    char words[120];
    float x;      /* where the words start */
    float mid, y; /* the middle of them */
    uint32_t col;
} Spot;
static Spot spots[160];
static int nspots;
static char said[16 * 1024]; /* all the page's words in order, a space between two */
static struct {
    float x, y, w, h;
} boxes[80];
static int nboxes;

static void note(const char *words, float x, float mid, float y, uint32_t col)
{
    size_t n = strlen(said);

    if (!*words)
        return;
    snprintf(said + n, sizeof said - n, "%s%s", n ? " " : "", words);
    CHECK(nspots < (int)(sizeof spots / sizeof spots[0]));
    if (nspots < (int)(sizeof spots / sizeof spots[0])) {
        snprintf(spots[nspots].words, sizeof spots[nspots].words, "%s", words);
        spots[nspots].x = x;
        spots[nspots].mid = mid;
        spots[nspots].y = y;
        spots[nspots++].col = col;
    }
}

static float noted_text(UiCanvas *c, int face, float size, float x, float y, uint32_t col, const char *words)
{
    float end = ui_text(c, face, size, x, y, col, words);

    note(words, x, (x + end) / 2, y - size / 3, col);
    return end;
}

static float noted_text_tracked(UiCanvas *c, int face, float size, float track, float x, float y, uint32_t col,
                                const char *words)
{
    float end = ui_text_tracked(c, face, size, track, x, y, col, words);

    note(words, x, (x + end) / 2, y - size / 3, col);
    return end;
}

static float noted_text_wrap(UiCanvas *c, int face, float size, float x, float y, float w, float lh,
                             uint32_t col, const char *words)
{
    note(words, x, x + w / 2, y, col);
    return ui_text_wrap(c, face, size, x, y, w, lh, col, words);
}

static void noted_center_text(UiCanvas *c, int face, float size, float x, float y, float w, float h,
                              uint32_t col, const char *words)
{
    ui_center_text(c, face, size, x, y, w, h, col, words);
    note(words, x, x + w / 2, y + h / 2, col);
}

static void noted_round_rect(UiCanvas *c, float x, float y, float w, float h, float r, uint32_t col)
{
    ui_round_rect(c, x, y, w, h, r, col);
    CHECK(nboxes < (int)(sizeof boxes / sizeof boxes[0]));
    if (nboxes < (int)(sizeof boxes / sizeof boxes[0])) {
        boxes[nboxes].x = x;
        boxes[nboxes].y = y;
        boxes[nboxes].w = w;
        boxes[nboxes++].h = h;
    }
}

/* Export with no room left on the drive. */
static int drive_full;

static int export_file(const char *user, const char *dir, const char *prefix, char *path, size_t n)
{
    return drive_full ? -1 : gdl_lus_write_saves(user, dir, prefix, path, n);
}

#undef SDL_CreateThread
#undef SDL_WaitThread
#define SDL_CreateThread(fn, name, arg) test_thread(fn, name, arg)
#define SDL_WaitThread(t, status) test_wait(t, status)
#define ui_text noted_text
#define ui_text_tracked noted_text_tracked
#define ui_text_wrap noted_text_wrap
#define ui_center_text noted_center_text
#define ui_round_rect noted_round_rect
#define gdl_lus_write_saves export_file
#include "../ui_saves.c"

/* disc_pick.c's, for a ui_saves.c that shows its folders through it. The
 * paths here are plain ASCII, the same in every code page. */
const char *gdl_disc_shown(const char *path, char *out, size_t n)
{
    snprintf(out, n, "%s", path);
    return out;
}
#undef ui_text
#undef ui_text_tracked
#undef ui_text_wrap
#undef ui_center_text
#undef ui_round_rect
#undef gdl_lus_write_saves

/* ---- made-up devices ---- */

#define T0 1790000000LL /* a fixed day in 2026 */

typedef struct Device {
    char user[LT_PATH];
    char key[GDL_SYNC_KEY + 1]; /* its gdl.ini's [sync] key */
} Device;

static Device *dev; /* the one in the player's hands */
static const char *sync_address;
static int ini_locked;
static UiSaves s;

const char *gdl_setting(const char *env)
{
    if (!strcmp(env, "GDL_SYNC_KEY"))
        return dev->key;
    return !strcmp(env, "GDL_SYNC_URL") ? sync_address : NULL;
}

int gdl_setting_save(const char *env, const char *value)
{
    CHECK_STR(env, "GDL_SYNC_KEY");
    if (ini_locked)
        return -1;
    snprintf(dev->key, sizeof dev->key, "%s", value);
    return 0;
}

static const char *in_user(const Device *d, const char *name)
{
    static char ring[8][LT_PATH + 100];
    static int at;

    at = (at + 1) % 8;
    snprintf(ring[at], sizeof ring[at], "%s/%s", d->user, name);
    return ring[at];
}

static void device(Device *d, const char *name)
{
    memset(d, 0, sizeof *d);
    snprintf(d->user, sizeof d->user, "%s", lt_path(name));
    lt_remove(d->user);
    lt_mkdirs(d->user);
}

static void set_time(const char *path, long long when)
{
#ifdef _WIN32
    struct _utimbuf t;
    t.actime = t.modtime = (time_t)when;
    CHECK(_utime(path, &t) == 0);
#else
    struct utimbuf t;
    t.actime = t.modtime = (time_t)when;
    CHECK(utime(path, &t) == 0);
#endif
}

static void character(GdlLus *b, int slot, const char *name, int cls, long exp)
{
    unsigned char *p = b->body[slot];

    memset(p, 0, GDL_CHAR_SIZE);
    memcpy(p, name, strlen(name));
    p[8] = (unsigned char)cls;
    p[0xB] = 1;
    p[0x10 + cls * 0x18] = (unsigned char)exp;
    p[0x11 + cls * 0x18] = (unsigned char)(exp >> 8);
    p[0x12 + cls * 0x18] = (unsigned char)(exp >> 16);
    gdl_char_clamp(p);
    b->present[slot] = 1;
}

static const char *slot_name(int slot)
{
    static char name[40];

    snprintf(name, sizeof name, "U/0000000000%02X/Game.xsv", '0' + slot);
    return name;
}

/* The save file of a character: a signature, then the character. Each is
 * made once, by the import's own code with a writer that keeps the bytes. */
typedef struct Made {
    char name[9];
    long exp;
    unsigned char xsv[20 + GDL_CHAR_SIZE];
} Made;

static int keep_bytes(void *ctx, const char *user, int slot, const unsigned char *meta, size_t meta_n,
                      const unsigned char *xsv, size_t xsv_n)
{
    Made *m = (Made *)ctx;

    (void)user, (void)slot, (void)meta, (void)meta_n;
    if (xsv_n != sizeof m->xsv)
        return -1;
    memcpy(m->xsv, xsv, xsv_n);
    return 0;
}

static int remove_nothing(void *ctx, const char *user, int slot)
{
    (void)ctx, (void)user, (void)slot;
    return 0;
}

/* A character saved in a slot at a time, as the game leaves it. */
static void play(const Device *d, int slot, const char *name, int cls, long exp, long long when)
{
    static Made made[16];
    static GdlLus b;
    GdlSaveIo io = {NULL, NULL, keep_bytes, remove_nothing};
    char err[400] = "";
    int i;

    for (i = 0; i < 15 && made[i].name[0] && (strcmp(made[i].name, name) != 0 || made[i].exp != exp); i++)
        ;
    if (!made[i].name[0]) {
        memset(&b, 0, sizeof b);
        character(&b, 0, name, cls, exp);
        io.ctx = &made[i];
        CHECK(gdl_lus_apply(lt_path("made"), &b, &io, NULL, 0, err, sizeof err) == 0);
        snprintf(made[i].name, sizeof made[i].name, "%s", name);
        made[i].exp = exp;
    }
    lt_write_bytes(in_user(d, slot_name(slot)), made[i].xsv, sizeof made[i].xsv);
    set_time(in_user(d, slot_name(slot)), when);
}

/* A .lus file with one character in slot 1. */
static void lus_file(const char *path, const char *name, long long when)
{
    static GdlLus b;
    static unsigned char bytes[GDL_LUS_MAX];

    memset(&b, 0, sizeof b);
    character(&b, 0, name, 3, 5000);
    lt_write_bytes(path, bytes, gdl_lus_pack(&b, bytes));
    set_time(path, when);
}

/* The eight save files' bytes. */
typedef struct Saves {
    size_t n[GDL_CHAR_SLOTS]; /* 0: an empty slot */
    unsigned char xsv[GDL_CHAR_SLOTS][20 + GDL_CHAR_SIZE];
} Saves;

static void saves_of(const Device *d, Saves *k)
{
    int i;

    memset(k, 0, sizeof *k);
    for (i = 0; i < GDL_CHAR_SLOTS; i++) {
        const char *bytes = lt_read_bytes(in_user(d, slot_name(i)), &k->n[i]);
        CHECK(k->n[i] == 0 || k->n[i] == sizeof k->xsv[i]);
        if (k->n[i] == sizeof k->xsv[i])
            memcpy(k->xsv[i], bytes, k->n[i]);
    }
}

/* The device's save files are these, byte for byte. */
static int has_saves(const Device *d, const Saves *want)
{
    static Saves now;

    saves_of(d, &now);
    return memcmp(&now, want, sizeof now) == 0;
}

/* A .lus file holds these saves. */
static int file_has(const char *path, const Saves *want)
{
    static GdlLus b;
    int i;

    if (gdl_lus_load(path, &b) != GDL_LUS_OK)
        return 0;
    for (i = 0; i < GDL_CHAR_SLOTS; i++)
        if (b.present[i] != (want->n[i] != 0) ||
            (b.present[i] && memcmp(b.body[i], want->xsv[i] + 20, GDL_CHAR_SIZE) != 0))
            return 0;
    return 1;
}

static int count_lus(const Device *d, const char *folder)
{
    static GdlLusFile f[UI_SAVES_FILES];
    char path[LT_PATH + 100];
    const char *dirs[2];

    snprintf(path, sizeof path, "%s", folder ? in_user(d, folder) : d->user);
    dirs[0] = path;
    dirs[1] = NULL;
    return gdl_lus_list(dirs, f, UI_SAVES_FILES);
}

static int backups(const Device *d)
{
    return count_lus(d, "backups");
}

/* ---- the online service, in memory (server/report/sync.go) ---- */

#define UPLOAD_CODE "K70M31R1"
#define PAIR_CODE "M4TR9WQ2"
#define EXPIRES (T0 + 3 * 86400)

static struct {
    int down;        /* no answer at all */
    int refuse;      /* this status to everything, with why */
    const char *why;
    int bits;        /* the proof of work it wants */
    int asked;       /* requests so far */
    char last[80];   /* the last one */
    char code[GDL_SYNC_CODE + 1];
    unsigned char lus[GDL_LUS_MAX];
    size_t lus_n;
    char key[GDL_SYNC_KEY + 1];
    long long rev;
    unsigned char kept[GDL_LUS_MAX];
    size_t kept_n;
    char pair[GDL_SYNC_CODE + 1];
    int no_pairing;  /* too busy to give a pairing code */
} srv;

static void store(unsigned char *to, size_t *to_n, const void *data, size_t n)
{
    CHECK(data && n <= GDL_LUS_MAX);
    *to_n = n <= GDL_LUS_MAX ? n : 0;
    memcpy(to, data, *to_n);
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    const char *path = strstr(url, "/v1/"), *match = headers ? strstr(headers, "If-Match: ") : NULL;
    int get = !strcmp(method, "GET"), del = !strcmp(method, "DELETE"), code = 404;
    long long rev = match ? strtoll(match + 10, NULL, 10) : -1;
    char text[200] = "{\"error\":\"not found\"}";
    const void *out = text;
    size_t out_n = 0;

    (void)max;
    if (header_out && header_n)
        header_out[0] = 0;
    srv.asked++;
    snprintf(srv.last, sizeof srv.last, "%s %s", method, path ? path : "?");
    if (srv.down || !path) {
        snprintf(err, (size_t)errsz, "no answer");
        return -1;
    }
    if (srv.refuse) {
        code = srv.refuse;
        snprintf(text, sizeof text, "{\"error\":\"%s\"}", srv.why);
    } else if (!strcmp(path, "/v1/challenge")) {
        code = 200;
        snprintf(text, sizeof text, "{\"challenge\":\"00ff\",\"bits\":%d}", srv.bits);
    } else if (!strcmp(path, "/v1/sync")) {
        store(srv.lus, &srv.lus_n, data, n);
        snprintf(srv.code, sizeof srv.code, "%s", UPLOAD_CODE);
        code = 200;
        snprintf(text, sizeof text, "{\"code\":\"%s\",\"expires\":%lld}", srv.code, EXPIRES);
    } else if (!strncmp(path, "/v1/sync/", 9)) {
        if (!srv.code[0] || strcmp(path + 9, srv.code) != 0) {
            snprintf(text, sizeof text, "{\"error\":\"no saves for that code: it may have expired\"}");
        } else if (del) {
            srv.code[0] = text[0] = 0;
            code = 204;
        } else {
            code = 200;
            out = srv.lus;
            out_n = srv.lus_n;
        }
    } else if (!strncmp(path, "/v1/key/", 8)) {
        int have = srv.key[0] && !strcmp(path + 8, srv.key);
        if (!have && (get || del || rev != 0)) {
            snprintf(text, sizeof text, "{\"error\":\"no saves for that sync key\"}");
        } else if (del) {
            srv.key[0] = text[0] = 0;
            code = 204;
        } else if (get || (have && rev != srv.rev)) {
            code = get ? 200 : 409;
            out = srv.kept;
            out_n = srv.kept_n;
            if (want_header && header_out)
                snprintf(header_out, header_n, "%lld", srv.rev);
        } else {
            store(srv.kept, &srv.kept_n, data, n);
            snprintf(srv.key, sizeof srv.key, "%s", path + 8);
            srv.rev = have ? srv.rev + 1 : 1;
            code = 200;
            snprintf(text, sizeof text, "{\"revision\":%lld}", srv.rev);
        }
    } else if (!strcmp(path, "/v1/pair")) {
        char asked[80];
        snprintf(asked, sizeof asked, "%.*s", (int)n, (const char *)data);
        if (srv.no_pairing) {
            code = 429;
            snprintf(text, sizeof text, "{\"error\":\"busy, try again in a minute\"}");
        } else if (!srv.key[0] || !strstr(asked, srv.key)) {
            snprintf(text, sizeof text, "{\"error\":\"no saves for that sync key: push once first\"}");
        } else {
            snprintf(srv.pair, sizeof srv.pair, "%s", PAIR_CODE);
            code = 200;
            snprintf(text, sizeof text, "{\"code\":\"%s\",\"expires\":%lld}", srv.pair, T0 + 600);
        }
    } else if (!strncmp(path, "/v1/pair/", 9)) {
        if (srv.pair[0] && !strcmp(path + 9, srv.pair)) {
            srv.pair[0] = 0; /* once */
            code = 200;
            snprintf(text, sizeof text, "{\"key\":\"%s\"}", srv.key);
        } else
            snprintf(text, sizeof text, "{\"error\":\"%s\"}",
                     "no pairing for that code: it lasts 10 minutes and works once");
    }
    if (out == text)
        out_n = strlen(text);
    if ((*body = (char *)malloc(out_n + 1)) == NULL)
        return -1;
    memcpy(*body, out, out_n);
    (*body)[out_n] = 0;
    *len = out_n;
    *status = code;
    return 0;
}

int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    (void)url, (void)accept, (void)token, (void)save_path, (void)body, (void)len, (void)progress, (void)user;
    CHECK(!"the Saves pages only use gdl_http_request");
    snprintf(err, (size_t)errsz, "no answer");
    return -1;
}

int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz)
{
    (void)url, (void)headers, (void)data, (void)n, (void)status, (void)body, (void)len;
    CHECK(!"the Saves pages only use gdl_http_request");
    snprintf(err, (size_t)errsz, "no answer");
    return -1;
}

int gdl_http_available(void)
{
    return 1;
}

int gdl_http_token_allowed(const char *url)
{
    (void)url;
    return 0;
}

void gdl_http_cleanup(void)
{
}

/* ---- the player ---- */

#define PAGE_W 960.0f
#define PX_W 240 /* the canvas, a quarter of the page's size */
#define PX_H 150

static float page_h(void)
{
    return s.launcher ? 600.0f : 540.0f;
}

static void draw(void)
{
    static uint32_t px[PX_W * PX_H];
    UiCanvas c;

    nspots = nboxes = 0;
    said[0] = 0;
    ui_canvas_init(&c, px, PX_W, PX_H, PX_W / PAGE_W);
    ui_saves_draw(&c, &s, PAGE_W, page_h());
}

/* Draws the page; its words, in the order they were drawn. */
static const char *page(void)
{
    draw();
    return said;
}

static const Spot *spot(const char *words)
{
    int i;

    for (i = 0; i < nspots; i++)
        if (!strcmp(spots[i].words, words))
            return &spots[i];
    return NULL;
}

/* The row or answer OK takes is drawn as the menu's first item is when the
 * page opens on it. */
static uint32_t marked_col;

static int marked(const char *words)
{
    const Spot *at = spot(words);

    return at && at->col == marked_col;
}

static int in_box(int i, float x, float y)
{
    return x >= boxes[i].x && x < boxes[i].x + boxes[i].w && y >= boxes[i].y && y < boxes[i].y + boxes[i].h;
}

/* The heading of the column the words are in, on the last page drawn. */
static const char *column(const char *words)
{
    static const char *const heads[] = {"THIS DEVICE", "INCOMING", "OTHER DEVICE"};
    const Spot *w = spot(words), *best = NULL;
    size_t i;

    for (i = 0; w && i < sizeof heads / sizeof heads[0]; i++) {
        const Spot *h = spot(heads[i]);
        if (h && h->x <= w->x + 1 && (!best || h->x > best->x))
            best = h;
    }
    return best ? best->words : "(nowhere)";
}

/* What follows a press or a click: the outcome of a request that is over,
 * and the page drawn. */
static int next_frame(int r)
{
    ui_saves_poll(&s);
    draw();
    return r;
}

static int press(unsigned b)
{
    return next_frame(ui_saves_input(&s, b));
}

static void type(const char *keys)
{
    for (; *keys; keys++)
        ui_saves_type(&s, (unsigned char)*keys);
}

/* A click in the middle of the words: UI_SAVES_KEEP or UI_SAVES_CLOSE, or
 * -1 when the page doesn't have them. */
static int click(const char *words)
{
    const Spot *at = spot(words);

    return at ? next_frame(ui_saves_click(&s, at->mid, at->y)) : -1;
}

static void open_saves(Device *d, int item)
{
    dev = d;
    ui_saves_open(&s, d->user, NULL, item);
    next_frame(0);
    if (item < 0) {
        CHECK(spot("Export saves") && spot("Import saves"));
        marked_col = spot("Export saves") ? spot("Export saves")->col : 0;
        CHECK(!marked("Import saves"));
    }
}

/* The menu's item, with the arrows and OK. */
static void choose(int item)
{
    int i;

    CHECK_INT(s.step, UI_SAVES_MENU);
    for (i = 0; s.sel != item && i < UI_SAVES_ITEMS; i++)
        press(UI_SAVES_B_DOWN);
    CHECK(marked(item != UI_SAVES_SYNC ? item_name[item] : dev->key[0] ? "Sync: on" : "Sync: off"));
    press(UI_SAVES_B_OK);
}

/* The sync page's row with these words, from the menu. */
static void choose_sync(const char *row)
{
    int i;

    choose(UI_SAVES_SYNC);
    for (i = 0; i < 5 && !marked(row); i++)
        press(UI_SAVES_B_DOWN);
    CHECK(marked(row));
    press(UI_SAVES_B_OK);
}

/* The .lus file a page names: its path in the device's folder. */
static const char *named_file(const Device *d, const char *folder)
{
    char name[200] = "";
    const char *end = strstr(said, ".lus"), *from = end;

    while (from && from > said && from[-1] != ' ' && from[-1] != '/')
        from--;
    if (from)
        snprintf(name, sizeof name, "%s%.*s.lus", folder, (int)(end - from), from);
    return in_user(d, name);
}

/* ---- the checks ---- */

/* Export on one device, Import on another, then Restore a backup. */
static void export_import_restore(void)
{
    static Saves a_saves, b_saves;
    Device a, b;
    char file[LT_PATH + 100], old[LT_PATH + 100];
    const char *bytes, *leaf;
    size_t n;

    device(&a, "a");
    play(&a, 0, "ALICE", 2, 50000, T0);
    play(&a, 2, "BOB", 4, 9000, T0);
    play(&a, 7, "CAROL", 7, 1000000, T0 + 60);
    device(&b, "b");
    play(&b, 1, "DAVE", 5, 3000, T0 - 86400);
    play(&b, 2, "ERIN", 1, 700, T0 + 3600);
    saves_of(&a, &a_saves);
    saves_of(&b, &b_saves);

    open_saves(&a, -1);
    drive_full = 1;
    choose(UI_SAVES_EXPORT);
    CHECK_HAS(page(), "The saves weren't exported The file couldn't be written. Is the storage full?");
    drive_full = 0;
    press(UI_SAVES_B_OK);
    choose(UI_SAVES_EXPORT);
    CHECK_HAS(page(), "Your saves were exported");
    CHECK_HAS(said, "Copy this file to your other device, then choose Import saves there.");
    snprintf(file, sizeof file, "%s", named_file(&a, ""));
    CHECK(file_has(file, &a_saves));
    CHECK(has_saves(&a, &a_saves));
    press(UI_SAVES_B_OK);
    CHECK_INT(s.step, UI_SAVES_MENU);

    /* The file carried over to the other device. */
    leaf = strrchr(file, '/') + 1;
    bytes = lt_read_bytes(file, &n);
    lt_write_bytes(in_user(&b, leaf), bytes, n);
    open_saves(&b, -1);
    choose(UI_SAVES_IMPORT);
    CHECK_HAS(page(), "Pick a saves file");
    CHECK_HAS(said, leaf);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Replace all your saves?");
    CHECK_HAS(said, "Every slot becomes the file's, empty ones too. Your saves now are kept in backups first.");
    CHECK_STR(column("ALICE"), "INCOMING");
    CHECK_STR(column("BOB"), "INCOMING");
    CHECK_STR(column("CAROL"), "INCOMING");
    CHECK_STR(column("DAVE"), "THIS DEVICE");
    CHECK_STR(column("ERIN"), "THIS DEVICE");
    CHECK_HAS(said, "Slot 2 on this device is a save the file doesn't have. Slot 3 on this device is newer.");
    CHECK(has_saves(&b, &b_saves));
    press(UI_SAVES_B_BACK);
    CHECK_HAS(page(), "Pick a saves file");
    CHECK(has_saves(&b, &b_saves));
    CHECK_INT(backups(&b), 0);

    press(UI_SAVES_B_OK);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Your saves were replaced");
    CHECK_HAS(said, "in the backups folder: Restore a backup puts them back.");
    CHECK(has_saves(&b, &a_saves));
    snprintf(old, sizeof old, "%s", named_file(&b, "backups/"));
    CHECK(file_has(old, &b_saves));
    CHECK_INT(backups(&b), 1);

    press(UI_SAVES_B_OK);
    choose(UI_SAVES_IMPORT);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "The file holds the same saves as this device.");
    press(UI_SAVES_B_BACK);
    press(UI_SAVES_B_BACK);
    choose(UI_SAVES_RESTORE);
    CHECK_HAS(page(), "Pick a backup");
    CHECK_HAS(said, strrchr(old, '/') + 1);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "RESTORE A BACKUP Replace all your saves?");
    CHECK_STR(column("DAVE"), "INCOMING");
    CHECK_STR(column("ALICE"), "THIS DEVICE");
    press(UI_SAVES_B_BACK);
    CHECK_HAS(page(), "Pick a backup");
    CHECK(has_saves(&b, &a_saves));
    CHECK_INT(backups(&b), 1);
    press(UI_SAVES_B_OK);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "The backup was restored");
    CHECK(has_saves(&b, &b_saves));
    CHECK(file_has(named_file(&b, "backups/"), &a_saves));
    CHECK_INT(backups(&b), 2);
    ui_saves_close(&s);
}

/* The list: what is there and nothing else, the newest first, and the one
 * picked is the one used. */
static void the_list(void)
{
    static const char *const order[] = {"new.lus",   "mid.lus",   "old.lus",   "more0.lus", "more1.lus",
                                        "more2.lus", "more3.lus", "more4.lus", "more5.lus"};
    Device d;
    char file[40], name[9];
    int i;

    device(&d, "list");
    open_saves(&d, -1);
    choose(UI_SAVES_IMPORT);
    CHECK_HAS(page(), "No .lus files found. Put the file from your other device in ");
    CHECK(!spot("Choose"));
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "No .lus files found.");
    press(UI_SAVES_B_BACK);
    open_saves(&d, UI_SAVES_RESTORE);
    CHECK_HAS(page(), "No backups yet.");
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "No backups yet.");
    press(UI_SAVES_B_BACK);

    lus_file(in_user(&d, "old.lus"), "OLDEST", T0);
    lus_file(in_user(&d, "new.lus"), "NEWEST", T0 + 200);
    lus_file(lt_path("home/Downloads/mid.lus"), "MIDDLE", T0 + 100);
    lus_file(in_user(&d, "backups/kept.lus"), "KEPT", T0 + 300);
    lt_write(in_user(&d, "notes.txt"), "not saves");
    choose(UI_SAVES_IMPORT);
    page();
    CHECK(spot("new.lus") && spot("mid.lus") && spot("old.lus") && spot("new.lus")->y < spot("mid.lus")->y &&
          spot("mid.lus")->y < spot("old.lus")->y);
    CHECK(!spot("kept.lus") && !spot("notes.txt"));
    CHECK(marked("new.lus") && !marked("mid.lus"));
    press(UI_SAVES_B_DOWN);
    CHECK(marked("mid.lus") && !marked("new.lus"));
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "From mid.lus, in Downloads");
    CHECK_STR(column("MIDDLE"), "INCOMING");
    press(UI_SAVES_B_BACK);
    press(UI_SAVES_B_BACK);
    choose(UI_SAVES_RESTORE);
    page();
    CHECK(spot("kept.lus") && !spot("new.lus"));
    press(UI_SAVES_B_BACK);

    /* More than the page holds: the list moves along with the pick, one
     * file at a time and no further than the ends. */
    for (i = 0; i < 6; i++) {
        snprintf(file, sizeof file, "more%d.lus", i);
        snprintf(name, sizeof name, "MORE%d", i);
        lus_file(in_user(&d, file), name, T0 - 100 * (i + 1));
    }
    choose(UI_SAVES_IMPORT);
    for (i = 0; i < 9; i++) {
        CHECK(marked(order[i]));
        press(UI_SAVES_B_DOWN);
    }
    CHECK_HAS(page(), "9 of 9");
    CHECK(marked("more5.lus") && !spot("new.lus"));
    press(UI_SAVES_B_OK);
    CHECK_STR(column("MORE5"), "INCOMING");
    press(UI_SAVES_B_BACK);
    for (i = 8; i >= 0; i--) {
        CHECK(marked(order[i]));
        press(UI_SAVES_B_UP);
    }
    CHECK_HAS(page(), "1 of 9");
    CHECK(marked("new.lus") && !spot("more5.lus"));
    lt_remove(lt_path("home/Downloads"));
    ui_saves_close(&s);
}

/* A file that can't be used is refused in words, and nothing changes. */
static void refused_files(void)
{
    static const char *const says[] = {"It is damaged: its check doesn't match.",
                                       "It isn't a saves file, or it was cut short.",
                                       "It comes from a newer version of the game. Update this one first.",
                                       "It isn't a saves file"};
    static unsigned char bytes[GDL_LUS_MAX];
    static Saves was;
    const char *file;
    Device d;
    size_t n;
    int i;

    device(&d, "refused");
    play(&d, 0, "ALICE", 2, 50000, T0);
    saves_of(&d, &was);
    for (i = 0; i < 4; i++) {
        lus_file(in_user(&d, "file.lus"), "BOB", T0);
        file = lt_read_bytes(in_user(&d, "file.lus"), &n); /* sets n, which the copy reads */
        memcpy(bytes, file, n < sizeof bytes ? n : sizeof bytes);
        if (i == 0)
            bytes[n - 100] ^= 0x40;
        else if (i == 1)
            n -= 500; /* a copy that stopped early */
        else if (i == 2)
            bytes[4]++; /* the format's version */
        else
            memset(bytes, 'x', n);
        lt_write_bytes(in_user(&d, "file.lus"), bytes, n);
        open_saves(&d, UI_SAVES_IMPORT);
        press(UI_SAVES_B_OK);
        CHECK_HAS(page(), "That file can't be used");
        CHECK_HAS(said, says[i]);
        press(UI_SAVES_B_OK);
        CHECK_INT(s.step, UI_SAVES_MENU);
    }
    /* Gone since the list was made: a USB stick pulled out. */
    choose(UI_SAVES_IMPORT);
    lt_remove(in_user(&d, "file.lus"));
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "That file can't be used");
    CHECK(has_saves(&d, &was));
    CHECK_INT(backups(&d), 0);

    /* No room for the backup: the saves stay. */
    lus_file(in_user(&d, "file.lus"), "BOB", T0);
    lt_write(in_user(&d, "backups"), "a file where the folder goes");
    open_saves(&d, UI_SAVES_IMPORT);
    press(UI_SAVES_B_OK);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Your saves weren't replaced Your saves couldn't be backed up first, so nothing was "
                      "changed.");
    CHECK(has_saves(&d, &was));
    ui_saves_close(&s);
}

/* A device with no saves has none to export or upload. */
static void no_saves_yet(void)
{
    Device d;

    device(&d, "none");
    open_saves(&d, UI_SAVES_EXPORT);
    CHECK_HAS(page(), "Nothing to export This device has no saves yet.");
    CHECK_INT(count_lus(&d, NULL), 0);
    open_saves(&d, UI_SAVES_UPLOAD);
    CHECK_HAS(page(), "Nothing to upload This device has no saves yet.");
    CHECK(!srv.code[0]);
    ui_saves_close(&s);
}

/* The game's own writer (GdlSaveIo), so its menus see the new saves, after
 * the backup is there; and no import during a netplay session. */
static int in_session, game_writes, backups_first, bad_slot = -1;

static int game_busy(void *ctx)
{
    (void)ctx;
    return in_session;
}

static int game_write(void *ctx, const char *user, int slot, const unsigned char *meta, size_t meta_n,
                      const unsigned char *xsv, size_t xsv_n)
{
    (void)ctx, (void)user, (void)meta, (void)meta_n;
    if (slot == bad_slot) {
        bad_slot = -1; /* once: putting the old saves back works */
        return -1;
    }
    if (!game_writes++)
        backups_first = backups(dev);
    lt_write_bytes(in_user(dev, slot_name(slot)), xsv, xsv_n);
    return 0;
}

static int game_remove(void *ctx, const char *user, int slot)
{
    (void)ctx, (void)user;
    lt_remove(in_user(dev, slot_name(slot)));
    return 0;
}

static void in_the_game(void)
{
    static const GdlSaveIo game = {NULL, game_busy, game_write, game_remove};
    static Saves was;
    Device d;

    device(&d, "game");
    play(&d, 0, "ALICE", 2, 50000, T0);
    play(&d, 5, "BOB", 2, 50000, T0);
    lus_file(in_user(&d, "file.lus"), "CAROL", T0);
    saves_of(&d, &was);
    dev = &d;
    in_session = 1;
    ui_saves_open(&s, d.user, &game, UI_SAVES_IMPORT);
    next_frame(0);
    press(UI_SAVES_B_OK);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Your saves weren't replaced Saves can't change during an online or LAN game.");
    CHECK(has_saves(&d, &was));
    CHECK_INT(game_writes, 0);
    in_session = 0;
    /* A slot that can't be written: the old saves are put back. */
    press(UI_SAVES_B_OK);
    choose(UI_SAVES_IMPORT);
    press(UI_SAVES_B_OK);
    bad_slot = 0;
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Your saves weren't replaced Slot 1 couldn't be written, so your saves were put back as "
                      "they were.");
    CHECK(file_has(named_file(&d, "backups/"), &was));
    CHECK(has_saves(&d, &was));
    game_writes = 0;
    press(UI_SAVES_B_OK);
    choose(UI_SAVES_IMPORT);
    press(UI_SAVES_B_OK);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Your saves were replaced");
    CHECK_INT(game_writes, 1);
    CHECK_INT(backups_first, 1); /* there before anything changes; the same saves aren't kept twice */
    saves_of(&d, &was); /* first: it writes over in_user's path */
    CHECK(file_has(in_user(&d, "file.lus"), &was));
    ui_saves_close(&s);
}

/* Upload on one device, the code typed on the other. */
static void one_off_code(void)
{
    static Saves a_saves, b_saves;
    Device a, b;
    char line[200], when[40];
    int asked;

    memset(&srv, 0, sizeof srv);
    device(&a, "a");
    play(&a, 0, "ALICE", 2, 50000, T0);
    play(&a, 7, "CAROL", 7, 1000000, T0);
    device(&b, "b");
    play(&b, 1, "DAVE", 5, 3000, T0);
    saves_of(&a, &a_saves);
    saves_of(&b, &b_saves);

    open_saves(&a, -1);
    choose(UI_SAVES_UPLOAD);
    CHECK_HAS(page(), "Your code K 7 0 M 3 1 R 1 Your code is K70M-31R1. Type it on your other device within 3 "
                      "days.");
    gdl_lus_time_text(EXPIRES, when, sizeof when);
    snprintf(line, sizeof line, "It works until %s or for 10 downloads", when);
    CHECK_HAS(said, line);

    open_saves(&b, -1);
    choose(UI_SAVES_DOWNLOAD);
    CHECK_HAS(page(), "Enter the code");
    asked = srv.asked;
    type("k7oM-3L");
    press(UI_SAVES_B_OK); /* not all of it yet */
    CHECK_INT(srv.asked, asked);
    CHECK_HAS(page(), "Enter the code");
    type("r i");
    press(UI_SAVES_B_OK);
    CHECK_STR(srv.last, "GET /v1/sync/K70M31R1");
    CHECK_HAS(page(), "DOWNLOAD SAVES Replace all your saves? Downloaded with code K70M-31R1");
    CHECK_STR(column("ALICE"), "INCOMING");
    CHECK_STR(column("CAROL"), "INCOMING");
    CHECK_STR(column("DAVE"), "THIS DEVICE");
    press(UI_SAVES_B_BACK);
    CHECK_INT(s.step, UI_SAVES_MENU);
    CHECK(has_saves(&b, &b_saves));
    CHECK_INT(backups(&b), 0);

    /* A wrong symbol: said, and mended without typing the rest again. */
    choose(UI_SAVES_DOWNLOAD);
    type("K70M31R2");
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Enter the code");
    CHECK_HAS(said, "K 7 0 M 3 1 R 2");
    CHECK_HAS(said, "No saves for that code: check it, or it may have expired (3 days or 10 downloads).");
    type("\b1");
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Replace all your saves?");
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Your saves were replaced");
    CHECK(file_has(named_file(&b, "backups/"), &b_saves));
    CHECK(has_saves(&b, &a_saves));

    /* The service can't be reached: said, and the saves stay. */
    srv.down = 1;
    press(UI_SAVES_B_OK);
    choose(UI_SAVES_DOWNLOAD);
    type(UPLOAD_CODE);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "The saves weren't downloaded The cross-save service couldn't be reached (no answer).");
    CHECK(has_saves(&b, &a_saves));
    /* ... nor asked to delete: the code goes on working, and the page says so. */
    srv.down = 0;
    open_saves(&a, UI_SAVES_UPLOAD);
    srv.down = 1;
    press(UI_SAVES_B_X);
    CHECK_HAS(page(), "The saves weren't deleted");
    CHECK_HAS(said, "The code stops working by itself when it expires.");
    srv.down = 0;
    open_saves(&a, UI_SAVES_UPLOAD);
    CHECK_HAS(page(), "Your code");
    press(UI_SAVES_B_X);
    CHECK_HAS(page(), "Deleted from the server The code no longer works.");
    CHECK(!srv.code[0]);
    open_saves(&b, UI_SAVES_DOWNLOAD);
    type(UPLOAD_CODE);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "No saves for that code");
    CHECK(has_saves(&b, &a_saves));

    /* The service says no, and cross-save turned off in the settings. */
    srv.refuse = 429;
    srv.why = "too many uploads from here, try again later";
    open_saves(&a, UI_SAVES_UPLOAD);
    CHECK_HAS(page(), "The saves weren't uploaded The service said: too many uploads from here, try again "
                      "later.");
    srv.refuse = 0;
    sync_address = "off";
    asked = srv.asked;
    open_saves(&a, UI_SAVES_UPLOAD);
    CHECK_HAS(page(), "The saves weren't uploaded Cross-save is off in this game's settings.");
    CHECK_INT(srv.asked, asked);
    sync_address = NULL;
    ui_saves_close(&s);
}

/* A pad's way to a code: up or down to each symbol, right to the next box. */
static void dial(const char *code)
{
    int i;

    for (; *code; code++) {
        for (i = 0; i < 40 && s.entry[s.entry_pos] != *code; i++)
            press(*code & 1 ? UI_SAVES_B_UP : UI_SAVES_B_DOWN);
        press(UI_SAVES_B_RIGHT);
    }
}

static void typing_a_code(void)
{
    static const char all[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    Device d;
    char seen[128] = "";
    int i;

    memset(&srv, 0, sizeof srv);
    device(&d, "typing");
    open_saves(&d, UI_SAVES_DOWNLOAD);
    type("\b"); /* nothing to rub out yet */
    type("k7-o m.3u?");
    CHECK_HAS(page(), "K 7 0 M 3 Type it, or pick each letter");
    type("\b\b\bB");
    CHECK_HAS(page(), "K 7 B Type it, or pick each letter");
    type("\b\b\b\b\b\b");
    CHECK_HAS(page(), "Upload saves. Type it, or pick each letter");
    /* The last key bounced, then a few symbols too many. */
    type("K70M31R11");
    CHECK_HAS(page(), "K 7 0 M 3 1 R 1 Type it, or pick each letter");
    type("ZZZ");
    CHECK_HAS(page(), "K 7 0 M 3 1 R ");
    CHECK_INT(strlen(s.entry), GDL_SYNC_CODE);
    /* The third box again: its symbol, then on to the next. */
    for (i = 0; i < 5; i++)
        press(UI_SAVES_B_LEFT);
    type("\bXY");
    CHECK_HAS(page(), "K 7 X Y 3 1 R ");

    /* The same code with a pad: right waits for a symbol, so none is left out. */
    open_saves(&d, UI_SAVES_DOWNLOAD);
    press(UI_SAVES_B_RIGHT);
    dial(UPLOAD_CODE);
    CHECK_HAS(page(), "K 7 0 M 3 1 R 1 Type it, or pick each letter");
    press(UI_SAVES_B_OK);
    CHECK_STR(srv.last, "GET /v1/sync/" UPLOAD_CODE);
    /* Every symbol a code can have, both ways round. */
    open_saves(&d, UI_SAVES_DOWNLOAD);
    for (i = 0; i < 32; i++) {
        press(UI_SAVES_B_UP);
        CHECK(s.entry[0] && strchr(all, s.entry[0]) && !strchr(seen, s.entry[0]));
        seen[i] = s.entry[0];
    }
    press(UI_SAVES_B_UP);
    CHECK_INT(s.entry[0], seen[0]);
    press(UI_SAVES_B_DOWN);
    CHECK_INT(s.entry[0], seen[31]);
    ui_saves_close(&s);
}

/* Sync on one device, joined on another that has saves of its own, both
 * changed later: the question, each answer, and turning it off. */
static void sync_two_devices(void)
{
    static Saves a_saves, b_saves;
    Device a, b;
    char key[32];

    memset(&srv, 0, sizeof srv);
    device(&a, "a");
    play(&a, 0, "ALICE", 2, 50000, T0);
    device(&b, "b");
    play(&b, 0, "DAVE", 5, 3000, T0);
    play(&b, 3, "ERIN", 1, 700, T0);
    saves_of(&a, &a_saves);
    saves_of(&b, &b_saves);

    open_saves(&a, -1);
    choose_sync("Turn on sync");
    CHECK_HAS(page(), "Pair your other device M 4 T R 9 W Q 2 On your other device, choose Saves > Sync > Join "
                      "sync and type this code within 10 minutes.");
    CHECK(a.key[0] && !strcmp(a.key, srv.key));
    gdl_sync_shown(a.key, key, sizeof key);
    CHECK_HAS(said, key);
    CHECK(has_saves(&a, &a_saves));

    /* Joining: this device has other saves, so it asks. */
    open_saves(&b, -1);
    choose_sync("Join sync");
    CHECK_HAS(page(), "Enter the pairing code");
    type("m4tr-9wq2");
    press(UI_SAVES_B_OK);
    CHECK_STR(b.key, a.key);
    CHECK_HAS(page(), "Which saves do you keep?");
    CHECK_STR(column("DAVE"), "THIS DEVICE");
    CHECK_STR(column("ERIN"), "THIS DEVICE");
    CHECK_STR(column("ALICE"), "OTHER DEVICE");
    CHECK(has_saves(&b, &b_saves));
    /* Decide later: nothing changes, and the next sync asks again. */
    press(UI_SAVES_B_BACK);
    CHECK_INT(s.step, UI_SAVES_MENU);
    CHECK(has_saves(&b, &b_saves));
    CHECK_INT(backups(&b), 0);
    CHECK_INT(srv.rev, 1);
    choose_sync("Sync now");
    CHECK_HAS(page(), "Which saves do you keep?");
    /* No answer from the service: said, and the saves stay. */
    srv.down = 1;
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "The sync didn't work The cross-save service couldn't be reached (no answer).");
    CHECK(has_saves(&b, &b_saves));
    srv.down = 0;
    /* The other device's: this one's go to backups first. */
    press(UI_SAVES_B_OK);
    choose_sync("Sync now");
    CHECK(marked("Keep this device's") && !marked("Use the other device's"));
    press(UI_SAVES_B_RIGHT);
    CHECK(marked("Use the other device's") && !marked("Keep this device's"));
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Synced The other device's saves are here now. The ones this device had are kept as ");
    CHECK(file_has(named_file(&b, "backups/"), &b_saves));
    CHECK(has_saves(&b, &a_saves));

    /* Both play on. This device's kept: the server gets them, and the
     * other device's set is in the backups here. */
    play(&a, 0, "ALICE", 2, 60000, T0 + 100);
    play(&b, 0, "ALICE", 2, 90000, T0 + 200);
    play(&b, 4, "FRANK", 6, 10, T0 + 200);
    saves_of(&a, &a_saves);
    saves_of(&b, &b_saves);
    open_saves(&a, -1);
    choose_sync("Sync now");
    CHECK_HAS(page(), "Synced This device's saves went to the server.");
    CHECK(has_saves(&a, &a_saves));
    open_saves(&b, -1);
    choose_sync("Sync now");
    CHECK_HAS(page(), "Which saves do you keep?");
    CHECK_STR(column("FRANK"), "THIS DEVICE");
    press(UI_SAVES_B_LEFT);
    press(UI_SAVES_B_LEFT); /* there and back */
    CHECK(marked("Keep this device's"));
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Synced Your saves are on the server now. The other device's set is kept as ");
    CHECK(file_has(named_file(&b, "backups/"), &a_saves));
    CHECK(has_saves(&b, &b_saves));
    /* The first device takes them, its own kept. */
    open_saves(&a, -1);
    choose_sync("Sync now");
    CHECK_HAS(page(), "The other device's saves are here now.");
    CHECK(file_has(named_file(&a, "backups/"), &a_saves));
    CHECK(has_saves(&a, &b_saves));
    press(UI_SAVES_B_OK);
    choose_sync("Sync now");
    CHECK_HAS(page(), "Synced Your saves are up to date.");
    CHECK_INT(backups(&a), 1);

    /* A pairing code works once; the next one is asked for here. */
    press(UI_SAVES_B_OK);
    choose_sync("Pair another device");
    CHECK_HAS(page(), "Pair your other device M 4 T R 9 W Q 2");
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Sync is on");

    /* Turning it off with no answer leaves it on; then it goes, and both
     * devices keep their saves. */
    press(UI_SAVES_B_BACK);
    srv.down = 1;
    choose_sync("Turn off sync");
    CHECK_HAS(page(), "Sync is still on The cross-save service couldn't be reached (no answer).");
    CHECK(a.key[0] && srv.key[0]);
    srv.down = 0;
    press(UI_SAVES_B_OK);
    choose_sync("Turn off sync");
    CHECK_HAS(page(), "Sync is off The server's copy is deleted. Your saves on this device stay as they are.");
    CHECK(!a.key[0] && !srv.key[0]);
    CHECK(has_saves(&a, &b_saves));
    open_saves(&b, -1);
    choose_sync("Sync now");
    CHECK_HAS(page(), "This sync key has no saves on the server any more");
    CHECK(!b.key[0]);
    CHECK(has_saves(&b, &b_saves));
    ui_saves_close(&s);
}

/* The pairing code mistyped, then the sync key itself, typed by hand. */
static void join_by_hand(void)
{
    static const char key[] = "8D2KXQ7MNP4RT0VW3YZ6";
    static Saves a_saves;
    Device a, d;
    char shown[32];
    int asked;

    memset(&srv, 0, sizeof srv);
    device(&a, "a");
    play(&a, 0, "ALICE", 2, 50000, T0);
    saves_of(&a, &a_saves);
    snprintf(a.key, sizeof a.key, "%s", key);
    open_saves(&a, -1);
    choose_sync("Sync now");
    CHECK_STR(srv.key, key);

    device(&d, "d");
    open_saves(&d, -1);
    choose_sync("Join sync");
    type("M4TR9WQ3");
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Enter the pairing code");
    CHECK_HAS(said, "No pairing for that code: it lasts 10 minutes and works once.");
    CHECK(!d.key[0]);
    press(UI_SAVES_B_X);
    CHECK_HAS(page(), "Type the sync key");
    CHECK(!strstr(said, "No pairing for that code"));
    press(UI_SAVES_B_X);
    CHECK_HAS(page(), "Enter the pairing code");
    press(UI_SAVES_B_X);
    type("8d2kx-q7mnp-4rtov-w3yz");
    asked = srv.asked;
    press(UI_SAVES_B_OK); /* one short */
    CHECK_INT(srv.asked, asked);
    type("6");
    press(UI_SAVES_B_OK);
    CHECK_STR(d.key, key);
    CHECK_HAS(page(), "Sync is on The other device's saves are here now.");
    CHECK(has_saves(&d, &a_saves));

    /* No pairing code to be had: the page gives the key to type instead. */
    memset(&srv, 0, sizeof srv);
    a.key[0] = 0;
    srv.no_pairing = 1;
    open_saves(&a, -1);
    choose_sync("Turn on sync");
    CHECK_HAS(page(), "Sync is on, but no pairing code came. Type the sync key on your other device instead.");
    gdl_sync_shown(a.key, shown, sizeof shown);
    CHECK(a.key[0] && !strcmp(srv.key, a.key));
    CHECK_HAS(said, shown);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), shown);
    press(UI_SAVES_B_BACK);
    choose_sync("Pair another device");
    CHECK_HAS(page(), "No pairing code The service said: busy, try again in a minute.");

    /* gdl.ini can't be written: sync stays off, and the server's copy goes. */
    memset(&srv, 0, sizeof srv);
    a.key[0] = 0;
    ini_locked = 1;
    open_saves(&a, -1);
    choose_sync("Turn on sync");
    CHECK_HAS(page(), "Sync wasn't turned on The sync key couldn't be written to gdl.ini, so sync stays off.");
    CHECK(!srv.key[0]);
    ini_locked = 0;
    CHECK(has_saves(&a, &a_saves));
    ui_saves_close(&s);
}

/* The start screen's own sync found both devices changed (net_screen.c). */
static void asked_at_the_start(void)
{
    static Saves a_saves, d_saves;
    static SavesSync r;
    Device a, d;

    memset(&srv, 0, sizeof srv);
    device(&a, "a");
    play(&a, 0, "ALICE", 2, 50000, T0);
    saves_of(&a, &a_saves);
    open_saves(&a, -1);
    choose_sync("Turn on sync");
    device(&d, "d");
    play(&d, 1, "DAVE", 5, 3000, T0);
    saves_of(&d, &d_saves);
    dev = &d;
    snprintf(d.key, sizeof d.key, "%s", a.key);
    memset(&r, 0, sizeof r);
    snprintf(r.url, sizeof r.url, "https://saves.example");
    snprintf(r.user, sizeof r.user, "%s", d.user);
    snprintf(r.key, sizeof r.key, "%s", d.key);
    CHECK_INT(saves_sync_run(&r), SAVES_SYNC_ASK);
    ui_saves_open_ask(&s, d.user, NULL, &r);
    saves_sync_free(&r); /* the caller's, as it does: the page has its own */
    CHECK_HAS(page(), "Which saves do you keep?");
    CHECK_STR(column("DAVE"), "THIS DEVICE");
    CHECK_STR(column("ALICE"), "OTHER DEVICE");
    CHECK(has_saves(&d, &d_saves));
    press(UI_SAVES_B_DOWN);
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "The other device's saves are here now.");
    CHECK(file_has(named_file(&d, "backups/"), &d_saves));
    CHECK(has_saves(&d, &a_saves));
    ui_saves_close(&s);
}

/* Back while a request is under way, and the page closed then. */
static void leaving_a_request(void)
{
    static Saves was;
    Device a, d;

    memset(&srv, 0, sizeof srv);
    device(&a, "a");
    play(&a, 0, "ALICE", 2, 50000, T0);
    device(&d, "d");
    play(&d, 0, "DAVE", 5, 3000, T0);
    saves_of(&d, &was);

    /* An upload: Back stops its proof of work, so nothing is sent. */
    open_saves(&a, -1);
    th.hold = 1;
    srv.bits = 18;
    choose(UI_SAVES_UPLOAD);
    CHECK(ui_saves_busy(&s));
    CHECK_HAS(page(), "Uploading your saves");
    press(UI_SAVES_B_OK);
    press(UI_SAVES_B_X);
    press(UI_SAVES_B_DOWN);
    CHECK_HAS(page(), "Uploading your saves");
    CHECK_INT(press(UI_SAVES_B_BACK), UI_SAVES_KEEP);
    CHECK_HAS(page(), "Uploading your saves");
    finish_request();
    next_frame(0);
    CHECK(!ui_saves_busy(&s));
    CHECK_HAS(page(), "The saves weren't uploaded Cancelled.");
    CHECK(!srv.code[0]);
    /* The next one isn't stopped too. */
    th.hold = 0;
    press(UI_SAVES_B_OK);
    choose(UI_SAVES_UPLOAD);
    CHECK_HAS(page(), "Your code is K70M-31R1.");

    /* A download goes on, but only as far as the question. */
    open_saves(&d, UI_SAVES_DOWNLOAD);
    type(UPLOAD_CODE);
    th.hold = 1;
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Downloading the saves");
    press(UI_SAVES_B_BACK);
    finish_request();
    next_frame(0);
    CHECK_HAS(page(), "Replace all your saves?");
    CHECK(has_saves(&d, &was));
    press(UI_SAVES_B_BACK);

    /* Closed, or opened again, while it runs: it is waited for, and what it
     * got is neither shown nor used. */
    choose(UI_SAVES_DOWNLOAD);
    type(UPLOAD_CODE);
    press(UI_SAVES_B_OK);
    CHECK(ui_saves_busy(&s));
    ui_saves_close(&s);
    CHECK(!th.open && !ui_saves_busy(&s));
    ui_saves_close(&s); /* twice does no harm */
    open_saves(&d, UI_SAVES_DOWNLOAD);
    type(UPLOAD_CODE);
    press(UI_SAVES_B_OK);
    CHECK(ui_saves_busy(&s));
    open_saves(&d, -1);
    CHECK(!th.open && !ui_saves_busy(&s));
    CHECK_HAS(page(), "Move your saves");
    CHECK(has_saves(&d, &was));
    CHECK_INT(backups(&d), 0);
    th.hold = 0;

    /* No thread to be had: said, not a page that waits for ever. */
    th.fail = 1;
    choose(UI_SAVES_UPLOAD);
    th.fail = 0;
    CHECK_HAS(page(), "Something went wrong The request couldn't start.");
    press(UI_SAVES_B_OK);
    CHECK_HAS(page(), "Move your saves");
    ui_saves_close(&s);
}

static void click_nothing(float x, float y, const UiSaves *was)
{
    int r = ui_saves_click(&s, x, y);

    if (r != UI_SAVES_KEEP || s.step != was->step || s.sel != was->sel || s.file_sel != was->file_sel ||
        s.sync_sel != was->sync_sel || s.ask_keep != was->ask_keep || s.entry_pos != was->entry_pos) {
        fprintf(stderr, "CHECK failed: a click at %.0f, %.0f, beside everything, does something (page %d)\n", x,
                y, was->step);
        lt_failures++;
        s = *was;
    }
}

/* Clicks all over the page but in the boxes that hold these words (every
 * box, on the page of boxes to type in): nothing may come of them. */
static void click_beside(const char *const *words)
{
    static UiSaves was;
    int live[80] = {0}, i, k;
    float x, y;

    page();
    for (; *words; words++) {
        const Spot *at = spot(*words);
        for (i = nboxes - 1; at && i >= 0 && !in_box(i, at->mid, at->y); i--)
            ;
        CHECK(at && i >= 0);
        if (at && i >= 0)
            live[i] = 1;
    }
    for (i = 0; i < nboxes; i++)
        live[i] |= s.step == UI_SAVES_ENTRY;
    memcpy(&was, &s, sizeof s);
    for (y = 1; y < page_h(); y += 6)
        for (x = 2; x < PAGE_W; x += 13) {
            for (i = 0; i < nboxes && !(live[i] && in_box(i, x, y)); i++)
                ;
            if (i == nboxes)
                click_nothing(x, y, &was);
        }
    /* A hair off each edge. */
    for (k = 0; k < nboxes; k++)
        if (live[k]) {
            click_nothing(boxes[k].x - 1, boxes[k].y + boxes[k].h / 2, &was);
            click_nothing(boxes[k].x + boxes[k].w + 1, boxes[k].y + boxes[k].h / 2, &was);
            click_nothing(boxes[k].x + boxes[k].w / 2, boxes[k].y - 1, &was);
            click_nothing(boxes[k].x + boxes[k].w / 2, boxes[k].y + boxes[k].h + 1, &was);
        }
    CHECK(memcmp(&was, &s, sizeof s) == 0);
}

#define BESIDE(...) click_beside((const char *const[]){__VA_ARGS__, NULL})

/* The launcher's pages with the mouse alone: each button and row does what
 * it says, and the rest of the page nothing. */
static void with_the_mouse(void)
{
    static Saves a_saves, d_saves;
    Device a, d;

    memset(&srv, 0, sizeof srv);
    device(&a, "a");
    play(&a, 0, "ALICE", 2, 50000, T0);
    saves_of(&a, &a_saves);
    device(&d, "d");
    play(&d, 0, "DAVE", 5, 3000, T0);
    saves_of(&d, &d_saves);
    lus_file(in_user(&d, "one.lus"), "UNO", T0 + 10);
    lus_file(in_user(&d, "two.lus"), "DOS", T0);

    open_saves(&d, -1);
    BESIDE("Export saves", "Import saves", "Restore a backup", "Upload saves", "Download saves", "Sync: off",
           "Select", "Back");
    CHECK_INT(click("Import saves"), UI_SAVES_KEEP);
    BESIDE("one.lus", "two.lus", "Choose", "Back");
    CHECK_INT(click("two.lus"), UI_SAVES_KEEP);
    CHECK_HAS(page(), "Replace all your saves?");
    CHECK_STR(column("DOS"), "INCOMING");
    BESIDE("Replace all", "Cancel");
    CHECK_INT(click("Cancel"), UI_SAVES_KEEP);
    CHECK_HAS(page(), "Pick a saves file");
    CHECK(has_saves(&d, &d_saves));
    CHECK_INT(click("one.lus"), UI_SAVES_KEEP);
    CHECK_INT(click("Replace all"), UI_SAVES_KEEP);
    CHECK_HAS(page(), "Your saves were replaced");
    CHECK(file_has(named_file(&d, "backups/"), &d_saves));
    BESIDE("Done");
    CHECK_INT(click("Done"), UI_SAVES_KEEP);
    CHECK_INT(click("Restore a backup"), UI_SAVES_KEEP);
    CHECK_HAS(page(), "Pick a backup");
    CHECK_INT(click("Choose"), UI_SAVES_KEEP);
    CHECK_INT(click("Replace all"), UI_SAVES_KEEP);
    CHECK(has_saves(&d, &d_saves));
    CHECK_INT(click("Done"), UI_SAVES_KEEP);

    /* A code: a click on a box types there. */
    open_saves(&a, -1);
    th.hold = 1;
    CHECK_INT(click("Upload saves"), UI_SAVES_KEEP);
    BESIDE("Cancel");
    CHECK_INT(click("Cancel"), UI_SAVES_KEEP);
    CHECK(s.sync.cancel);
    ui_saves_close(&s);
    th.hold = 0;
    open_saves(&a, UI_SAVES_UPLOAD);
    BESIDE("Done", "Delete from server");
    CHECK_INT(click("Done"), UI_SAVES_KEEP);
    CHECK_HAS(srv.code, UPLOAD_CODE);
    open_saves(&d, -1);
    CHECK_INT(click("Download saves"), UI_SAVES_KEEP);
    BESIDE("Download", "Back");
    type("K7QM31R1");
    page();
    CHECK_INT(click("Q"), UI_SAVES_KEEP);
    type("0");
    CHECK_HAS(page(), "K 7 0 M 3 1 R 1");
    CHECK_INT(click("Download"), UI_SAVES_KEEP);
    CHECK_HAS(page(), "Downloaded with code K70M-31R1");
    CHECK_INT(click("Cancel"), UI_SAVES_KEEP);
    CHECK(has_saves(&d, &d_saves));

    /* Sync: the two answers are only marked by a click; Choose decides. */
    open_saves(&a, UI_SAVES_SYNC);
    CHECK_HAS(page(), "Sync is off");
    BESIDE("Turn on sync", "Join sync", "Select", "Back");
    CHECK(!a.key[0]);
    CHECK_INT(click("Turn on sync"), UI_SAVES_KEEP);
    BESIDE("Done");
    CHECK_INT(click("Done"), UI_SAVES_KEEP);
    BESIDE("Sync now", "Pair another device", "Turn off sync", "Select", "Back");
    CHECK(a.key[0] && srv.key[0]);
    open_saves(&d, UI_SAVES_SYNC);
    CHECK_INT(click("Join sync"), UI_SAVES_KEEP);
    BESIDE("Join", "Type the key instead", "Back");
    CHECK_INT(click("Type the key instead"), UI_SAVES_KEEP);
    BESIDE("Join", "Type a pairing code", "Back");
    CHECK_INT(click("Type a pairing code"), UI_SAVES_KEEP);
    type(PAIR_CODE);
    CHECK_INT(click("Join"), UI_SAVES_KEEP);
    CHECK_HAS(page(), "Which saves do you keep?");
    BESIDE("Keep this device's", "Use the other device's", "Choose", "Decide later");
    CHECK_INT(click("Use the other device's"), UI_SAVES_KEEP);
    CHECK_INT(click("Keep this device's"), UI_SAVES_KEEP);
    CHECK_INT(click("Use the other device's"), UI_SAVES_KEEP);
    CHECK(marked("Use the other device's") && !marked("Keep this device's"));
    CHECK_HAS(page(), "Which saves do you keep?");
    CHECK(has_saves(&d, &d_saves));
    CHECK_INT(click("Decide later"), UI_SAVES_KEEP);
    CHECK(has_saves(&d, &d_saves));
    CHECK_INT(click("Sync: on"), UI_SAVES_KEEP);
    CHECK_INT(click("Sync now"), UI_SAVES_KEEP);
    CHECK_INT(click("Use the other device's"), UI_SAVES_KEEP);
    CHECK_INT(click("Choose"), UI_SAVES_KEEP);
    CHECK_HAS(page(), "The other device's saves are here now.");
    CHECK(has_saves(&d, &a_saves));
    CHECK_INT(click("Done"), UI_SAVES_KEEP);
    CHECK_INT(click("Back"), UI_SAVES_CLOSE);
    ui_saves_close(&s);
}

/* In the game the pages name the pad's buttons by where they are: the
 * Switch's B and Y are in the Xbox A's and X's places. */
static void button_names(void)
{
    Device d;
    int sw;

    memset(&srv, 0, sizeof srv);
    device(&d, "d");
    play(&d, 0, "DAVE", 5, 3000, T0);
    lus_file(in_user(&d, "one.lus"), "UNO", T0);
    s.launcher = 0;
    for (sw = 0; sw < 2; sw++) {
        s.switch_buttons = sw;
        open_saves(&d, -1);
        CHECK_HAS(page(), sw ? "B Select A Back" : "A Select B Back");
        choose(UI_SAVES_IMPORT);
        CHECK_HAS(page(), sw ? "B Choose A Back" : "A Choose B Back");
        press(UI_SAVES_B_OK);
        CHECK_HAS(page(), sw ? "B Replace all A Cancel" : "A Replace all B Cancel");
        open_saves(&d, UI_SAVES_UPLOAD);
        CHECK_HAS(page(), sw ? "B Done Y Delete from server" : "A Done X Delete from server");
        press(UI_SAVES_B_OK);
        choose_sync("Join sync");
        CHECK_HAS(page(), sw ? "B Join Y Type the key instead A Back" : "A Join X Type the key instead B Back");
        CHECK_INT(press(UI_SAVES_B_BACK), UI_SAVES_KEEP);
        CHECK_INT(press(UI_SAVES_B_BACK), UI_SAVES_KEEP);
        CHECK_INT(press(UI_SAVES_B_BACK), UI_SAVES_CLOSE);
    }
    /* Android: no other app reaches the file, so the pages say what does. */
    s.switch_buttons = 0;
    s.phone = 1;
    open_saves(&d, UI_SAVES_EXPORT);
    CHECK_HAS(page(), "The file stays in the app's private folder. To move your saves, use Upload saves or "
                      "Sync.");
    device(&d, "none");
    open_saves(&d, UI_SAVES_IMPORT);
    CHECK_HAS(page(), "No .lus files found. To bring saves from another device, use Download saves or Sync.");
    ui_saves_close(&s);
    s.phone = 0;
    s.launcher = 1;
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "ui_saves");
    /* No Downloads folder but the test's own. */
    lt_mkdirs(lt_path("home"));
    lt_setenv("USERPROFILE", lt_path("home"));
    lt_setenv("HOME", lt_path("home"));
    CHECK(ui_font_init() == 0);
    s.launcher = 1;
    export_import_restore();
    the_list();
    refused_files();
    no_saves_yet();
    in_the_game();
    one_off_code();
    typing_a_code();
    sync_two_devices();
    join_by_hand();
    asked_at_the_start();
    leaving_a_request();
    with_the_mouse();
    button_names();
    ui_font_flush();
    return lt_end("ui_saves");
}
