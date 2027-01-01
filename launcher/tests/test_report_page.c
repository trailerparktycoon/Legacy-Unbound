/* "Report a problem" past its text box (ui_report.c), driven as a player
 * does: what they typed is what is sent, the confirm page names all that
 * goes, nothing goes before they say so, and when sending fails their text
 * is kept in a file and the page says where and why.
 *
 * The report service (docs/report.md) is a small one in memory, behind
 * gdl_http_post, that checks the proof of work as the real one does. The
 * send's thread is the test's too: it runs in place, as when SDL can't make
 * one, or is held, so Back and closing can be tried while it still sends.
 * The report's folders are the test's own. test_report_box.c has the box and
 * the cursor, src/report/tests/test_report.c what a report holds. */
#include "lc_test.h"

#include "gdl_report.h"
#include "gdl_update.h"
#include "ui_font.h"
#include "ui_report.h"

#include <SDL.h>

/* ---- the send's thread ---- */

static struct {
    int hold; /* a thread is made, and runs at finish_send or when waited for */
    int made, waited, ran;
    SDL_ThreadFunction fn;
    void *data;
} job;

static void finish_send(void)
{
    if (job.fn && !job.ran) {
        job.ran = 1;
        job.fn(job.data);
    }
}

static SDL_Thread *test_create(SDL_ThreadFunction fn, void *data)
{
    job.made++;
    if (!job.hold)
        return NULL;
    job.fn = fn;
    job.data = data;
    return (SDL_Thread *)(void *)&job;
}

static void test_wait(SDL_Thread *t)
{
    CHECK(t == (SDL_Thread *)(void *)&job);
    finish_send();
    job.waited++;
}

#undef SDL_CreateThread
#define SDL_CreateThread(fn, name, data) test_create(fn, data)
#undef SDL_WaitThread
#define SDL_WaitThread(t, status) test_wait(t)
#include "../ui_report.c"

/* ---- the report service ---- */

#define SERVICE "https://reports.test"
#define CHALLENGE "5f1d0c9a7be34d2286f0a1b2c3d4e5f6"
#define CODE "LU-7K3FQ-9M2XA"

typedef struct Trouble {
    const char *when;
    int down;       /* nothing answers */
    int breaks_off; /* the challenge comes, and the upload breaks off */
    int status1;    /* the answer instead of a challenge */
    const char *body1;
    int status2;    /* the answer instead of a code */
    const char *body2;
    const char *says; /* what the page then has to say */
} Trouble;

static struct {
    Trouble t;
    int no_http;      /* a build that has no HTTP */
    int bits;         /* how hard the proof of work is */
    int issued;       /* a challenge not used yet */
    const char *code; /* CODE when NULL */
    int requests, reports;
} sv;
static unsigned char got[2 << 20]; /* the last report that came in */
static size_t got_n;

static int answer(int code, const char *text, int *status, char **body, size_t *len)
{
    *status = code;
    *len = strlen(text);
    *body = (char *)malloc(*len + 1);
    if (*body)
        memcpy(*body, text, *len + 1);
    return *body ? 0 : -1;
}

int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz)
{
    const char *nonce;
    char text[200];

    sv.requests++;
    *status = 0;
    *body = NULL;
    *len = 0;
    if (sv.t.down || (data && sv.t.breaks_off)) {
        snprintf(err, (size_t)errsz, "the cable is out");
        return -1;
    }
    if (!data) {
        CHECK_STR(url, SERVICE "/v1/challenge");
        if (sv.t.body1)
            return answer(sv.t.status1, sv.t.body1, status, body, len);
        sv.issued = 1;
        snprintf(text, sizeof text, "{\"bits\":%d,\"challenge\":\"%s\",\"expires\":600}\n", sv.bits, CHALLENGE);
        return answer(200, text, status, body, len);
    }
    CHECK_STR(url, SERVICE "/v1/report");
    if (sv.t.body2)
        return answer(sv.t.status2, sv.t.body2, status, body, len);
    nonce = headers ? strstr(headers, "X-LU-Nonce: ") : NULL;
    if (!sv.issued || !nonce || !strstr(headers, "X-LU-Challenge: " CHALLENGE "\r\n") ||
        !gdl_report_pow_ok(CHALLENGE, strtoull(nonce + 12, NULL, 10), sv.bits))
        return answer(403, "{\"error\":\"the upload check failed, try again\"}", status, body, len);
    sv.issued = 0;
    sv.reports++;
    got_n = n < sizeof got ? n : sizeof got;
    memcpy(got, data, got_n);
    snprintf(text, sizeof text, "{\"code\":\"%s\"}\n", sv.code ? sv.code : CODE);
    return answer(200, text, status, body, len);
}

int gdl_http_available(void)
{
    return !sv.no_http;
}

/* The rest of the HTTP: a report never uses it. */
int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    (void)url, (void)accept, (void)token, (void)save_path, (void)body, (void)len;
    (void)progress, (void)user, (void)err, (void)errsz;
    sv.requests++;
    return -1;
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    (void)method, (void)url, (void)headers, (void)data, (void)n, (void)max, (void)want_header;
    (void)header_out, (void)header_n, (void)status, (void)body, (void)len, (void)err, (void)errsz;
    sv.requests++;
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

/* ---- reading a report back ---- */

/* A bundle's header (JSON), or "" when it isn't a bundle. */
static const char *manifest(const unsigned char *b, size_t n)
{
    static char m[65536 + 1];
    size_t k = n < 8 ? 0 : (size_t)b[4] | (size_t)b[5] << 8 | (size_t)b[6] << 16 | (size_t)b[7] << 24;

    m[0] = 0;
    if (n < 8 || memcmp(b, "LUR1", 4) != 0 || k > 65536 || k > n - 8)
        return m;
    memcpy(m, b + 8, k);
    m[k] = 0;
    return m;
}

