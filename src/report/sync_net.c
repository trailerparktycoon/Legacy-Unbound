/* Cross-save's requests, codes and state (gdl_sync.h). */
#include "gdl_sync.h"
#include "gdl_replace.h"
#include "gdl_report.h"
#include "gdl_update.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
/* RtlGenRandom, as rand_s uses it, without bcrypt.lib. */
#define SystemFunction036 NTAPI SystemFunction036
#include <ntsecapi.h>
#undef SystemFunction036
#elif defined(__SWITCH__)
#include <switch.h>
#elif defined(__APPLE__)
#include <stdlib.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

/* The report alphabet: 32 symbols, no I, L, O or U. */
static const char alphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

const char *gdl_sync_url(const char *setting, const char *report_setting)
{
    const char *e = getenv("GDL_SYNC_URL"), *r;

    if (e && *e)
        return e;
    if (setting && *setting)
        return setting;
    r = gdl_report_url(report_setting);
    return strcmp(r, "off") == 0 ? GDL_REPORT_DEFAULT_URL : r;
}

int gdl_sync_norm(const char *in, int n, char *out)
{
    int k = 0;

    for (const char *p = in ? in : ""; *p; p++) {
        int c = toupper((unsigned char)*p);
        if (c == ' ' || c == '-' || c == '\t' || c == '\r' || c == '\n')
            continue;
        if (c == 'O')
            c = '0';
        else if (c == 'I' || c == 'L')
            c = '1';
        if (!strchr(alphabet, c) || !c || k >= n)
            return 0;
        out[k++] = (char)c;
    }
    out[k] = 0;
    return k == n;
}

void gdl_sync_shown(const char *code, char *out, size_t n)
{
    size_t len = strlen(code), group = len == GDL_SYNC_KEY ? 5 : 4, k = 0;

    if (n == 0)
        return;
    for (size_t i = 0; i < len && k + 2 < n; i++) {
        if (i && i % group == 0)
            out[k++] = '-';
        out[k++] = code[i];
    }
    out[k] = 0;
}

static int random_bytes(unsigned char *b, size_t n)
{
#ifdef _WIN32
    return RtlGenRandom(b, (ULONG)n) ? 0 : -1;
#elif defined(__SWITCH__)
    randomGet(b, n);
    return 0;
#elif defined(__APPLE__)
    arc4random_buf(b, n);
    return 0;
#else
    int fd = open("/dev/urandom", O_RDONLY);
    size_t got = 0;
    if (fd < 0)
        return -1;
    while (got < n) {
        ssize_t r = read(fd, b + got, n - got);
        if (r <= 0)
            break;
        got += (size_t)r;
    }
    close(fd);
    return got == n ? 0 : -1;
#endif
}

int gdl_sync_new_key(char key[GDL_SYNC_KEY + 1])
{
    unsigned char b[GDL_SYNC_KEY];

    if (random_bytes(b, sizeof b) != 0)
        return -1;
    for (int i = 0; i < GDL_SYNC_KEY; i++)
        key[i] = alphabet[b[i] & 31];
    key[GDL_SYNC_KEY] = 0;
    return 0;
}

/* ---- requests ---- */

/* A string field of the service's flat JSON answer; 0 when found. */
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

static long long json_ll(const char *j, const char *key)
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
    return strtoll(p, NULL, 10);
}

/* The URL of path under the service, with no trailing slash doubled. */
static void join(char *out, size_t n, const char *url, const char *path)
{
    size_t ul = strlen(url);
    while (ul > 0 && url[ul - 1] == '/')
        ul--;
    snprintf(out, n, "%.*s%s", (int)ul, url, path);
}

/* The outcome of an answer that isn't the one wanted, with the service's
 * own words in err. */
static int refused(int status, const char *body, char *err, size_t errsz)
{
    char msg[240];

    if (json_str(body, "error", msg, sizeof msg) != 0 || !msg[0])
        snprintf(msg, sizeof msg, "HTTP %d", status);
    if (status == 503 && strstr(msg, "off")) {
        snprintf(err, errsz, "The cross-save service is off right now.");
        return GDL_SYNC_OFF;
    }
    if (status == 404) {
        snprintf(err, errsz, "%c%s.", toupper((unsigned char)msg[0]), msg + 1);
        return GDL_SYNC_NONE;
    }
    snprintf(err, errsz, "The service said: %s.", msg);
    return GDL_SYNC_FAILED;
}

typedef struct Answer {
    int status;
    char *body;
    size_t len;
    char header[64];
} Answer;

