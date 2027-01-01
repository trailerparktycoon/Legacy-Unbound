/* Cross-save's requests (src/report/sync_net.c, docs/cross-save.md): what goes
 * to the service, and what each answer means to a sync. The difference that
 * matters most is between "the service has no saves for this key", which turns
 * Sync off on this device (launcher/saves_sync.c), and every other failure,
 * which must leave the saves and the key alone until the next time.
 *
 * No network: the service is fake_http.h, its answers the real service's
 * (server/report/sync.go). test_sync.c has the codes, the state file and the
 * decision between sending and taking. */
#include "fake_http.h"
#include "gdl_report.h"
#include "gdl_sync.h"

#define URL "https://sync.example"
#define KEY "8D2KXQ7MNP4RT0VW3YZ6"
#define KEY_TYPED "8d2kx-q7mnp 4rtov-w3yz6" /* o for 0, as a player types it */
#define CODE "K7QM3XRA"
#define CODE_TYPED "k7qm-3xra"
/* What an answer that isn't the service's is said to be. */
#define NOT_OURS(status)                                                                                  \
    "The answer (HTTP " status ") didn't come from the cross-save service. If this network has a sign-in " \
    "page, sign in there first, then try again."
#define UNREAD NOT_OURS("200")

static const char saves[] = "LUS1 a player's saves";
static char err[600];

/* The next requests' answers, with X-LU-Revision (or NULL) on each. */
static void service(Answer first, Answer rest, const char *revision)
{
    answers[0] = first;
    answers[1] = rest;
    answer_header = revision;
    nasked = 0;
    memset(asked, 0, sizeof asked);
    snprintf(err, sizeof err, "left over");
}

/* ---- the calls, one shape for all of them ----------------------------- */

typedef struct Got {
    int r;
    unsigned char *lus;
    size_t n;
    long long rev, expires;
    char code[GDL_SYNC_CODE + 1], key[GDL_SYNC_KEY + 1];
} Got;

enum { UPLOAD, DOWNLOAD, DELETE_CODE, PUSH, PULL, FORGET, PAIR, PAIRED, CALLS };

static Got call(int what, const char *url, const char *typed, volatile int *cancel)
{
    Got g;

    memset(&g, 0, sizeof g);
    switch (what) {
    case UPLOAD:
        g.r = gdl_sync_upload(url, saves, sizeof saves, g.code, &g.expires, cancel, err, sizeof err);
        break;
    case DOWNLOAD:
        g.r = gdl_sync_download(url, typed, &g.lus, &g.n, err, sizeof err);
        break;
    case DELETE_CODE:
        g.r = gdl_sync_delete(url, typed, err, sizeof err);
        break;
    case PUSH:
        g.r = gdl_sync_push(url, typed, 7, saves, sizeof saves, &g.rev, &g.lus, &g.n, err, sizeof err);
        break;
    case PULL:
        g.r = gdl_sync_pull(url, typed, &g.lus, &g.n, &g.rev, err, sizeof err);
        break;
    case FORGET:
        g.r = gdl_sync_forget(url, typed, err, sizeof err);
        break;
    case PAIR:
        g.r = gdl_sync_pair(url, typed, g.code, &g.expires, cancel, err, sizeof err);
        break;
    default:
        g.r = gdl_sync_paired(url, typed, g.key, err, sizeof err);
        break;
    }
    return g;
}

/* What a player types for each call: a code, a sync key, or nothing. */
static const char *typed_for(int what)
{
    return what == PUSH || what == PULL || what == FORGET || what == PAIR ? KEY_TYPED : CODE_TYPED;
}

/* ---- the checks ------------------------------------------------------- */

/* GDL_SYNC_URL, [sync] url, the report service's, the project's. Turning
 * reports off doesn't turn cross-save off. */