/* What the player wrote, as it is in the bundle. */
static const char *wrote(const unsigned char *b, size_t n)
{
    static char out[16384];
    const char *p = strstr(manifest(b, n), "\"description\":\"");
    size_t k = 0;

    if (!p)
        return "(no report)";
    for (p += 15; *p && *p != '"' && k + 1 < sizeof out; p++) {
        if (*p != '\\') {
            out[k++] = *p;
            continue;
        }
        if (!*++p)
            break;
        out[k++] = *p == 'n' ? '\n' : *p == 't' ? '\t' : *p;
    }
    out[k] = 0;
    return out;
}

/* ---- the page ---- */

#define W 960 /* the page, in its own units */
#define H 540
#define CORNER 16 /* the part that is painted: the checks read words and places, not the picture */

enum { ON_PC, ON_LAUNCHER, ON_DECK, ON_SWITCH, ON_PHONE };

static UiReport rep;
static uint32_t px[CORNER * CORNER];
static char save_dir[LT_PATH]; /* where this report goes when it can't be sent */

static void open_with(int where, const char *log, const char *url, int from_crash)
{
    static int count;
    const char *dirs[2];
    char name[32];

    memset(&sv, 0, sizeof sv);
    memset(&job, 0, sizeof job);
    got_n = 0;
    sv.bits = 4;
    snprintf(name, sizeof name, "saved-%d", ++count);
    snprintf(save_dir, sizeof save_dir, "%s", lt_path(name));
    lt_mkdirs(save_dir);
    dirs[0] = lt_path("run-files");
    dirs[1] = NULL;
    memset(&rep, 0, sizeof rep);
    rep.keyboard = where == ON_PC || where == ON_LAUNCHER || where == ON_DECK;
    rep.launcher = where == ON_LAUNCHER;
    rep.deck = where == ON_DECK;
    rep.switch_buttons = where == ON_SWITCH;
    rep.screen_kb = where == ON_PHONE;
    ui_report_open(&rep, dirs, log, "A graphics card", save_dir, url, from_crash);
}

static void open_on(int where)
{
    open_with(where, NULL, SERVICE, 0);
}

static void draw(void)
{
    UiCanvas c;

    ui_canvas_init(&c, px, CORNER, CORNER, 1.0f);
    ui_report_draw(&c, &rep, W, H);
}

/* Draws the page; its words, good until the next call. */
static const char *page(void)
{
    lt_words_mark();
    draw();
    return lt_words();
}

/* Draws the page, and finds the middle of the button or box for a press. */
static void find(int what, float *x, float *y)
{
    int i;

    draw();
    for (i = 0; i < rep.nhits && rep.hits[i].what != what; i++)
        ;
    CHECK(i < rep.nhits); /* else it isn't on the page */
    *x = i < rep.nhits ? rep.hits[i].x + rep.hits[i].w / 2 : -1;
    *y = i < rep.nhits ? rep.hits[i].y + rep.hits[i].h / 2 : -1;
}

static int click(int what)
{
    float x, y;

    find(what, &x, &y);
    return ui_report_click(&rep, x, y);
}

/* From the text to Send, either way, and the frame after. */
static void send_it(int without_github)
{
    CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
    CHECK_INT(rep.step, UI_REP_CONFIRM);
    if (without_github)
        CHECK_INT(ui_report_input(&rep, UI_REP_B_DOWN), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_KEEP);
    ui_report_poll(&rep);
}

/* The page says the report wasn't sent, why, and the file it is in; the
 * file is the report, with their text. */
static void check_kept(const char *says, const char *text)
{
    const char *w, *name, *b;
    size_t n;

    CHECK_INT(rep.step, UI_REP_SAVED);
    CHECK_INT(sv.reports, 0);
    w = page();
    CHECK_HAS(w, "The report wasn't sent");
    CHECK_HAS(w, says);
    CHECK_HAS(w, "It was saved as:");
    CHECK(strncmp(rep.saved, save_dir, strlen(save_dir)) == 0);
    name = strrchr(rep.saved, '/');
    CHECK(name && strncmp(name, "/legacy-unbound-report-", 23) == 0);
    CHECK_HAS(w, name ? name + 1 : "?");
    b = lt_read_bytes(rep.saved, &n);
    CHECK_STR(wrote((const unsigned char *)b, n), text);
    CHECK_HAS(manifest((const unsigned char *)b, n), "crash-20261120-101500.txt");
    /* No link to open: there is no code for it. */
    CHECK_INT(ui_report_input(&rep, UI_REP_B_X), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_CLOSE);
}

/* ---- what they typed ---- */

#define E_ACUTE "\xC3\xA9"
#define EURO "\xE2\x82\xAC"
#define SMILE "\xF0\x9F\x98\x80"

/* In pieces, as SDL hands typing over. */
static void typed_is_what_arrives(void)
{
    static const char *const pieces[] = {"It froze in the \"Caf" E_ACUTE "\"", " level \\ 100% of the time.", "\n",
                                         "\n", "{\"a\":1} <b>50" EURO "</b> & 'more'", " " SMILE SMILE "\n?"};
    char want[400];
    size_t i, k = 0;

    open_on(ON_PC);
    for (i = 0; i < sizeof pieces / sizeof pieces[0]; i++) {
        ui_report_type(&rep, pieces[i]);
        k += (size_t)snprintf(want + k, sizeof want - k, "%s", pieces[i]);
    }
    send_it(1);
    CHECK_INT(rep.step, UI_REP_SENT);
    CHECK_INT(sv.reports, 1);
    CHECK_STR(wrote(got, got_n), want);
    ui_report_close(&rep);
}