static int ask(const char *method, const char *url, const char *path, const char *headers, const void *data,
               size_t n, const char *want, Answer *a, char *err, size_t errsz)
{
    char full[700], e[400];

    memset(a, 0, sizeof *a);
    err[0] = 0;
    if (!url || !*url || strcmp(url, "off") == 0) {
        snprintf(err, errsz, "Cross-save is off in this game's settings.");
        return GDL_SYNC_OFF;
    }
    if (!gdl_http_available()) {
        snprintf(err, errsz, "This build can't reach the internet.");
        return GDL_SYNC_FAILED;
    }
    join(full, sizeof full, url, path);
    if (gdl_http_request(method, full, headers, data, n, GDL_SYNC_BODY_MAX, want, a->header, sizeof a->header,
                         &a->status, &a->body, &a->len, e, (int)sizeof e) != 0) {
        snprintf(err, errsz, "The cross-save service couldn't be reached (%s).", e);
        return GDL_SYNC_FAILED;
    }
    return GDL_SYNC_OK;
}

/* The proof of work's headers: a challenge from the service, solved. */
static int proof(const char *url, char *headers, size_t hn, volatile int *cancel, char *err, size_t errsz)
{
    char challenge[80];
    Answer a;
    int r = ask("GET", url, "/v1/challenge", NULL, NULL, 0, NULL, &a, err, errsz), bits;
    uint64_t nonce = 0;

    if (r != GDL_SYNC_OK)
        return r;
    if (a.status != 200 || json_str(a.body, "challenge", challenge, sizeof challenge) != 0 ||
        (bits = (int)json_ll(a.body, "bits")) < 0 || bits > 32 ||
        strspn(challenge, "0123456789abcdef") != strlen(challenge)) {
        r = a.status == 200 ? GDL_SYNC_FAILED : refused(a.status, a.body, err, errsz);
        if (a.status == 200)
            snprintf(err, errsz, "The service's challenge didn't read right.");
        free(a.body);
        return r;
    }
    free(a.body);
    if (gdl_report_pow_solve(challenge, bits, &nonce, cancel) != 0) {
        snprintf(err, errsz, "Cancelled.");
        return GDL_SYNC_FAILED;
    }
    snprintf(headers, hn, "X-LU-Challenge: %s\r\nX-LU-Nonce: %llu\r\n", challenge, (unsigned long long)nonce);
    return GDL_SYNC_OK;
}

/* A code's answer: {"code","expires"}. */
static int code_answer(Answer *a, char code[GDL_SYNC_CODE + 1], long long *expires, char *err, size_t errsz)
{
    char got[32];
    int r = GDL_SYNC_OK;

    if (a->status != 200)
        r = refused(a->status, a->body, err, errsz);
    else if (json_str(a->body, "code", got, sizeof got) != 0 || !gdl_sync_norm(got, GDL_SYNC_CODE, code)) {
        snprintf(err, errsz, "The service's answer didn't read right.");
        r = GDL_SYNC_FAILED;
    } else if (expires)
        *expires = json_ll(a->body, "expires");
    free(a->body);
    return r;
}

int gdl_sync_upload(const char *url, const void *lus, size_t n, char code[GDL_SYNC_CODE + 1], long long *expires,
                    volatile int *cancel, char *err, size_t errsz)
{
    char headers[300];
    Answer a;
    int r;

    code[0] = 0;
    if ((r = proof(url, headers, sizeof headers - 48, cancel, err, errsz)) != GDL_SYNC_OK)
        return r;
    strcat(headers, "Content-Type: application/octet-stream\r\n");
    if ((r = ask("POST", url, "/v1/sync", headers, lus, n, NULL, &a, err, errsz)) != GDL_SYNC_OK)
        return r;
    return code_answer(&a, code, expires, err, errsz);
}

/* A .lus answer: the body, kept. */
static int lus_answer(Answer *a, int want, unsigned char **lus, size_t *n, char *err, size_t errsz)
{
    if (a->status != want) {
        int r = refused(a->status, a->body, err, errsz);
        free(a->body);
        return r;
    }
    *lus = (unsigned char *)a->body;
    *n = a->len;
    return GDL_SYNC_OK;
}

int gdl_sync_download(const char *url, const char *code, unsigned char **lus, size_t *n, char *err, size_t errsz)
{
    char path[64], c[GDL_SYNC_CODE + 1];
    Answer a;
    int r;

    *lus = NULL;
    *n = 0;
    if (!gdl_sync_norm(code, GDL_SYNC_CODE, c)) {
        snprintf(err, errsz, "A code is 8 letters and numbers.");
        return GDL_SYNC_NONE;
    }
    snprintf(path, sizeof path, "/v1/sync/%s", c);
    if ((r = ask("GET", url, path, NULL, NULL, 0, NULL, &a, err, errsz)) != GDL_SYNC_OK)
        return r;
    return lus_answer(&a, 200, lus, n, err, errsz);
}