static void test_where(void)
{
    test_env("GDL_REPORT_URL", "");
    test_env("GDL_SYNC_URL", "");
    CHECK(says(gdl_sync_url("", ""), GDL_REPORT_DEFAULT_URL));
    CHECK(says(gdl_sync_url(NULL, NULL), GDL_REPORT_DEFAULT_URL));
    CHECK(says(gdl_sync_url("", "https://mine.example"), "https://mine.example"));
    CHECK(says(gdl_sync_url("", "off"), GDL_REPORT_DEFAULT_URL));
    CHECK(says(gdl_sync_url("https://a.example", "https://mine.example"), "https://a.example"));
    CHECK(says(gdl_sync_url("off", "https://mine.example"), "off"));
    test_env("GDL_SYNC_URL", "https://test.example");
    CHECK(says(gdl_sync_url("off", ""), "https://test.example"));
    test_env("GDL_SYNC_URL", "");
}

/* Nothing is asked of anyone with cross-save off, without HTTP, or for a code
 * or key that can't be one. */
static void test_not_asked(void)
{
    static const char *const off[] = {"off", "", NULL};
    static const char *const wrong[CALLS] = {
        NULL, "A code is 8 letters and numbers.", "A code is 8 letters and numbers.",
        "A sync key is 20 letters and numbers.", "A sync key is 20 letters and numbers.",
        "A sync key is 20 letters and numbers.", "A sync key is 20 letters and numbers.",
        "A pairing code is 8 letters and numbers.",
    };

    for (int c = 0; c < CALLS; c++) {
        for (int i = 0; i < 3; i++) {
            service((Answer){200, CHALLENGE}, (Answer){200, "{}"}, "7");
            CHECK(call(c, off[i], typed_for(c), NULL).r == GDL_SYNC_OFF);
            CHECK(says(err, "Cross-save is off in this game's settings."));
            CHECK(nasked == 0);
        }
        http_here = 0;
        service((Answer){200, CHALLENGE}, (Answer){200, "{}"}, "7");
        CHECK(call(c, URL, typed_for(c), NULL).r == GDL_SYNC_FAILED);
        CHECK(says(err, "This build can't reach the internet."));
        CHECK(nasked == 0);
        http_here = 1;
        if (wrong[c]) { /* one symbol short */
            char s[40];
            snprintf(s, sizeof s, "%s", typed_for(c));
            s[strlen(s) - 1] = 0;
            service((Answer){200, CHALLENGE}, (Answer){200, "{}"}, "7");
            CHECK(call(c, URL, s, NULL).r == GDL_SYNC_NONE);
            CHECK(says(err, wrong[c]));
            CHECK(nasked == 0);
        }
    }
}