/* 2,000 characters, however many bytes each takes. */
static void the_limit(void)
{
    static char want[2000 * 4 + 1], many[3000 * 4 + 1];
    int i;

    open_on(ON_PC);
    for (i = 0; i < 1999; i++)
        ui_report_type(&rep, E_ACUTE);
    CHECK(strstr(page(), "1999 / 2000") != NULL);
    ui_report_type(&rep, SMILE "x"); /* there is room for one */
    CHECK(strstr(page(), "2000 / 2000") != NULL);
    ui_report_type(&rep, "y");
    ui_report_backspace(&rep);
    CHECK(strstr(page(), "1999 / 2000") != NULL);
    ui_report_backspace(&rep);
    CHECK(strstr(page(), "1998 / 2000") != NULL);
    ui_report_type(&rep, "ab");
    for (i = 0; i < 1998; i++)
        memcpy(want + 2 * i, E_ACUTE, 2);
    memcpy(want + 2 * 1998, "ab", 3);
    send_it(1);
    CHECK(strcmp(wrote(got, got_n), want) == 0);
    ui_report_close(&rep);

    /* All at once, and too many. */
    for (i = 0; i < 3000; i++)
        memcpy(many + 4 * i, SMILE, 4);
    open_on(ON_PHONE);
    ui_report_type(&rep, many);
    CHECK(strstr(page(), "2000 / 2000") != NULL);
    send_it(1);
    memcpy(want, many, 2000 * 4);
    want[2000 * 4] = 0;
    CHECK(strcmp(wrote(got, got_n), want) == 0);
    ui_report_close(&rep);
}

static void rubbing_out(void)
{
    open_on(ON_PC);
    ui_report_type(&rep, "a" E_ACUTE EURO SMILE);
    ui_report_backspace(&rep);
    CHECK_STR(rep.text, "a" E_ACUTE EURO);
    ui_report_backspace(&rep);
    CHECK_STR(rep.text, "a" E_ACUTE);
    ui_report_backspace(&rep);
    CHECK_STR(rep.text, "a");
    ui_report_backspace(&rep);
    ui_report_backspace(&rep); /* nothing left to take */
    CHECK_STR(rep.text, "");
    CHECK(strstr(page(), "0 / 2000") != NULL);
    ui_report_close(&rep);
}

/* 2,000 characters with no space among them: every line ends inside the box,
 * and none of them is left out. Words are kept whole. */
static void stays_in_the_box(void)
{
    static const char story[] =
        "The game froze on the map after the second level, and then the sound went on for a minute or so "
        "while nothing on the screen moved, until I pressed the Xbox button and the whole thing came back.";
    static char many[2000 + 1], line[2000 + 1];
    const char *w;
    UiCanvas c;
    size_t n, all = 0;

    open_on(ON_PC);
    ui_report_type(&rep, story);
    CHECK_HAS(page(), story);
    memset(many, 'm', sizeof many - 1);
    ui_report_set_text(&rep, many);
    ui_canvas_init(&c, px, CORNER, CORNER, 1.0f);
    for (w = page(); *w; w += n + (w[n] == ' ')) {
        n = strcspn(w, " ");
        if (strspn(w, "m") != n)
            continue;
        snprintf(line, sizeof line, "%.*s", (int)n, w);
        CHECK(ui_text_width(&c, UI_REGULAR, 16, line) < W - 2 * 56 - 16); /* the box, from its text's left */
        all += n;
    }
    CHECK_INT(all, 2000);
    ui_report_close(&rep);
}

/* A paste from a terminal or a Windows file. */
static void control_characters_are_dropped(void)
{
    open_on(ON_PHONE);
    ui_report_type(&rep, "It\x01 froze\x1B[0m\r\nagain\x08\x07");
    CHECK_STR(rep.text, "It froze[0m\nagain");
    send_it(1);
    CHECK_STR(wrote(got, got_n), "It froze[0m\nagain");
    ui_report_close(&rep);
}

/* The Switch's keyboard gives the whole text back each time. */
static void the_switchs_keyboard(void)
{
    open_on(ON_SWITCH);
    ui_report_set_text(&rep, "It froze");
    ui_report_set_text(&rep, "It froze again");
    send_it(1);
    CHECK_STR(wrote(got, got_n), "It froze again");
    ui_report_close(&rep);
}

/* ---- the confirm page ---- */

static void confirm_names_everything(void)
{
    static const char *const names[] = {"report.txt",        "gdl.log",
                                        "last-run.log",      "gdl.ini",
                                        "netplay-stats.txt", "crash-20261120-101500.txt",
                                        "desync-1234-host.txt"};
    static char shown[8192];
    const char *p;
    size_t i;
    int n = 0;

    open_on(ON_PC);
    ui_report_type(&rep, "n" E_ACUTE SMILE "\"\n");
    CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
    snprintf(shown, sizeof shown, "%s", page());
    CHECK_HAS(shown, "This is what will be sent");
    CHECK_HAS(shown, "Your description (5 characters)");
    CHECK_HAS(shown, "last-run.log 3 KB");
    CHECK_HAS(shown, "Send and open the issue form");
    CHECK_HAS(shown, "Send without GitHub");
    CHECK(!strstr(shown, "notes.txt") && !strstr(shown, "save0"));
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_KEEP);
    ui_report_poll(&rep);
    CHECK_INT(sv.reports, 1);
    /* Each file that went was on the page, with its size. */
    p = manifest(got, got_n);
    for (i = 0; i < sizeof names / sizeof names[0]; i++)
        CHECK_HAS(p, names[i]);
    while ((p = strstr(p, "{\"name\":\"")) != NULL) {
        char name[64], line[128];
        unsigned long size = 0;
        p += 9;
        CHECK(sscanf(p, "%63[^\"]\",\"size\":%lu", name, &size) == 2);
        if (size < 1024)
            snprintf(line, sizeof line, "%s %lu bytes", name, size);
        else
            snprintf(line, sizeof line, "%s %lu KB", name, (size + 512) / 1024);
        CHECK_HAS(shown, line);
        n++;
    }
    CHECK_INT(n, sizeof names / sizeof names[0]);
    ui_report_close(&rep);
}

