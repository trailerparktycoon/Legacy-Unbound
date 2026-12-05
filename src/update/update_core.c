/* The updater's parts that need no network (gdl_update.h): versions,
 * SHA-256, SHA256SUMS, the release JSON, and putting a new file in place;
 * then the fetch and download steps over gdl_http_get. */
#include "gdl_update.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* ---- versions ---- */

int gdl_version_parse(const char *s, int parts[4])
{
    int n = 0;

    if (!s)
        return -1;
    if (*s == 'v' || *s == 'V')
        s++;
    for (;;) {
        long v = 0;
        int digits = 0;
        while (*s >= '0' && *s <= '9') {
            v = v * 10 + (*s++ - '0');
            if (v > 999999)
                return -1;
            digits++;
        }
        if (!digits || n == 4)
            return -1;
        parts[n++] = (int)v;
        if (*s == 0)
            break;
        if (*s++ != '.')
            return -1;
    }
    return n;
}

int gdl_version_is_release(const char *s)
{
    int p[4];
    return gdl_version_parse(s, p) > 0;
}

int gdl_version_compare(const char *a, const char *b)
{
    int pa[4] = {0}, pb[4] = {0}, i;

    if (gdl_version_parse(a, pa) < 0 || gdl_version_parse(b, pb) < 0)
        return -2;
    for (i = 0; i < 4; i++)
        if (pa[i] != pb[i])
            return pa[i] < pb[i] ? -1 : 1;
    return 0;
}

/* ---- SHA-256 (FIPS 180-4) ---- */

static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha_block(GdlSha256 *s, const unsigned char *p)
{
    uint32_t w[64], a, b, c, d, e, f, g, h, t1, t2;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
    e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
    for (i = 0; i < 64; i++) {
        t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g, g = f, f = e, e = d + t1;
        d = c, c = b, b = a, a = t1 + t2;
    }
    s->h[0] += a, s->h[1] += b, s->h[2] += c, s->h[3] += d;
    s->h[4] += e, s->h[5] += f, s->h[6] += g, s->h[7] += h;
}

void gdl_sha256_init(GdlSha256 *s)
{
    static const uint32_t h0[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->h, h0, sizeof h0);
    s->bytes = 0;
    s->n = 0;
}

void gdl_sha256_update(GdlSha256 *s, const void *data, size_t n)
{
    const unsigned char *p = (const unsigned char *)data;

    s->bytes += n;
    if (s->n) {
        size_t take = 64 - s->n < n ? 64 - s->n : n;
        memcpy(s->buf + s->n, p, take);
        s->n += take;
        p += take;
        n -= take;
        if (s->n < 64)
            return;
        sha_block(s, s->buf);
        s->n = 0;
    }
    while (n >= 64) {
        sha_block(s, p);
        p += 64;
        n -= 64;
    }
    memcpy(s->buf, p, n);
    s->n = n;
}

void gdl_sha256_final(GdlSha256 *s, unsigned char out[32])
{
    uint64_t bits = s->bytes * 8;
    unsigned char pad[72];
    size_t padn = (s->n < 56 ? 56 : 120) - s->n;
    int i;

    memset(pad, 0, sizeof pad);
    pad[0] = 0x80;
    for (i = 0; i < 8; i++)
        pad[padn + i] = (unsigned char)(bits >> (56 - 8 * i));
    gdl_sha256_update(s, pad, padn + 8);
    for (i = 0; i < 8; i++) {
        out[4 * i] = (unsigned char)(s->h[i] >> 24);
        out[4 * i + 1] = (unsigned char)(s->h[i] >> 16);
        out[4 * i + 2] = (unsigned char)(s->h[i] >> 8);
        out[4 * i + 3] = (unsigned char)s->h[i];
    }
}

void gdl_sha256_hex(const unsigned char d[32], char out[65])
{
    static const char hx[] = "0123456789abcdef";
    int i;

    for (i = 0; i < 32; i++) {
        out[2 * i] = hx[d[i] >> 4];
        out[2 * i + 1] = hx[d[i] & 15];
    }
    out[64] = 0;
}

int gdl_sha256_file(const char *path, char hex[65])
{
    unsigned char d[32], *buf;
    GdlSha256 s;
    FILE *f = fopen(path, "rb");
    size_t n;

    if (!f)
        return -1;
    buf = (unsigned char *)malloc(65536);
    if (!buf) {
        fclose(f);
        return -1;
    }
    gdl_sha256_init(&s);
    while ((n = fread(buf, 1, 65536, f)) > 0)
        gdl_sha256_update(&s, buf, n);
    n = (size_t)ferror(f);
    fclose(f);
    free(buf);
    if (n)
        return -1;
    gdl_sha256_final(&s, d);
    gdl_sha256_hex(d, hex);
    return 0;
}