/* Each request that works: what the service is sent, what the game gets. */
static void test_requests(void)
{
    static const char proof[] = "X-LU-Challenge: 00112233445566778899aabbccddeeff\r\nX-LU-Nonce: ";
    Got g;

    /* A sync at the start screen: the saves and their revision. */
    service((Answer){200, saves}, (Answer){0, ""}, "7");
    g = call(PULL, URL "/", KEY_TYPED, NULL);
    CHECK(g.r == GDL_SYNC_OK && g.rev == 7 && g.n == strlen(saves) && g.lus && memcmp(g.lus, saves, g.n) == 0);
    CHECK(err[0] == 0);
    free(g.lus);
    CHECK(nasked == 1 && says(asked[0].method, "GET") && says(asked[0].url, URL "/v1/key/" KEY));
    CHECK(says(asked[0].want, "X-LU-Revision") && !asked[0].had_data && asked[0].max == GDL_SYNC_BODY_MAX);

    /* And at exit: from the revision it had, so the service can tell that
     * another device came first. */
    service((Answer){200, "{\"revision\":8}\n"}, (Answer){0, ""}, NULL);
    g = call(PUSH, URL, KEY_TYPED, NULL);
    CHECK(g.r == GDL_SYNC_OK && g.rev == 8 && g.lus == NULL);
    CHECK(nasked == 1 && says(asked[0].method, "PUT") && says(asked[0].url, URL "/v1/key/" KEY));
    CHECK(says(asked[0].headers, "Content-Type: application/octet-stream\r\nIf-Match: 7\r\n"));
    CHECK(asked[0].n == sizeof saves && memcmp(asked[0].data, saves, sizeof saves) == 0);

    /* Another device came first: its saves, to choose from or merge. */
    service((Answer){409, "LUS1 the other device's"}, (Answer){0, ""}, "9");
    g = call(PUSH, URL, KEY_TYPED, NULL);
    CHECK(g.r == GDL_SYNC_STALE && g.rev == 9 && g.lus && says((char *)g.lus, "LUS1 the other device's"));
    CHECK(g.n == strlen("LUS1 the other device's"));
    CHECK(says(err, "Another device changed these saves since this one last synced."));
    free(g.lus);
    { /* a caller that doesn't want them */
        long long rev = 0;
        service((Answer){409, "LUS1 the other device's"}, (Answer){0, ""}, "9");
        CHECK(gdl_sync_push(URL, KEY, 7, saves, sizeof saves, &rev, NULL, NULL, err, sizeof err) == GDL_SYNC_STALE);
        CHECK(rev == 9);
    }

    /* Sync off, the service's copy deleted. */
    service((Answer){204, ""}, (Answer){0, ""}, NULL);
    CHECK(call(FORGET, URL, KEY_TYPED, NULL).r == GDL_SYNC_OK);
    CHECK(nasked == 1 && says(asked[0].method, "DELETE") && says(asked[0].url, URL "/v1/key/" KEY));

    /* A one-off code. */
    service((Answer){200, CHALLENGE}, (Answer){200, "{\"code\":\"" CODE "\",\"expires\":1798761600}\n"}, NULL);
    g = call(UPLOAD, URL, NULL, NULL);
    CHECK(g.r == GDL_SYNC_OK && says(g.code, CODE) && g.expires == 1798761600LL);
    CHECK(nasked == 2 && says(asked[0].url, URL "/v1/challenge") && !asked[0].had_data && !asked[0].had_headers);
    CHECK(says(asked[1].method, "POST") && says(asked[1].url, URL "/v1/sync"));
    CHECK(strncmp(asked[1].headers, proof, sizeof proof - 1) == 0);
    CHECK(strstr(asked[1].headers, "\r\nContent-Type: application/octet-stream\r\n") != NULL);
    CHECK(asked[1].n == sizeof saves && memcmp(asked[1].data, saves, sizeof saves) == 0);
    service((Answer){200, saves}, (Answer){0, ""}, NULL);
    g = call(DOWNLOAD, URL, CODE_TYPED, NULL);
    CHECK(g.r == GDL_SYNC_OK && g.lus && says((char *)g.lus, saves));
    free(g.lus);
    CHECK(says(asked[0].method, "GET") && says(asked[0].url, URL "/v1/sync/" CODE));
    service((Answer){204, ""}, (Answer){0, ""}, NULL);
    CHECK(call(DELETE_CODE, URL, CODE_TYPED, NULL).r == GDL_SYNC_OK);
    CHECK(says(asked[0].method, "DELETE") && says(asked[0].url, URL "/v1/sync/" CODE));

    /* A pairing code, and the key it brings to the other device. */
    service((Answer){200, CHALLENGE}, (Answer){200, "{\"code\":\"" CODE "\",\"expires\":1798761600}\n"}, NULL);
    g = call(PAIR, URL, KEY_TYPED, NULL);
    CHECK(g.r == GDL_SYNC_OK && says(g.code, CODE) && g.expires == 1798761600LL);
    CHECK(nasked == 2 && says(asked[1].method, "POST") && says(asked[1].url, URL "/v1/pair"));
    CHECK(strncmp(asked[1].headers, proof, sizeof proof - 1) == 0);
    CHECK(says(asked[1].data, "{\"key\":\"" KEY "\"}") && asked[1].n == strlen(asked[1].data));
    service((Answer){200, "{\"key\":\"" KEY "\"}\n"}, (Answer){0, ""}, NULL);
    g = call(PAIRED, URL, CODE_TYPED, NULL);
    CHECK(g.r == GDL_SYNC_OK && says(g.key, KEY));
    CHECK(says(asked[0].method, "GET") && says(asked[0].url, URL "/v1/pair/" CODE));
}

/* Each answer that isn't the one wanted. Only the service's own "no such key"
 * is NONE: a sync that got NONE for a login page or a service that is down
 * would forget the player's key. */