static void back_keeps_the_text(void)
{
    const char *w;

    open_on(ON_PHONE);
    ui_report_type(&rep, "It froze\non the map");
    CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_DOWN), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_BACK), UI_REP_KEEP);
    w = page();
    CHECK_HAS(w, "What happened?");
    CHECK_HAS(w, "It froze on the map");
    /* Both buttons at once: Back wins, so nothing goes. */
    CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK | UI_REP_B_BACK), UI_REP_KEEP);
    CHECK_INT(rep.step, UI_REP_TYPE);
    CHECK_INT(job.made, 0);
    CHECK_INT(sv.requests, 0);
    CHECK_STR(rep.saved, "");
    send_it(0);
    CHECK_STR(wrote(got, got_n), "It froze\non the map");
    ui_report_close(&rep);
}

/* A crash with nothing to say about it still goes: its files say it. */
static void nothing_typed(void)
{
    open_with(ON_PC, NULL, SERVICE, 1);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
    CHECK_HAS(page(), "Your description (0 characters)");
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_KEEP);
    ui_report_poll(&rep);
    CHECK_INT(rep.step, UI_REP_SENT);
    CHECK_STR(wrote(got, got_n), "");
    CHECK_HAS(rep.url_full, CODE);
    CHECK(!strstr(rep.url_full, "what=") && !strstr(rep.url_full, "title="));
    ui_report_close(&rep);
}

/* ---- after a crash ---- */

static void the_crash_question(void)
{
    static const unsigned no[] = {UI_REP_B_BACK, UI_REP_B_SYSTEM};
    const char *w;
    size_t i;

    for (i = 0; i < sizeof no / sizeof no[0]; i++) {
        open_with(ON_PC, NULL, SERVICE, 1);
        w = page();
        CHECK_HAS(w, "The last run crashed. Report it?");
        CHECK_HAS(w, "nothing is sent unless you say so");
        CHECK_INT(ui_report_input(&rep, UI_REP_B_UP | UI_REP_B_X | UI_REP_B_RIGHT), UI_REP_KEEP);
        CHECK_INT(rep.step, UI_REP_CRASH_ASK);
        CHECK_INT(ui_report_input(&rep, no[i]), UI_REP_CLOSE);
        ui_report_poll(&rep);
        ui_report_close(&rep);
        CHECK_INT(job.made, 0);
        CHECK_INT(sv.requests, 0);
        CHECK_STR(rep.saved, "");
    }
    /* Yes: the text first, and the issue form learns where it came from. */
    open_with(ON_PC, NULL, SERVICE, 1);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_KEEP);
    CHECK_HAS(page(), "What happened?");
    CHECK_INT(sv.requests, 0);
    ui_report_type(&rep, "It closed");
    send_it(0);
    CHECK_HAS(rep.url_full, "source=crash-prompt");
    ui_report_close(&rep);
    open_on(ON_PC);
    CHECK_HAS(page(), "What happened?");
    send_it(0);
    CHECK(rep.url_full[0] && !strstr(rep.url_full, "crash-prompt"));
    ui_report_close(&rep);
}

/* ---- it can't be sent ---- */

static void kept_when_it_cant_go(void)
{
    static const Trouble all[] = {
        {"there is no network", 1, 0, 0, NULL, 0, NULL, "couldn't be reached"},
        {"the upload breaks off", 0, 1, 0, NULL, 0, NULL, "The report didn't go (the cable is out)"},
        {"it is too many to ask", 0, 0, 429, "{\"error\":\"too many reports from here, try again later\"}", 0, NULL,
         "too many reports from here, try again later"},
        {"it is too many to send", 0, 0, 0, NULL, 429,
         "{\"error\":\"too many reports from here, try again later\"}",
         "too many reports from here, try again later"},
        {"reports are off there", 0, 0, 503, "{\"error\":\"reports are off\"}", 0, NULL,
         "isn't taking reports right now"},
        {"reports were just turned off", 0, 0, 0, NULL, 503, "{\"error\":\"reports are off\"}",
         "isn't taking reports right now"},
        {"it is refused", 0, 0, 0, NULL, 413, "{\"error\":\"the report is too big\"}", "the report is too big"},
        {"the server is broken", 0, 0, 0, NULL, 502, "<html>Bad gateway</html>", "HTTP 502"},
        {"a hotel's sign-in page answers", 0, 0, 200, "<html>Sign in for Wi-Fi</html>", 0, NULL,
         "The report service"},
        {"it asks for years of work", 0, 0, 200, "{\"challenge\":\"" CHALLENGE "\",\"bits\":60}", 0, NULL,
         "The report service"},
        {"it answers without a code", 0, 0, 0, NULL, 200, "{\"ok\":true}", "The report service"},
        {"it answers with no report's code", 0, 0, 0, NULL, 200, "{\"code\":\"file:///etc/passwd\"}",
         "The report service"},
    };
    size_t i;

    for (i = 0; i < sizeof all / sizeof all[0]; i++) {
        int before = lt_failures;
        open_on(i % 2 ? ON_PC : ON_SWITCH);
        sv.t = all[i];
        ui_report_type(&rep, "It froze\n\"again\" " SMILE);
        send_it((int)(i / 2) % 2);
        check_kept(all[i].says, "It froze\n\"again\" " SMILE);
        ui_report_close(&rep);
        if (lt_failures != before)
            fprintf(stderr, "  (when %s)\n", all[i].when);
    }
}