static int delete_at(const char *url, const char *path, char *err, size_t errsz)
{
    Answer a;
    int r;

    if ((r = ask("DELETE", url, path, NULL, NULL, 0, NULL, &a, err, errsz)) != GDL_SYNC_OK)
        return r;
    r = a.status == 204 || a.status == 200 ? GDL_SYNC_OK : refused(a.status, a.body, err, errsz);
    free(a.body);
    return r;
}

int gdl_sync_delete(const char *url, const char *code, char *err, size_t errsz)
{
    char path[64], c[GDL_SYNC_CODE + 1];

    if (!gdl_sync_norm(code, GDL_SYNC_CODE, c)) {
        snprintf(err, errsz, "A code is 8 letters and numbers.");
        return GDL_SYNC_NONE;
    }
    snprintf(path, sizeof path, "/v1/sync/%s", c);
    return delete_at(url, path, err, errsz);
}

static int key_path(const char *key, char *path, size_t n, char *err, size_t errsz)
{
    char k[GDL_SYNC_KEY + 1];

    if (!gdl_sync_norm(key, GDL_SYNC_KEY, k)) {
        snprintf(err, errsz, "A sync key is 20 letters and numbers.");
        return -1;
    }
    snprintf(path, n, "/v1/key/%s", k);
    return 0;
}

int gdl_sync_push(const char *url, const char *key, long long rev, const void *lus, size_t n, long long *new_rev,
                  unsigned char **theirs, size_t *theirs_n, char *err, size_t errsz)
{
    char path[64], headers[160];
    Answer a;
    int r;

    *new_rev = 0;
    if (theirs)
        *theirs = NULL;
    if (theirs_n)
        *theirs_n = 0;
    if (key_path(key, path, sizeof path, err, errsz) != 0)
        return GDL_SYNC_NONE;
    snprintf(headers, sizeof headers, "Content-Type: application/octet-stream\r\nIf-Match: %lld\r\n", rev);
    if ((r = ask("PUT", url, path, headers, lus, n, "X-LU-Revision", &a, err, errsz)) != GDL_SYNC_OK)
        return r;
    if (a.status == 409) {
        *new_rev = strtoll(a.header, NULL, 10);
        if (theirs && theirs_n) {
            *theirs = (unsigned char *)a.body;
            *theirs_n = a.len;
        } else
            free(a.body);
        snprintf(err, errsz, "Another device changed these saves since this one last synced.");
        return GDL_SYNC_STALE;
    }
    if (a.status != 200) {
        r = refused(a.status, a.body, err, errsz);
        free(a.body);
        return r;
    }
    *new_rev = json_ll(a.body, "revision");
    free(a.body);
    if (*new_rev <= 0) {
        snprintf(err, errsz, "The service's answer didn't read right.");
        return GDL_SYNC_FAILED;
    }
    return GDL_SYNC_OK;
}

int gdl_sync_pull(const char *url, const char *key, unsigned char **lus, size_t *n, long long *rev, char *err,
                  size_t errsz)
{
    char path[64];
    Answer a;
    int r;

    *lus = NULL;
    *n = 0;
    *rev = -1;
    if (key_path(key, path, sizeof path, err, errsz) != 0)
        return GDL_SYNC_NONE;
    if ((r = ask("GET", url, path, NULL, NULL, 0, "X-LU-Revision", &a, err, errsz)) != GDL_SYNC_OK)
        return r;
    if (a.status == 200)
        *rev = strtoll(a.header, NULL, 10);
    r = lus_answer(&a, 200, lus, n, err, errsz);
    if (r == GDL_SYNC_OK && *rev <= 0) {
        free(*lus);
        *lus = NULL;
        snprintf(err, errsz, "The service's answer didn't read right.");
        return GDL_SYNC_FAILED;
    }
    return r;
}

int gdl_sync_forget(const char *url, const char *key, char *err, size_t errsz)
{
    char path[64];

    if (key_path(key, path, sizeof path, err, errsz) != 0)
        return GDL_SYNC_NONE;
    return delete_at(url, path, err, errsz);
}