/* ---- SHA256SUMS ---- */

int gdl_sums_lookup(const char *text, const char *name, char hex[65])
{
    const char *line = text;
    size_t nl = strlen(name);

    while (line && *line) {
        const char *end = strchr(line, '\n'), *p = line, *q;
        size_t len = end ? (size_t)(end - line) : strlen(line);
        int i;

        while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == ' ' || line[len - 1] == '\t'))
            len--;
        for (i = 0; i < 64 && p < line + len && isxdigit((unsigned char)*p); i++)
            p++;
        if (i == 64 && p < line + len && (*p == ' ' || *p == '\t')) {
            q = p;
            while (q < line + len && (*q == ' ' || *q == '\t'))
                q++;
            if (q < line + len && *q == '*')
                q++;
            if ((size_t)(line + len - q) == nl && memcmp(q, name, nl) == 0) {
                for (i = 0; i < 64; i++)
                    hex[i] = (char)tolower((unsigned char)line[i]);
                hex[64] = 0;
                return 0;
            }
        }
        line = end ? end + 1 : NULL;
    }
    return -1;
}

/* ---- the release JSON ---- */

typedef struct Js {
    const char *p, *end;
    int bad;
} Js;

static void js_ws(Js *j)
{
    while (j->p < j->end && (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r'))
        j->p++;
}

static int js_peek(Js *j)
{
    js_ws(j);
    return j->p < j->end ? (unsigned char)*j->p : -1;
}

static int js_eat(Js *j, char c)
{
    if (js_peek(j) != (unsigned char)c) {
        j->bad = 1;
        return 0;
    }
    j->p++;
    return 1;
}

static void put_utf8(char *out, size_t cap, size_t *n, unsigned cp)
{
    unsigned char b[4];
    int k = 0, i;

    if (cp < 0x80)
        b[k++] = (unsigned char)cp;
    else if (cp < 0x800) {
        b[k++] = (unsigned char)(0xC0 | cp >> 6);
        b[k++] = (unsigned char)(0x80 | (cp & 63));
    } else {
        b[k++] = (unsigned char)(0xE0 | cp >> 12);
        b[k++] = (unsigned char)(0x80 | ((cp >> 6) & 63));
        b[k++] = (unsigned char)(0x80 | (cp & 63));
    }
    for (i = 0; i < k; i++)
        if (out && *n + 1 < cap)
            out[(*n)++] = (char)b[i];
}

/* A string into out (cut to cap, NUL-terminated; out may be NULL). */
static void js_string(Js *j, char *out, size_t cap)
{
    size_t n = 0;

    if (!js_eat(j, '"'))
        return;
    while (j->p < j->end && *j->p != '"') {
        char c = *j->p++;
        if (c == '\\' && j->p < j->end) {
            char e = *j->p++;
            unsigned cp = 0;
            int i;
            switch (e) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'u':
                for (i = 0; i < 4 && j->p < j->end; i++) {
                    char h = *j->p++;
                    cp = cp * 16 + (unsigned)(h <= '9' ? h - '0' : (h | 32) - 'a' + 10);
                }
                put_utf8(out, cap, &n, cp);
                continue;
            default: c = e; break;
            }
        }
        if (out && n + 1 < cap)
            out[n++] = c;
    }
    if (out && cap)
        out[n] = 0;
    if (j->p >= j->end)
        j->bad = 1;
    else
        j->p++;
}

static void js_skip(Js *j, int depth);

static long long js_number(Js *j)
{
    long long v = 0;
    int neg = 0;

    js_ws(j);
    if (j->p < j->end && *j->p == '-') {
        neg = 1;
        j->p++;
    }
    while (j->p < j->end && *j->p >= '0' && *j->p <= '9')
        v = v * 10 + (*j->p++ - '0');
    /* Fractions and exponents: skipped. */
    while (j->p < j->end && strchr(".eE+-0123456789", *j->p))
        j->p++;
    return neg ? -v : v;
}

static void js_skip(Js *j, int depth)
{
    int c = js_peek(j);

    if (depth > 64 || j->bad) {
        j->bad = 1;
        return;
    }
    if (c == '"') {
        js_string(j, NULL, 0);
    } else if (c == '{' || c == '[') {
        char close = c == '{' ? '}' : ']';
        j->p++;
        if (js_peek(j) == close) {
            j->p++;
            return;
        }
        for (;;) {
            if (c == '{') {
                js_string(j, NULL, 0);
                js_eat(j, ':');
            }
            js_skip(j, depth + 1);
            if (j->bad)
                return;
            if (js_peek(j) == ',') {
                j->p++;
                continue;
            }
            js_eat(j, close);
            return;
        }
    } else if (c == '-' || (c >= '0' && c <= '9')) {
        js_number(j);
    } else if (c == 't' || c == 'f' || c == 'n') {
        while (j->p < j->end && isalpha((unsigned char)*j->p))
            j->p++;
    } else {
        j->bad = 1;
    }
}

static void js_asset(Js *j, GdlUpdateAsset *a)
{
    char key[64];

    memset(a, 0, sizeof *a);
    if (!js_eat(j, '{'))
        return;
    if (js_peek(j) == '}') {
        j->p++;
        return;
    }
    for (;;) {
        js_string(j, key, sizeof key);
        js_eat(j, ':');
        if (j->bad)
            return;
        if (!strcmp(key, "name") && js_peek(j) == '"')
            js_string(j, a->name, sizeof a->name);
        else if (!strcmp(key, "browser_download_url") && js_peek(j) == '"')
            js_string(j, a->url, sizeof a->url);
        else if (!strcmp(key, "url") && js_peek(j) == '"')
            js_string(j, a->api_url, sizeof a->api_url);
        else if (!strcmp(key, "size") && js_peek(j) != '"')
            a->size = js_number(j);
        else
            js_skip(j, 2);
        if (j->bad)
            return;
        if (js_peek(j) == ',') {
            j->p++;
            continue;
        }
        js_eat(j, '}');
        return;
    }
}

int gdl_release_parse(const char *json, size_t n, GdlRelease *r)
{
    Js j = {json, json + n, 0};
    char key[64];

    memset(r, 0, sizeof *r);
    if (!js_eat(&j, '{'))
        return -1;
    if (js_peek(&j) == '}')
        return -1;
    for (;;) {
        js_string(&j, key, sizeof key);
        js_eat(&j, ':');
        if (j.bad)
            return -1;
        if (!strcmp(key, "tag_name") && js_peek(&j) == '"') {
            js_string(&j, r->tag, sizeof r->tag);
        } else if (!strcmp(key, "html_url") && js_peek(&j) == '"') {
            js_string(&j, r->page, sizeof r->page);
        } else if (!strcmp(key, "body") && js_peek(&j) == '"') {
            /* GitHub allows 125000 characters; the pages show the start. */
            enum { BODY_MAX = 32768 };
            char *md = (char *)malloc(BODY_MAX);
            if (md) {
                js_string(&j, md, BODY_MAX);
                gdl_release_notes(md, r->notes, sizeof r->notes);
                free(md);
            } else {
                js_skip(&j, 1);
            }
        } else if (!strcmp(key, "assets") && js_peek(&j) == '[') {
            j.p++;
            if (js_peek(&j) == ']')
                j.p++;
            else
                for (;;) {
                    GdlUpdateAsset a;
                    js_asset(&j, &a);
                    if (j.bad)
                        return -1;
                    if (a.name[0] && r->nassets < GDL_UPDATE_MAX_ASSETS)
                        r->assets[r->nassets++] = a;
                    if (js_peek(&j) == ',') {
                        j.p++;
                        continue;
                    }
                    js_eat(&j, ']');
                    break;
                }
        } else {
            js_skip(&j, 1);
        }
        if (j.bad)
            return -1;
        if (js_peek(&j) == ',') {
            j.p++;
            continue;
        }
        if (!js_eat(&j, '}'))
            return -1;
        break;
    }
    if (!r->tag[0])
        return -1;
    snprintf(r->version, sizeof r->version, "%s", r->tag + (r->tag[0] == 'v' || r->tag[0] == 'V'));
    return 0;
}

const GdlUpdateAsset *gdl_release_asset(const GdlRelease *r, const char *name)
{
    int i;

    for (i = 0; i < r->nassets; i++)
        if (!strcmp(r->assets[i].name, name))
            return &r->assets[i];
    return NULL;
}

/* ---- the feed and the token ---- */

const char *gdl_update_url(const char *setting)
{
    const char *e = getenv("GDL_UPDATE_URL");

    if (e && *e)
        return e;
    if (setting && *setting)
        return setting;
    return gdl_update_default_url();
}

const char *gdl_update_token(const char *user_dir)
{
    static char tok[256];
    const char *e = getenv("GDL_UPDATE_TOKEN");
    char path[1100];
    FILE *f;
    size_t n;

    if (e && *e) {
        snprintf(tok, sizeof tok, "%s", e);
        return tok;
    }
    if (!user_dir || !*user_dir)
        return NULL;
    snprintf(path, sizeof path, "%s/update-token.txt", user_dir);
    f = fopen(path, "rb");
    if (!f)
        return NULL;
    n = fread(tok, 1, sizeof tok - 1, f);
    fclose(f);
    tok[n] = 0;
    tok[strcspn(tok, "\r\n \t")] = 0;
    return tok[0] ? tok : NULL;
}

/* ---- fetching ---- */

int gdl_update_fetch(const char *url, const char *token, GdlRelease *r, int *newer, char *err, int errsz)
{
    char *body = NULL;
    size_t len = 0;
    int bad;

    *newer = 0;
    if (gdl_http_get(url, "application/vnd.github+json", token, NULL, &body, &len, NULL, NULL, err, errsz) != 0)
        return -1;
    bad = gdl_release_parse(body, len, r);
    free(body);
    if (bad) {
        snprintf(err, (size_t)errsz, "the release feed isn't a release (no tag_name)");
        return -1;
    }
    *newer = gdl_version_compare(r->version, gdl_update_current()) > 0;
    return 0;
}

/* An asset's route: the API's copy with a token (it works for a private
 * repo, and redirects to the download host, which gets no token), else
 * the public download link. */
static const char *asset_route(const GdlUpdateAsset *a, const char *token, const char **accept)
{
    if (token && a->api_url[0] && gdl_http_token_allowed(a->api_url)) {
        *accept = "application/octet-stream";
        return a->api_url;
    }
    *accept = "*/*";
    return a->url;
}

char *gdl_update_fetch_sums(const GdlRelease *r, const char *token, char *err, int errsz)
{
    const GdlUpdateAsset *a = gdl_release_asset(r, "SHA256SUMS");
    const char *accept, *url;
    char *body = NULL;
    size_t len;

    if (!a) {
        snprintf(err, (size_t)errsz, "release %s has no SHA256SUMS", r->tag);
        return NULL;
    }
    url = asset_route(a, token, &accept);
    if (gdl_http_get(url, accept, token, NULL, &body, &len, NULL, NULL, err, errsz) != 0)
        return NULL;
    return body;
}

int gdl_update_download(const GdlRelease *r, const char *sums, const char *name, const char *dest,
                        const char *token, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    const GdlUpdateAsset *a = gdl_release_asset(r, name);
    const char *accept, *url;
    char want[65], got[65] = "";

    if (!a) {
        snprintf(err, (size_t)errsz, "release %s has no %s", r->tag, name);
        return -1;
    }
    if (gdl_sums_lookup(sums, name, want) != 0) {
        snprintf(err, (size_t)errsz, "%s isn't in the release's SHA256SUMS", name);
        return -1;
    }
    url = asset_route(a, token, &accept);
    if (gdl_http_get(url, accept, token, dest, NULL, NULL, progress, user, err, errsz) != 0)
        return -1;
    if (gdl_sha256_file(dest, got) != 0 || strcmp(got, want) != 0) {
        remove(dest);
        snprintf(err, (size_t)errsz, "%s doesn't match SHA256SUMS (got %.12s..., want %.12s...)", name, got, want);
        return -1;
    }
    return 0;
}

int gdl_update_self_download(const GdlRelease *r, const char *name, const char *self, const char *token,
                             GdlHttpProgress progress, void *user, char *err, int errsz)
{
    char next[1100];
    char *sums = gdl_update_fetch_sums(r, token, err, errsz);
    int rc;

    if (!sums)
        return -1;
    snprintf(next, sizeof next, "%s.new", self);
    rc = gdl_update_download(r, sums, name, next, token, progress, user, err, errsz);
    free(sums);
    return rc;
}

/* ---- putting a file in place ---- */

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

static int move_file(const char *from, const char *to)
{
#ifdef _WIN32
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) ? 0 : -1;
#else
    return rename(from, to);
#endif
}

int gdl_update_replace(const char *target, const char *newfile, char *err, int errsz)
{
    char old[1100];
    int had = file_exists(target);

    snprintf(old, sizeof old, "%s.old", target);
    if (had) {
        remove(old);
        if (move_file(target, old) != 0) {
            snprintf(err, (size_t)errsz, "couldn't move %s aside (%s)", target, strerror(errno));
            return -1;
        }
    }
    if (move_file(newfile, target) != 0) {
        snprintf(err, (size_t)errsz, "couldn't put the new %s in place (%s)", target, strerror(errno));
        if (had)
            move_file(old, target);
        return -1;
    }
    if (had)
        remove(old); /* fails for a running program; its next start removes it */
    return 0;
}