/* [report] url = off, and a build without HTTP: nothing is even tried. */
static void sending_is_off(void)
{
    open_with(ON_PC, NULL, "off", 0);
    ui_report_type(&rep, "Not online");
    send_it(0);
    CHECK_INT(sv.requests, 0);
    check_kept("Sending reports is off in this game's settings.", "Not online");
    ui_report_close(&rep);

    open_on(ON_SWITCH);
    sv.no_http = 1;
    ui_report_type(&rep, "No HTTP");
    send_it(1);
    CHECK_INT(sv.requests, 0);
    check_kept("can't send over the internet", "No HTTP");
    ui_report_close(&rep);
}

/* The settings folder can't be written: the page doesn't name a file that
 * isn't there. */
static void cant_be_saved_either(void)
{
    const char *w;

    open_on(ON_PC);
    sv.t.down = 1;
    lt_remove(save_dir);
    lt_write(save_dir, "a file, not a folder");
    ui_report_type(&rep, "It froze");
    send_it(0);
    CHECK_INT(rep.step, UI_REP_SAVED);
    w = page();
    CHECK_HAS(w, "The report wasn't sent");
    CHECK_HAS(w, "couldn't be reached");
    CHECK_HAS(w, "It couldn't be saved either: free some space on this device");
    CHECK(!strstr(w, "It was saved as:") && !strstr(w, ".lur"));
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_CLOSE);
    ui_report_close(&rep);
}

/* The width of what was drawn after one text and before another. */
static float width_between(const char *w, const char *after, const char *before, int face, float size)
{
    static char line[2000];
    const char *a = strstr(w, after), *b = a ? strstr(a, before) : NULL;
    UiCanvas c;

    CHECK(a && b);
    if (!a || !b)
        return 0;
    a += strlen(after);
    snprintf(line, sizeof line, "%.*s", (int)(b - a), a);
    ui_canvas_init(&c, px, CORNER, CORNER, 1.0f);
    return ui_text_width(&c, face, size, line);
}

/* A long reason and a long path end inside the page, the path cut in its
 * middle, so the file's name can be read. */
static void long_lines_fit(void)
{
    const char *w;

    open_on(ON_PC);
    snprintf(rep.save_dir, sizeof rep.save_dir, "%s/a-folder-with-a-name-that-goes-on-and-on-and-on-and-on", save_dir);
    lt_mkdirs(rep.save_dir);
    sv.t.status2 = 500;
    sv.t.body2 = "{\"error\":\"a reason that takes the whole width of the page, and then goes on for a good while "
                 "after that, because somebody wanted to be very exact about what it was that went wrong\"}";
    send_it(0);
    w = page();
    CHECK_HAS(w, "The report service said: a reason that takes the whole width");
    CHECK(width_between(w, "The report wasn't sent ", " It was saved as:", UI_REGULAR, 15) <= W - 2 * 56);
    CHECK(width_between(w, "It was saved as: ", " Try again later", UI_BOLD, 14) <= W - 2 * 56);
    CHECK_HAS(w, strrchr(rep.saved, '/') ? strrchr(rep.saved, '/') : "?");
    ui_report_close(&rep);
}

/* ---- while it is sending ---- */

static void pressed_twice(void)
{
    /* In the same frame, and on the frames until it is through. */
    open_on(ON_PC);
    job.hold = 1;
    ui_report_type(&rep, "Once");
    CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_KEEP);
    ui_report_poll(&rep);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
    ui_report_poll(&rep);
    CHECK_INT(rep.step, UI_REP_SENDING);
    CHECK_HAS(page(), "Sending the report");
    CHECK_INT(job.made, 1);
    finish_send();
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_KEEP); /* before the page changes */
    ui_report_poll(&rep);
    CHECK_INT(rep.step, UI_REP_SENT);
    CHECK_INT(job.made, 1);
    CHECK_INT(sv.reports, 1);
    CHECK_INT(sv.requests, 2);
    CHECK_STR(wrote(got, got_n), "Once");
    ui_report_close(&rep);
}

static void back_while_sending(void)
{
    open_on(ON_PHONE);
    job.hold = 1;
    ui_report_type(&rep, "Slow");
    send_it(0);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_BACK), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_SYSTEM), UI_REP_KEEP);
    ui_report_poll(&rep);
    CHECK_HAS(page(), "Sending");
    finish_send();
    ui_report_poll(&rep);
    CHECK_HAS(page(), CODE);
    CHECK_INT(sv.reports, 1);
    ui_report_close(&rep);
}

/* The window closed while it sends: the thread is stopped and waited for
 * before the report goes away, and their text is in a file. */
static void closed_while_sending(void)
{
    size_t n;
    const char *b;

    open_on(ON_LAUNCHER);
    job.hold = 1;
    sv.bits = 12;
    CHECK(!gdl_report_pow_ok(CHALLENGE, 0, sv.bits)); /* it takes a while */
    ui_report_type(&rep, "Closed too soon");
    send_it(0);
    CHECK_INT(rep.step, UI_REP_SENDING);
    ui_report_close(&rep);
    CHECK_INT(job.waited, 1);
    CHECK_INT(sv.reports, 0);
    b = lt_read_bytes(rep.saved, &n);
    CHECK_STR(wrote((const unsigned char *)b, n), "Closed too soon");
    ui_report_close(&rep); /* again does nothing */
    CHECK_INT(job.waited, 1);

    /* The next one is as good as new. */
    open_on(ON_LAUNCHER);
    ui_report_type(&rep, "Again");
    send_it(0);
    CHECK_INT(rep.step, UI_REP_SENT);
    CHECK_STR(wrote(got, got_n), "Again");
    ui_report_close(&rep);
}

