/* Sending a report (gdl_report.h): a challenge from the service, the proof
 * of work, then the bundle, over the updater's HTTP (src/update). */
#include "gdl_report.h"
#include "gdl_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

double gdl_report_pow_seconds;
unsigned long long gdl_report_pow_tries;

/* Seconds on a monotonic clock, for timing the proof of work. */
static double now_s(void)
{
#ifdef _WIN32
    return (double)GetTickCount64() / 1000.0;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
#endif
}

static int leading_zero_bits(const unsigned char d[32])
{
    int n = 0;

    for (int i = 0; i < 32; i++) {
        if (d[i] == 0) {
            n += 8;
            continue;
        }
        for (int b = 7; b >= 0 && !(d[i] >> b & 1); b--)
            n++;
        break;
    }
    return n;
}

int gdl_report_pow_ok(const char *challenge, uint64_t nonce, int bits)
{
    GdlSha256 s;
    unsigned char d[32];
    char tail[32];
    int n = snprintf(tail, sizeof tail, ":%llu", (unsigned long long)nonce);

    gdl_sha256_init(&s);
    gdl_sha256_update(&s, challenge, strlen(challenge));
    gdl_sha256_update(&s, tail, (size_t)n);
    gdl_sha256_final(&s, d);
    return leading_zero_bits(d) >= bits;
}

int gdl_report_pow_solve(const char *challenge, int bits, uint64_t *nonce, volatile int *cancel)
{
    GdlSha256 base;
    size_t cn = strlen(challenge);

    if (bits < 0 || bits > 40)
        return -1;
    /* The challenge's part of the hash once, then each nonce on a copy. */
    gdl_sha256_init(&base);
    gdl_sha256_update(&base, challenge, cn);
    for (uint64_t k = 0;; k++) {
        GdlSha256 s = base;
        unsigned char d[32];
        char tail[32];
        int n = snprintf(tail, sizeof tail, ":%llu", (unsigned long long)k);
        gdl_sha256_update(&s, tail, (size_t)n);
        gdl_sha256_final(&s, d);
        if (leading_zero_bits(d) >= bits) {
            *nonce = k;
            return 0;
        }
        if ((k & 0xFFF) == 0 && cancel && *cancel)
            return -1;
    }
}

/* A string field of a flat JSON object ("key":"value"), into out; 0 when
 * found. The service's answers are small and plain. */
static int json_str(const char *j, const char *key, char *out, size_t n)
{
    char pat[64];
    const char *p;
    size_t k = 0;

    snprintf(pat, sizeof pat, "\"%s\"", key);
    p = j ? strstr(j, pat) : NULL;
    if (!p)
        return -1;
    p += strlen(pat);
    while (*p == ' ' || *p == ':')
        p++;
    if (*p != '"')
        return -1;
    for (p++; *p && *p != '"' && k + 1 < n; p++) {
        if (*p == '\\' && p[1])
            p++;
        out[k++] = (unsigned char)*p < 0x20 ? ' ' : *p;
    }
    out[k] = 0;
    return 0;
}

static long json_int(const char *j, const char *key)
{
    char pat[64];
    const char *p;

    snprintf(pat, sizeof pat, "\"%s\"", key);
    p = j ? strstr(j, pat) : NULL;
    if (!p)
        return -1;
    p += strlen(pat);
    while (*p == ' ' || *p == ':')
        p++;
    return strtol(p, NULL, 10);
}

/* The service's own words for a refusal, or a plain one. */
static void why(char *err, size_t errsz, int status, const char *body, const char *what)
{
    char msg[200];

    if (json_str(body, "error", msg, sizeof msg) == 0 && msg[0])
        snprintf(err, errsz, "The report service said: %s.", msg);
    else if (status)
        snprintf(err, errsz, "The report service answered %s with HTTP %d.", what, status);
    else
        snprintf(err, errsz, "The report service couldn't be reached.");
}

static int is_off(int status, const char *body)
{
    char msg[64];
    return status == 503 && json_str(body, "error", msg, sizeof msg) == 0 && strcmp(msg, "reports are off") == 0;
}

int gdl_report_send(const char *url, const unsigned char *bundle, size_t n, char *code, size_t codesz,
                    volatile int *cancel, char *err, size_t errsz)
{
    char full[600], challenge[80], headers[256], e[400];
    char *body = NULL;
    int status = 0, bits;
    uint64_t nonce = 0;
    size_t len = 0, ul;

    code[0] = 0;
    err[0] = 0;
    if (!url || !*url || strcmp(url, "off") == 0) {
        snprintf(err, errsz, "Sending reports is off in this game's settings.");
        return GDL_REPORT_OFF;
    }
    if (!gdl_http_available()) {
        snprintf(err, errsz, "This build can't send over the internet.");
        return GDL_REPORT_FAILED;
    }
    ul = strlen(url);
    while (ul > 0 && url[ul - 1] == '/')
        ul--;
    snprintf(full, sizeof full, "%.*s/v1/challenge", (int)ul, url);
    if (gdl_http_post(full, NULL, NULL, 0, &status, &body, &len, e, (int)sizeof e) != 0) {
        snprintf(err, errsz, "The report service couldn't be reached (%s).", e);
        return GDL_REPORT_FAILED;
    }
    if (is_off(status, body)) {
        free(body);
        snprintf(err, errsz, "The report service isn't taking reports right now.");
        return GDL_REPORT_OFF;
    }
    if (status != 200 || json_str(body, "challenge", challenge, sizeof challenge) != 0 ||
        (bits = (int)json_int(body, "bits")) < 0 || bits > 32 || strspn(challenge, "0123456789abcdef") !=
        strlen(challenge)) {
        why(err, errsz, status, body, "the challenge");
        free(body);
        return GDL_REPORT_FAILED;
    }
    free(body);
    body = NULL;
    {
        double t0 = now_s();
        int rc = gdl_report_pow_solve(challenge, bits, &nonce, cancel);
        gdl_report_pow_seconds = now_s() - t0;
        gdl_report_pow_tries = (unsigned long long)nonce + 1;
        if (rc != 0) {
            snprintf(err, errsz, "Cancelled.");
            return GDL_REPORT_FAILED;
        }
    }
    snprintf(headers, sizeof headers,
             "Content-Type: application/octet-stream\r\nX-LU-Challenge: %s\r\nX-LU-Nonce: %llu\r\n", challenge,
             (unsigned long long)nonce);
    snprintf(full, sizeof full, "%.*s/v1/report", (int)ul, url);
    if (gdl_http_post(full, headers, bundle, n, &status, &body, &len, e, (int)sizeof e) != 0) {
        snprintf(err, errsz, "The report didn't go (%s).", e);
        return GDL_REPORT_FAILED;
    }
    if (is_off(status, body)) {
        free(body);
        snprintf(err, errsz, "The report service isn't taking reports right now.");
        return GDL_REPORT_OFF;
    }
    if (status != 200 || json_str(body, "code", code, codesz) != 0 || strncmp(code, "LU-", 3) != 0) {
        code[0] = 0;
        why(err, errsz, status, body, "the report");
        free(body);
        return GDL_REPORT_FAILED;
    }
    free(body);
    return GDL_REPORT_SENT;
}