static void test_failures(void)
{
    static const struct {
        Answer a;
        int want;
        const char *line;
    } way[] = {
        {{404, SAID("no saves for that sync key")}, GDL_SYNC_NONE, "No saves for that sync key."},
        {{0, "no answer from sync.example (error 12029)"}, GDL_SYNC_FAILED,
         "The cross-save service couldn't be reached (no answer from sync.example (error 12029))."},
        {{503, SAID("cross-save is off")}, GDL_SYNC_OFF, "The cross-save service is off right now."},
        {{503, SAID("busy, try again in a minute")}, GDL_SYNC_FAILED,
         "The service said: busy, try again in a minute."},
        {{429, SAID("too many wrong codes from here, try again in an hour")}, GDL_SYNC_FAILED,
         "The service said: too many wrong codes from here, try again in an hour."},
        {{413, SAID("too big for a saves file")}, GDL_SYNC_FAILED, "The service said: too big for a saves file."},
        {{507, SAID("the service is full, try again later")}, GDL_SYNC_FAILED,
         "The service said: the service is full, try again later."},
        {{400, SAID("send {\\\"key\\\": \\\"...\\\"}")}, GDL_SYNC_FAILED,
         "The service said: send {\"key\": \"...\"}."},
        {{502, "<h1>Bad Gateway</h1>"}, GDL_SYNC_FAILED, NOT_OURS("502")},
        {{503, ""}, GDL_SYNC_FAILED, NOT_OURS("503")},
        {{302, ""}, GDL_SYNC_FAILED, NOT_OURS("302")},
        {{511, PAGE}, GDL_SYNC_FAILED, NOT_OURS("511")},
    };

    for (int c = 0; c < CALLS; c++)
        for (size_t i = 0; i < sizeof way / sizeof way[0]; i++) {
            int before = failures, first = c == UPLOAD || c == PAIR;
            Got g;
            service(first ? (Answer){200, CHALLENGE} : way[i].a, way[i].a, NULL);
            g = call(c, URL, typed_for(c), NULL);
            CHECK(g.r == way[i].want);
            CHECK(says(err, way[i].line));
            CHECK(g.lus == NULL && g.n == 0 && g.code[0] == 0 && g.key[0] == 0);
            CHECK(nasked == (first ? 2 : 1));
            if (first) { /* the same words at the first step, and nothing after it */
                service(way[i].a, (Answer){200, "{\"code\":\"" CODE "\"}"}, NULL);
                g = call(c, URL, typed_for(c), NULL);
                CHECK(g.r == way[i].want);
                CHECK(says(err, way[i].line));
                CHECK(nasked == 1);
            }
            if (failures != before)
                printf("  ... call %d, case %d\n", c, (int)i);
        }
}

/* A sync without a network is an everyday thing, and its reason mostly holds
 * the URL, as libcurl's here. The key or code at the end of that must not be in
 * the line: it is logged when the game exits, and logs are sent with reports. */
static void test_key_untold(void)
{
#define NO_HOST ": Couldn't resolve host name"
    static const char *const reason[CALLS] = {
        URL "/v1/challenge" NO_HOST, URL "/v1/sync/" CODE NO_HOST, URL "/v1/sync/" CODE NO_HOST,
        URL "/v1/key/" KEY NO_HOST, "not an http(s) URL: sync.example/v1/key/" KEY, URL "/v1/key/" KEY NO_HOST,
        URL "/v1/challenge" NO_HOST, URL "/v1/pair/" CODE NO_HOST,
    };

    for (int c = 0; c < CALLS; c++) {
        service((Answer){0, reason[c]}, (Answer){0, reason[c]}, NULL);
        CHECK(call(c, URL, typed_for(c), NULL).r == GDL_SYNC_FAILED);
        CHECK(strstr(err, KEY) == NULL && strstr(err, CODE) == NULL);
        CHECK(strstr(err, "sync.example/v1/") != NULL); /* the rest still says what went wrong */
        CHECK(strstr(err, c == PULL ? "not an http(s) URL" : "Couldn't resolve host name") != NULL);
    }
    CHECK(says(err, "The cross-save service couldn't be reached (" URL "/v1/pair/********" NO_HOST ")."));
    /* A long URL that was cut short in the middle of the key. */
    for (int n = 1; n < (int)strlen(KEY); n++) {
        char cut[200], stars[40];
        snprintf(cut, sizeof cut, URL "/v1/key/%.*s", n, KEY);
        service((Answer){0, cut}, (Answer){0, cut}, NULL);
        CHECK(call(PULL, URL, typed_for(PULL), NULL).r == GDL_SYNC_FAILED);
        snprintf(stars, sizeof stars, "/v1/key/%.*s)", n, "********************");
        CHECK(strstr(err, stars) != NULL);
    }
}

