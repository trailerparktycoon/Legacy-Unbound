/* The report service for the tests of report_net.c and sync_net.c: the HTTP
 * calls of src/update/update_http.c, defined here so that the library's own are
 * never linked in and nothing reaches the network. Each request is kept, and
 * answered with what the test put in answers[]. */
#ifndef GDL_REPORT_FAKE_HTTP_H
#define GDL_REPORT_FAKE_HTTP_H

#include "gdl_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c)                                                                                                     \
    do {                                                                                                             \
        if (!(c)) {                                                                                                  \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                            \
            failures++;                                                                                              \
        }                                                                                                            \
    } while (0)

static int says(const char *got, const char *want)
{
    if (strcmp(got, want) == 0)
        return 1;
    printf("  got  \"%s\"\n  want \"%s\"\n", got, want);
    return 0;
}

typedef struct Answer {
    int status;       /* 0: no answer at all */
    const char *body; /* the answer, or without one what the HTTP layer says */
} Answer;

typedef struct Asked {
    char method[8], url[700], headers[400], want[40];
    int had_headers, had_data;
    char data[100];
    size_t n, max;
} Asked;

static Answer answers[2];         /* to the first request, and to the ones after it */
static const char *answer_header; /* the header asked for, in each answer */
static Asked asked[4];
static int nasked, http_here = 1;

int gdl_http_available(void)
{
    return http_here;
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    Asked *a = &asked[nasked < 3 ? nasked : 3];
    const Answer *w = &answers[nasked < 1 ? 0 : 1];

    nasked++;
    snprintf(a->method, sizeof a->method, "%s", method);
    snprintf(a->url, sizeof a->url, "%s", url);
    snprintf(a->headers, sizeof a->headers, "%s", headers ? headers : "");
    snprintf(a->want, sizeof a->want, "%s", want_header ? want_header : "");
    a->had_headers = headers != NULL;
    a->had_data = data != NULL;
    a->n = data ? n : 0;
    a->max = max;
    if (data)
        memcpy(a->data, data, n < sizeof a->data ? n : sizeof a->data);
    if (header_out && header_n)
        header_out[0] = 0;
    *status = w->status;
    *body = NULL;
    *len = 0;
    err[0] = 0;
    if (!w->status) {
        snprintf(err, (size_t)errsz, "%s", w->body);
        return -1;
    }
    if (want_header && header_out && header_n && answer_header)
        snprintf(header_out, header_n, "%s", answer_header);
    *len = strlen(w->body);
    *body = (char *)malloc(*len + 1);
    if (*body)
        memcpy(*body, w->body, *len + 1);
    return 0;
}

int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz)
{
    return gdl_http_request(data ? "POST" : "GET", url, headers, data, n, 64u << 10, NULL, NULL, 0, status, body,
                            len, err, errsz);
}

/* The proof's SHA-256 is in the updater's update_core.c, whose other half asks
 * for these two. Nothing in the tests calls them. */
int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    (void)accept, (void)token, (void)save_path, (void)body, (void)len, (void)progress, (void)user;
    CHECK(!"a download");
    snprintf(err, (size_t)errsz, "%s", url);
    return -1;
}

int gdl_http_token_allowed(const char *url)
{
    (void)url;
    return 0;
}

static void test_env(const char *name, const char *value)
{
#ifdef _WIN32
    char b[200];
    snprintf(b, sizeof b, "%s=%s", name, value);
    _putenv(b);
#else
    setenv(name, value, 1);
#endif
}

#define CHALLENGE "{\"challenge\":\"00112233445566778899aabbccddeeff\",\"bits\":6,\"expires\":300}"
#define SAID(m) "{\"error\":\"" m "\"}\n"
#define PAGE "<html><body>Please sign in to the hotel's Wi-Fi</body></html>"

#endif
