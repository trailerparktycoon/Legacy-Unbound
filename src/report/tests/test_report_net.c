/* Sending a report (src/report/report_net.c, docs/report.md "Sending"): where
 * it goes, when nothing is sent at all, what goes over the wire, and the line
 * the player reads for each way it can fail. docs/privacy.md promises that a
 * report is sent only when the player asks, and "off" that it never is.
 *
 * No network: the service is fake_http.h, its answers the real service's
 * (server/report/server.go). */
#include "fake_http.h"
#include "gdl_report.h"

#define URL "https://reports.example"

static const unsigned char bundle[] = "LUR1 a report's bytes, a zero \0 among them";
static char code[24], err[600];

static int send_to(const char *url, Answer challenge, Answer report, volatile int *cancel)
{
    answers[0] = challenge;
    answers[1] = report;
    nasked = 0;
    memset(asked, 0, sizeof asked);
    snprintf(code, sizeof code, "left over");
    snprintf(err, sizeof err, "left over");
    return gdl_report_send(url, bundle, sizeof bundle, code, sizeof code, cancel, err, sizeof err);
}

static const Answer good_challenge = {200, CHALLENGE}, good_report = {200, "{\"code\":\"LU-7K3FQ-9M2XA\"}\n"};

/* ---- the checks ------------------------------------------------------- */

/* GDL_REPORT_URL, then gdl.ini's [report] url, then the project's service.
 * gdl.ini has the key empty until the player sets it. */
static void test_where(void)
{
    test_env("GDL_REPORT_URL", "");
    CHECK(says(gdl_report_url(NULL), GDL_REPORT_DEFAULT_URL));
    CHECK(says(gdl_report_url(""), GDL_REPORT_DEFAULT_URL));
    CHECK(says(gdl_report_url("https://mine.example"), "https://mine.example"));
    CHECK(says(gdl_report_url("off"), "off"));
    test_env("GDL_REPORT_URL", "off");
    CHECK(says(gdl_report_url("https://mine.example"), "off"));
    test_env("GDL_REPORT_URL", "https://test.example");
    CHECK(says(gdl_report_url("off"), "https://test.example"));
    test_env("GDL_REPORT_URL", "");
    CHECK(strncmp(GDL_REPORT_DEFAULT_URL, "https://", 8) == 0);
}

/* Off sends nothing: not even the first question, so the service never sees
 * the player's address. */
static void test_off(void)
{
    static const char *const off[] = {"off", "", NULL};
    for (int i = 0; i < 3; i++) {
        CHECK(send_to(off[i], good_challenge, good_report, NULL) == GDL_REPORT_OFF);
        CHECK(nasked == 0);
        CHECK(says(err, "Sending reports is off in this game's settings."));
        CHECK(code[0] == 0);
    }
    http_here = 0; /* a build with no HTTP */
    CHECK(send_to(URL, good_challenge, good_report, NULL) == GDL_REPORT_FAILED);
    CHECK(nasked == 0);
    CHECK(says(err, "This build can't send over the internet."));
    http_here = 1;
}

/* A report that goes: the question first, with nothing in it, then the bundle
 * as it is and only the proof beside it. */
static void test_sent(void)
{
    static const char *const url[] = {URL, URL "/", URL "//"};
    char want[400];
    unsigned long long nonce = 0;

    for (int i = 0; i < 3; i++) { /* a url typed with a slash at its end too */
        CHECK(send_to(url[i], good_challenge, good_report, NULL) == GDL_REPORT_SENT);
        CHECK(says(code, "LU-7K3FQ-9M2XA"));
        CHECK(err[0] == 0);
        CHECK(nasked == 2);
        CHECK(says(asked[0].url, URL "/v1/challenge"));
        CHECK(says(asked[1].url, URL "/v1/report"));
    }
    CHECK(!asked[0].had_data && !asked[0].had_headers);
    CHECK(asked[1].had_data && asked[1].n == sizeof bundle && memcmp(asked[1].data, bundle, sizeof bundle) == 0);
    CHECK(sscanf(asked[1].headers,
                 "Content-Type: application/octet-stream\r\nX-LU-Challenge: 00112233445566778899aabbccddeeff\r\n"
                 "X-LU-Nonce: %llu",
                 &nonce) == 1);
    snprintf(want, sizeof want,
             "Content-Type: application/octet-stream\r\nX-LU-Challenge: 00112233445566778899aabbccddeeff\r\n"
             "X-LU-Nonce: %llu\r\n",
             nonce);
    CHECK(says(asked[1].headers, want));
    /* The service checks the work before it looks at the report. */
    CHECK(gdl_report_pow_ok("00112233445566778899aabbccddeeff", nonce, 6));
}