/* A 200 that isn't the service's: a hotel's login page, an answer cut short.
 * Taken for saves, a page would be offered to the game in their place; a
 * revision out of thin air would make every later sync wrong. */
static void test_garbled(void)
{
    static const char *const page[] = {PAGE, "", "{}", "{\"code\":\"K7QM\",\"key\":\"8D2KX\",\"revision\":0}"};
    static const char *const revision[] = {NULL, "", "0", "-3", "soon"};
    static const int read[] = {UPLOAD, PUSH, PAIR, PAIRED};

    for (size_t i = 0; i < sizeof revision / sizeof revision[0]; i++) {
        Got g;
        service((Answer){200, PAGE}, (Answer){0, ""}, revision[i]);
        g = call(PULL, URL, KEY, NULL);
        CHECK(g.r == GDL_SYNC_FAILED && g.lus == NULL);
        CHECK(says(err, UNREAD));
    }
    for (int k = 0; k < 4; k++)
        for (size_t i = 0; i < sizeof page / sizeof page[0]; i++) {
            Got g;
            service(k == 0 || k == 2 ? (Answer){200, CHALLENGE} : (Answer){200, page[i]}, (Answer){200, page[i]}, NULL);
            g = call(read[k], URL, typed_for(read[k]), NULL);
            CHECK(g.r == GDL_SYNC_FAILED);
            CHECK(says(err, UNREAD));
            CHECK(g.lus == NULL && g.key[0] == 0);
        }
    /* And in place of the challenge: the saves never go to it. */
    for (size_t i = 0; i < sizeof page / sizeof page[0]; i++) {
        service((Answer){200, page[i]}, (Answer){200, page[i]}, NULL);
        CHECK(call(UPLOAD, URL, NULL, NULL).r == GDL_SYNC_FAILED);
        CHECK(says(err, UNREAD));
        CHECK(nasked == 1);
    }
    /* Nor is one worked on that would take for ever, or a refusal's. */
    service((Answer){200, "{\"challenge\":\"00112233\",\"bits\":60}"}, (Answer){200, "{}"}, NULL);
    CHECK(call(UPLOAD, URL, NULL, NULL).r == GDL_SYNC_FAILED);
    CHECK(says(err, UNREAD) && nasked == 1);
    service((Answer){500, CHALLENGE}, (Answer){200, "{}"}, NULL);
    CHECK(call(PAIR, URL, KEY, NULL).r == GDL_SYNC_FAILED);
    CHECK(says(err, NOT_OURS("500")) && nasked == 1);
}

/* Closing the page while the proof is worked on: nothing is sent. */
static void test_cancel(void)
{
    static const Answer hard = {200, "{\"challenge\":\"0123456789abcdef0123456789abcdef\",\"bits\":32}"};
    volatile int cancel = 1;

    service(hard, (Answer){200, "{\"code\":\"" CODE "\"}"}, NULL);
    CHECK(call(UPLOAD, URL, NULL, &cancel).r == GDL_SYNC_FAILED);
    CHECK(says(err, "Cancelled.") && nasked == 1);
    service(hard, (Answer){200, "{\"code\":\"" CODE "\"}"}, NULL);
    CHECK(call(PAIR, URL, KEY, &cancel).r == GDL_SYNC_FAILED);
    CHECK(says(err, "Cancelled.") && nasked == 1);
}

int main(void)
{
    test_where();
    test_not_asked();
    test_requests();
    test_failures();
    test_key_untold();
    test_garbled();
    test_cancel();
    if (failures) {
        printf("sync_net: %d check(s) failed\n", failures);
        return 1;
    }
    printf("sync_net: ok\n");
    return 0;
}