/* ---- sent ---- */

#define FORM "https://github.com/trailerparktycoon/Legacy-Unbound/issues/new?"

static void sent_with_the_issue_form(void)
{
    const char *w;

    open_on(ON_PC);
    ui_report_type(&rep, "It froze");
    send_it(0);
    w = page();
    CHECK_HAS(w, CODE);
    CHECK_HAS(w, "X Open in the browser");
    CHECK_INT(ui_report_input(&rep, UI_REP_B_X), UI_REP_OPEN_URL);
    CHECK(strncmp(rep.url_full, FORM, sizeof FORM - 1) == 0);
    CHECK_HAS(rep.url_full, "report=" CODE);
    CHECK_HAS(rep.url_full, "what=It%20froze");
    CHECK(strncmp(rep.url_qr, FORM, sizeof FORM - 1) == 0);
    CHECK_HAS(rep.url_qr, "report=" CODE);
    CHECK(!strstr(rep.url_qr, "what="));
    CHECK_STR(rep.saved, "");
    /* The link can be opened again, and Done leaves. */
    CHECK_INT(ui_report_input(&rep, UI_REP_B_X), UI_REP_OPEN_URL);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_OK), UI_REP_CLOSE);
    ui_report_close(&rep);

    /* The launcher opens it itself, so it says so. */
    open_on(ON_LAUNCHER);
    send_it(0);
    w = page();
    CHECK_HAS(w, CODE);
    CHECK_HAS(w, "The form is open in your browser.");
    CHECK_HAS(w, "Open the form again");
    ui_report_close(&rep);
}

/* The QR code as a phone sees it from across the room: black on white in a
 * white edge, even squares, and in it the link, not only the code. */
static void the_qr_code(void)
{
    static uint32_t all[W * H];
    static unsigned char form[GDL_REPORT_QR_MAX * GDL_REPORT_QR_MAX];
    const uint32_t white = UI_RGB(255, 255, 255);
    int n, at = 0, side = 0, cell, x, y, wrong = 0;
    UiCanvas c;

    open_on(ON_SWITCH);
    ui_report_type(&rep, "It froze");
    send_it(0);
    ui_canvas_init(&c, all, W, H, 1.0f);
    ui_report_draw(&c, &rep, W, H);
    n = gdl_report_qr(rep.url_qr, form);
    ui_report_close(&rep);
    while (at < W * H && all[at] != white)
        at++;
    while (at + side < W * H && all[at + side] == white)
        side++;
    cell = side / (n + 8); /* 4 empty ones on each side */
    CHECK(n > 0 && cell >= 2 && cell * (n + 8) == side && at / W + side <= H);
    if (cell < 2 || at / W + side > H)
        return;
    for (y = -4; y < n + 4; y++)
        for (x = -4; x < n + 4; x++) {
            int dark = x >= 0 && y >= 0 && x < n && y < n && form[y * n + x];
            uint32_t px1 = all[at + ((y + 4) * cell + cell / 2) * W + (x + 4) * cell + cell / 2];
            wrong += px1 != (dark ? UI_RGB(0, 0, 0) : white);
        }
    CHECK_INT(wrong, 0);
}

static void sent_without_github(void)
{
    const char *w;

    open_with(ON_LAUNCHER, NULL, SERVICE "/", 0); /* as typed into gdl.ini */
    ui_report_type(&rep, "Between us");
    send_it(1);
    CHECK_INT(sv.reports, 1);
    w = page();
    CHECK_HAS(w, "Sent, privately");
    CHECK_HAS(w, CODE);
    CHECK(!strstr(w, "github.com") && !strstr(w, "browser") && !strstr(w, "Open the form"));
    CHECK_INT(rep.github, 0); /* the launcher opens the form when it is set */
    CHECK_INT(ui_report_input(&rep, UI_REP_B_X), UI_REP_KEEP);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_BACK), UI_REP_CLOSE);
    ui_report_close(&rep);
}

/* Whatever the service answers, the link is the issue form's. */
static void an_odd_code(void)
{
    open_on(ON_PC);
    sv.code = "LU-<b> &template=x#y";
    ui_report_type(&rep, "It froze");
    send_it(0);
    CHECK_INT(rep.step, UI_REP_SENT);
    CHECK_INT(ui_report_input(&rep, UI_REP_B_X), UI_REP_OPEN_URL);
    CHECK(strncmp(rep.url_full, FORM, sizeof FORM - 1) == 0);
    CHECK(!strpbrk(rep.url_full, " <>#\"") && !strstr(rep.url_full, "&template=x"));
    ui_report_close(&rep);
}