/* What the player reads for each way it can go wrong. A failed report is kept
 * on the device (launcher/ui_report.c), so the code must be empty: the page
 * would show it as sent. GDL_REPORT_OFF only when the service says so. */
static void test_failures(void)
{
    static const struct {
        Answer challenge, report;
        int want, asks;
        const char *line;
    } way[] = {
        /* No network, before and during. */
        {{0, "https://reports.example/v1/challenge: Couldn't resolve host name"}, {0, ""}, GDL_REPORT_FAILED, 1,
         "The report service couldn't be reached (https://reports.example/v1/challenge: Couldn't resolve host name)."},
        {{200, CHALLENGE}, {0, "no answer from reports.example (error 12030)"}, GDL_REPORT_FAILED, 2,
         "The report didn't go (no answer from reports.example (error 12030))."},
        /* The service's own words: too many, busy, too big. */
        {{429, SAID("too many reports from here, try again later")}, {0, ""}, GDL_REPORT_FAILED, 1,
         "The report service said: too many reports from here, try again later."},
        {{200, CHALLENGE}, {429, SAID("the service has had all the reports it takes today, try again tomorrow")},
         GDL_REPORT_FAILED, 2,
         "The report service said: the service has had all the reports it takes today, try again tomorrow."},
        {{200, CHALLENGE}, {413, SAID("the report is too big")}, GDL_REPORT_FAILED, 2,
         "The report service said: the report is too big."},
        {{200, CHALLENGE}, {403, SAID("the upload check failed, try again")}, GDL_REPORT_FAILED, 2,
         "The report service said: the upload check failed, try again."},
        {{200, CHALLENGE}, {507, SAID("the report store is full")}, GDL_REPORT_FAILED, 2,
         "The report service said: the report store is full."},
        /* Quotes in them, as JSON has them. */
        {{200, CHALLENGE}, {400, SAID("bad report: a file named \\\"a\\\\b.txt\\\"")}, GDL_REPORT_FAILED, 2,
         "The report service said: bad report: a file named \"a\\b.txt\"."},
        /* Reports turned off there, before or meanwhile; busy is not off. */
        {{503, SAID("reports are off")}, {0, ""}, GDL_REPORT_OFF, 1,
         "The report service isn't taking reports right now."},
        {{200, CHALLENGE}, {503, SAID("reports are off")}, GDL_REPORT_OFF, 2,
         "The report service isn't taking reports right now."},
        {{200, CHALLENGE}, {503, SAID("busy, try again in a minute")}, GDL_REPORT_FAILED, 2,
         "The report service said: busy, try again in a minute."},
        /* The proxy in front of a service that is down. */
        {{502, ""}, {0, ""}, GDL_REPORT_FAILED, 1, "The report service answered the challenge with HTTP 502."},
        {{200, CHALLENGE}, {502, "<h1>Bad Gateway</h1>"}, GDL_REPORT_FAILED, 2,
         "The report service answered the report with HTTP 502."},
        {{500, SAID("")}, {0, ""}, GDL_REPORT_FAILED, 1, "The report service answered the challenge with HTTP 500."},
        {{500, CHALLENGE}, {200, "{}"}, GDL_REPORT_FAILED, 1,
         "The report service answered the challenge with HTTP 500."},
        /* Somebody else's page. The report itself never goes to it. */
        {{200, PAGE}, {200, PAGE}, GDL_REPORT_FAILED, 1, "The report service answered the challenge with HTTP 200."},
        {{302, ""}, {200, PAGE}, GDL_REPORT_FAILED, 1, "The report service answered the challenge with HTTP 302."},
        {{200, CHALLENGE}, {200, PAGE}, GDL_REPORT_FAILED, 2, "The report service answered the report with HTTP 200."},
        /* An answer cut short, or with a code that isn't a report's. */
        {{200, CHALLENGE}, {200, "{\"code\":"}, GDL_REPORT_FAILED, 2,
         "The report service answered the report with HTTP 200."},
        {{200, CHALLENGE}, {200, "{\"code\":\"K7QM3XRA\"}"}, GDL_REPORT_FAILED, 2,
         "The report service answered the report with HTTP 200."},
        {{200, CHALLENGE}, {500, "{\"code\":\"LU-7K3FQ-9M2XA\"}"}, GDL_REPORT_FAILED, 2,
         "The report service answered the report with HTTP 500."},
        /* A challenge that would keep the player waiting for ever, or that
         * would put a header of its own in the request. */
        {{200, "{\"challenge\":\"00112233\"}"}, {200, "{}"}, GDL_REPORT_FAILED, 1,
         "The report service answered the challenge with HTTP 200."},
        {{200, "{\"challenge\":\"00112233\",\"bits\":60}"}, {200, "{}"}, GDL_REPORT_FAILED, 1,
         "The report service answered the challenge with HTTP 200."},
        {{200, "{\"challenge\":\"00112233\",\"bits\":-1}"}, {200, "{}"}, GDL_REPORT_FAILED, 1,
         "The report service answered the challenge with HTTP 200."},
        {{200, "{\"challenge\":\"0011\\r\\nX-Other: 1\",\"bits\":1}"}, {200, "{}"}, GDL_REPORT_FAILED, 1,
         "The report service answered the challenge with HTTP 200."},
        {{200, "{\"challenge\":7,\"bits\":1}"}, {200, "{}"}, GDL_REPORT_FAILED, 1,
         "The report service answered the challenge with HTTP 200."},
    };
    for (size_t i = 0; i < sizeof way / sizeof way[0]; i++) {
        int before = failures;
        CHECK(send_to(URL, way[i].challenge, way[i].report, NULL) == way[i].want);
        CHECK(nasked == way[i].asks);
        CHECK(says(err, way[i].line));
        CHECK(code[0] == 0);
        if (failures != before)
            printf("  ... in case %d: \"%s\"\n", (int)i, way[i].line);
    }
}