int gdl_sync_pair(const char *url, const char *key, char code[GDL_SYNC_CODE + 1], long long *expires,
                  volatile int *cancel, char *err, size_t errsz)
{
    char headers[300], k[GDL_SYNC_KEY + 1], js[64];
    Answer a;
    int r;

    code[0] = 0;
    if (!gdl_sync_norm(key, GDL_SYNC_KEY, k)) {
        snprintf(err, errsz, "A sync key is 20 letters and numbers.");
        return GDL_SYNC_NONE;
    }
    if ((r = proof(url, headers, sizeof headers - 40, cancel, err, errsz)) != GDL_SYNC_OK)
        return r;
    strcat(headers, "Content-Type: application/json\r\n");
    snprintf(js, sizeof js, "{\"key\":\"%s\"}", k);
    if ((r = ask("POST", url, "/v1/pair", headers, js, strlen(js), NULL, &a, err, errsz)) != GDL_SYNC_OK)
        return r;
    return code_answer(&a, code, expires, err, errsz);
}

int gdl_sync_paired(const char *url, const char *code, char key[GDL_SYNC_KEY + 1], char *err, size_t errsz)
{
    char path[64], c[GDL_SYNC_CODE + 1], got[40];
    Answer a;
    int r;

    key[0] = 0;
    if (!gdl_sync_norm(code, GDL_SYNC_CODE, c)) {
        snprintf(err, errsz, "A pairing code is 8 letters and numbers.");
        return GDL_SYNC_NONE;
    }
    snprintf(path, sizeof path, "/v1/pair/%s", c);
    if ((r = ask("GET", url, path, NULL, NULL, 0, NULL, &a, err, errsz)) != GDL_SYNC_OK)
        return r;
    if (a.status != 200)
        r = refused(a.status, a.body, err, errsz);
    else if (json_str(a.body, "key", got, sizeof got) != 0 || !gdl_sync_norm(got, GDL_SYNC_KEY, key)) {
        key[0] = 0;
        snprintf(err, errsz, "The service's answer didn't read right.");
        r = GDL_SYNC_FAILED;
    }
    free(a.body);
    return r;
}

/* ---- state ---- */

static void state_path(const char *user, char *out, size_t n)
{
    snprintf(out, n, "%s/sync-state.txt", user);
}

void gdl_sync_state_load(const char *user, GdlSyncState *st)
{
    char path[1100], line[128];
    FILE *f;

    st->rev = 0;
    st->hash = 0;
    state_path(user, path, sizeof path);
    if (!(f = fopen(path, "r")))
        return;
    while (fgets(line, sizeof line, f)) {
        long long v;
        unsigned long h;
        if (sscanf(line, "revision %lld", &v) == 1 && v >= 0)
            st->rev = v;
        else if (sscanf(line, "saves %lx", &h) == 1)
            st->hash = h;
    }
    fclose(f);
}

int gdl_sync_state_save(const char *user, const GdlSyncState *st)
{
    return gdl_sync_state_save_with(user, st, NULL);
}

int gdl_sync_state_save_with(const char *user, const GdlSyncState *st, int (*ren)(const char *, const char *))
{
    char path[1100], tmp[1110];
    FILE *f;
    int ok;

    state_path(user, path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (!(f = fopen(tmp, "w")))
        return -1;
    ok = fprintf(f, "# Cross-save (docs/cross-save.md): what this device last synced.\n"
                    "revision %lld\nsaves %08lx\n",
                 st->rev, st->hash & 0xFFFFFFFFul) > 0;
    ok = fclose(f) == 0 && ok;
    if (!ok) {
        remove(tmp);
        return -1;
    }
    /* Over the last one: on the Switch a plain rename can't (gdl_replace.h),
     * and a state that never moves on makes every later sync wrong. */
    if ((ren ? gdl_replace_with(tmp, path, ren) : gdl_replace_file(tmp, path)) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

int gdl_sync_decide(const GdlSyncState *last, long long server_rev, unsigned long server_hash,
                    unsigned long here_hash)
{
    if (server_rev < 0)
        return last->rev == 0 ? GDL_SYNC_DO_PUSH : GDL_SYNC_DO_GONE;
    if (server_rev == last->rev)
        return here_hash == last->hash ? GDL_SYNC_DO_NOTHING : GDL_SYNC_DO_PUSH;
    if (server_hash == here_hash)
        return GDL_SYNC_DO_ADOPT;
    /* A device new to the key with no saves of its own takes the server's
     * (its state's hash is 0, as gdl_lus_hash of no saves). */
    return here_hash == last->hash ? GDL_SYNC_DO_TAKE : GDL_SYNC_DO_ASK;
}