/* Each way of choosing on the confirm page, from the other choice. */
static void choosing(void)
{
    static const struct {
        unsigned other, press;
        const char *page;
    } way[] = {{UI_REP_B_UP, UI_REP_B_DOWN, "Sent, privately"},
               {UI_REP_B_LEFT, UI_REP_B_RIGHT, "Sent, privately"},
               {UI_REP_B_DOWN, UI_REP_B_UP, "Sent. Now the issue form"},
               {UI_REP_B_RIGHT, UI_REP_B_LEFT, "Sent. Now the issue form"}};
    size_t i;

    for (i = 0; i < sizeof way / sizeof way[0]; i++) {
        open_on(ON_PHONE);
        CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
        CHECK_INT(ui_report_input(&rep, way[i].other), UI_REP_KEEP);
        CHECK_INT(ui_report_input(&rep, way[i].press), UI_REP_KEEP);
        CHECK_INT(sv.requests, 0);
        CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
        ui_report_poll(&rep);
        CHECK_HAS(page(), way[i].page);
        ui_report_close(&rep);
    }
}

/* ---- the mouse ---- */

/* All round each button and box, and on the empty page. */
static void clicks_beside(int buttons)
{
    int i, step = rep.step, choice = rep.choice, requests = sv.requests;

    draw();
    CHECK_INT(rep.nhits, buttons);
    for (i = 0; i < rep.nhits; i++) {
        float x = rep.hits[i].x, y = rep.hits[i].y, w = rep.hits[i].w, h = rep.hits[i].h;
        CHECK_INT(ui_report_click(&rep, x - 1, y + h / 2), UI_REP_KEEP);
        CHECK_INT(ui_report_click(&rep, x + w + 1, y + h / 2), UI_REP_KEEP);
        CHECK_INT(ui_report_click(&rep, x + w / 2, y - 1), UI_REP_KEEP);
        CHECK_INT(ui_report_click(&rep, x + w / 2, y + h + 1), UI_REP_KEEP);
    }
    CHECK_INT(ui_report_click(&rep, W / 2, 60), UI_REP_KEEP);
    CHECK_INT(ui_report_click(&rep, 0, 0), UI_REP_KEEP);
    CHECK_INT(rep.step, step);
    CHECK_INT(rep.choice, choice);
    CHECK_INT(sv.requests, requests);
}

static void with_the_mouse(void)
{
    int box;

    for (box = 0; box < 2; box++) {
        open_with(ON_LAUNCHER, NULL, SERVICE, 1);
        clicks_beside(2);
        CHECK_INT(click(UI_REP_B_OK), UI_REP_KEEP); /* Report it */
        CHECK_INT(rep.step, UI_REP_TYPE);
        ui_report_type(&rep, "It froze");
        clicks_beside(2);
        CHECK_INT(click(UI_REP_B_START), UI_REP_KEEP); /* Next */
        CHECK_INT(rep.step, UI_REP_CONFIRM);
        clicks_beside(3);
        CHECK_INT(click(UI_REP_B_BACK), UI_REP_KEEP);
        CHECK_INT(rep.step, UI_REP_TYPE);
        CHECK_INT(click(UI_REP_B_START), UI_REP_KEEP);
        CHECK_INT(sv.requests, 0);
        /* The upper box is the issue form's, whichever was chosen before. */
        draw();
        CHECK(rep.hits[0].what == UI_REP_B_UP && rep.hits[1].what == UI_REP_B_DOWN &&
              rep.hits[0].y < rep.hits[1].y);
        ui_report_input(&rep, box ? UI_REP_B_UP : UI_REP_B_DOWN);
        CHECK_INT(click(box ? UI_REP_B_DOWN : UI_REP_B_UP), UI_REP_KEEP);
        ui_report_poll(&rep);
        CHECK_INT(rep.step, UI_REP_SENT);
        CHECK_INT(sv.reports, 1);
        CHECK_HAS(page(), box ? "Sent, privately" : "Sent. Now the issue form");
        clicks_beside(box ? 1 : 2);
        if (!box)
            CHECK_INT(click(UI_REP_B_X), UI_REP_OPEN_URL);
        CHECK_INT(click(UI_REP_B_OK), UI_REP_CLOSE);
        ui_report_close(&rep);
    }
    open_with(ON_LAUNCHER, NULL, SERVICE, 1);
    CHECK_INT(click(UI_REP_B_BACK), UI_REP_CLOSE); /* Not now */
    ui_report_close(&rep);
}

/* A double click on a box, both before the page is drawn again. */
static void a_double_click(void)
{
    float x, y;

    open_on(ON_LAUNCHER);
    job.hold = 1;
    ui_report_type(&rep, "Twice");
    CHECK_INT(ui_report_input(&rep, UI_REP_B_START), UI_REP_KEEP);
    find(UI_REP_B_DOWN, &x, &y);
    CHECK_INT(ui_report_click(&rep, x, y), UI_REP_KEEP);
    CHECK_INT(ui_report_click(&rep, x, y), UI_REP_KEEP);
    clicks_beside(0); /* while it sends there is nothing to click */
    CHECK_INT(ui_report_click(&rep, x, y), UI_REP_KEEP);
    finish_send();
    ui_report_poll(&rep);
    CHECK_INT(rep.step, UI_REP_SENT);
    CHECK_INT(job.made, 1);
    CHECK_INT(sv.reports, 1);
    ui_report_close(&rep);
}

/* ---- the words for each machine ---- */

static void buttons_names(void)
{
    static const struct {
        int where;
        const char *ask, *type, *confirm, *done;
    } b[] = {{ON_PC, "A Report it B Not now", "START Next", "A Send B Back", "A Done"},
             {ON_PHONE, "A Report it B Not now", "A Type START Next B Cancel", "A Send B Back", "A Done"},
             {ON_SWITCH, "B Report it A Not now", "B Type + Next A Cancel", "B Send A Back", "B Done"}};
    size_t i;

    for (i = 0; i < sizeof b / sizeof b[0]; i++) {
        open_with(b[i].where, NULL, SERVICE, 1);
        CHECK_HAS(page(), b[i].ask);
        ui_report_input(&rep, UI_REP_B_OK);
        CHECK_HAS(page(), b[i].type);
        ui_report_input(&rep, UI_REP_B_START);
        CHECK_HAS(page(), b[i].confirm);
        ui_report_input(&rep, UI_REP_B_OK);
        ui_report_poll(&rep);
        CHECK_HAS(page(), b[i].done);
        ui_report_close(&rep);
    }
}