/* Closing the page during the proof of work: the report doesn't go. */
static void test_cancel(void)
{
    volatile int cancel = 1;
    CHECK(send_to(URL, (Answer){200, "{\"challenge\":\"0123456789abcdef0123456789abcdef\",\"bits\":32}"}, good_report,
                  &cancel) == GDL_REPORT_FAILED);
    CHECK(nasked == 1);
    CHECK(says(err, "Cancelled."));
    CHECK(code[0] == 0);
    cancel = 0; /* not pressed: it goes */
    CHECK(send_to(URL, good_challenge, good_report, &cancel) == GDL_REPORT_SENT);
    CHECK(nasked == 2);
}

/* A long answer never writes past the page's buffers. */
static void test_long_answers(void)
{
    static char body[3000];
    char small[8], line[40];
    size_t n = (size_t)snprintf(body, sizeof body, "{\"error\":\"");

    memset(body + n, 'x', 2000);
    snprintf(body + n + 2000, sizeof body - n - 2000, "\"}");
    answers[0].status = 500;
    answers[0].body = body;
    nasked = 0;
    memset(small, '#', sizeof small);
    memset(line, '#', sizeof line);
    CHECK(gdl_report_send(URL, bundle, sizeof bundle, small, 4, NULL, line, 30) == GDL_REPORT_FAILED);
    CHECK(strlen(line) == 29 && strncmp(line, "The report service said: xxxx", 29) == 0);
    CHECK(line[30] == '#' && small[4] == '#');
    answers[0] = good_challenge;
    answers[1] = good_report;
    nasked = 0;
    CHECK(gdl_report_send(URL, bundle, sizeof bundle, small, 4, NULL, line, 30) == GDL_REPORT_SENT);
    CHECK(says(small, "LU-") && small[4] == '#');
}

int main(void)
{
    test_where();
    test_off();
    test_sent();
    test_failures();
    test_cancel();
    test_long_answers();
    if (failures) {
        printf("report_net: %d check(s) failed\n", failures);
        return 1;
    }
    printf("report_net: ok\n");
    return 0;
}