static void how_to_type(void)
{
    const char *w;

    open_on(ON_PC);
    w = page();
    CHECK_HAS(w, "Shift+Enter starts a new line.");
    CHECK_HAS(w, "Enter Next Esc Cancel");
    CHECK(!strstr(w, "STEAM") && !strstr(w, "Tap here"));
    ui_report_type(&rep, "x");
    CHECK_HAS(page(), "Esc Stop typing");
    ui_report_close(&rep);

    open_on(ON_DECK);
    CHECK_HAS(page(), "STEAM + X brings up the keyboard");
    ui_report_close(&rep);

    open_on(ON_LAUNCHER);
    w = page();
    CHECK_HAS(w, "Next Cancel");
    CHECK(!strstr(w, "Esc ") && !strstr(w, "START"));
    ui_report_close(&rep);

    open_on(ON_PHONE);
    w = page();
    CHECK_HAS(w, "Tap here or press the button below to type.");
    CHECK_HAS(w, "Next goes on");
    CHECK(!strstr(w, "Shift+Enter") && !strstr(w, "500 characters"));
    ui_report_close(&rep);

    open_on(ON_SWITCH);
    w = page();
    CHECK_HAS(w, "Tap here or press the button below to type.");
    CHECK_HAS(w, "500 characters at a time");
    CHECK(!strstr(w, "Shift+Enter"));
    ui_report_close(&rep);
}

/* ---- the run's own log ---- */

/* GDL_LOG's file goes as gdl.log, whatever its name; of a long one, the end,
 * where the trouble is. */
static void the_log_that_was_named(void)
{
    static char lines[(4 << 20) + (64 << 10)]; /* only the last 4 MB are read */
    size_t n = 0;
    int i;

    lt_remove(lt_path("run-files/gdl.log"));
    lt_write(lt_path("elsewhere/today.txt"), "gdl: a short run\n");
    open_with(ON_PC, lt_path("elsewhere/today.txt"), SERVICE, 0);
    ui_report_input(&rep, UI_REP_B_START);
    CHECK_HAS(page(), "gdl.log 17 bytes");
    ui_report_close(&rep);

    while (n + 64 < sizeof lines)
        n += (size_t)snprintf(lines + n, sizeof lines - n, "gdl: one more line of a very long run\n");
    n += (size_t)snprintf(lines + n, sizeof lines - n, "gdl: then it broke\n");
    lt_write_bytes(lt_path("elsewhere/long.txt"), lines, n);
    open_with(ON_PC, lt_path("elsewhere/long.txt"), SERVICE, 0);
    for (i = 0; i < rep.rep.nfiles && strcmp(rep.rep.files[i].name, "gdl.log"); i++)
        ;
    CHECK(i < rep.rep.nfiles);
    if (i < rep.rep.nfiles)
        CHECK(strstr(rep.rep.files[i].data, "gdl: then it broke\n") != NULL);
    ui_report_close(&rep);

    /* A log that isn't there is no trouble. */
    open_with(ON_PC, lt_path("elsewhere/none.txt"), SERVICE, 0);
    ui_report_type(&rep, "No log");
    send_it(1);
    CHECK_STR(wrote(got, got_n), "No log");
    CHECK(!strstr(manifest(got, got_n), "gdl.log"));
    ui_report_close(&rep);
}

static void make_run_files(void)
{
    static char log[3072 + 1];

    memset(log, 'x', sizeof log - 1);
    lt_write(lt_path("run-files/gdl.log"), "gdl: the log\n");
    lt_write(lt_path("run-files/last-run.log"), log);
    lt_write(lt_path("run-files/gdl.ini"), "[video]\nfullscreen = 1\n");
    lt_write(lt_path("run-files/netplay-stats.txt"), "frames 100\n");
    lt_write(lt_path("run-files/crash-20261120-101500.txt"), "gdl: crash: access violation\n");
    lt_write(lt_path("run-files/desync-1234-host.txt"), "frame 1234\n");
    lt_write(lt_path("run-files/notes.txt"), "the player's own\n");
    lt_write(lt_path("run-files/save0.sav"), "a save\n");
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "report_page");
    /* No name or home folder to replace, so the files are the same on every
     * computer. */
    lt_setenv("USERNAME", NULL);
    lt_setenv("USER", NULL);
    lt_setenv("LOGNAME", NULL);
    lt_setenv("USERPROFILE", NULL);
    lt_setenv("HOME", NULL);
    lt_setenv("GDL_REPORT_FILL", NULL);
    lt_words_init();
    CHECK(ui_font_init() == 0);
    make_run_files();

    typed_is_what_arrives();
    the_limit();
    rubbing_out();
    stays_in_the_box();
    control_characters_are_dropped();
    the_switchs_keyboard();
    confirm_names_everything();
    back_keeps_the_text();
    nothing_typed();
    the_crash_question();
    kept_when_it_cant_go();
    sending_is_off();
    cant_be_saved_either();
    long_lines_fit();
    pressed_twice();
    back_while_sending();
    closed_while_sending();
    sent_with_the_issue_form();
    the_qr_code();
    sent_without_github();
    an_odd_code();
    choosing();
    with_the_mouse();
    a_double_click();
    buttons_names();
    how_to_type();
    the_log_that_was_named();
    return lt_end("report_page");
}
