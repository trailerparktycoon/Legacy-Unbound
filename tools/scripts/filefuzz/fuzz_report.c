/* Problem reports (src/report): any text in a player's files, scrubbed,
 * packed and sent. The sync key, a pairing code and the home folder put
 * somewhere in it are never in the report, the gzip writer's output reads
 * back with zlib as what went in, the bundle's manifest is JSON that fits
 * its files, the public form's link stays a link, and any answer from the
 * service ends the sending with a sentence.
 *
 * An input: a byte that picks the file's name and what is put in, one for
 * where, two for the answers' statuses, a byte of length and the answers'
 * text, then the file.
 *
 * SOURCES: src/report/report.c src/report/report_gz.c src/report/report_inputs.c src/report/report_net.c src/update/update_core.c
 * LIBS: -lz -lm
 */
#include "filefuzz.h"
#include "gdl_report.h"
#include "gdl_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define MUST(c)                                                                                                        \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            fprintf(stderr, "%s:%d: not so: %s\n", __FILE__, __LINE__, #c);                                            \
            abort();                                                                                                   \
        }                                                                                                              \
    } while (0)
#define KEY "8D2KXQ7MNP4RT0VW3YZ6"
#define HOME "/home/username"

/* ---- what the report library needs of the rest ---- */

const char *gdl_version(void) { return "1.4.0"; }
int gdl_http_available(void) { return 1; }
/* update_core.c is only here for its SHA-256 (the proof of work): nothing
 * calls what else it needs. */
size_t gdl_release_notes(const char *md, char *out, size_t cap) { (void)md, (void)out, (void)cap; abort(); }
const char *gdl_update_default_url(void) { abort(); }
const char *gdl_update_current(void) { abort(); }
int gdl_http_token_allowed(const char *url) { (void)url; abort(); }
int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    (void)url, (void)accept, (void)token, (void)save_path, (void)body, (void)len, (void)progress, (void)user;
    (void)err, (void)errsz;
    abort();
}

static const uint8_t *answers;
static size_t answers_n;
static int statuses[2], asked;

/* The first half of the text answers the challenge, the rest the report. */
int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz)
{
    static const int codes[] = {200, 200, 200, 503, 404, 500, 413, 429, 0, -1};
    size_t half = answers_n / 2, k = asked ? answers_n - half : half;

    MUST(asked < 2 && strstr(url, asked ? "/v1/report" : "/v1/challenge"));
    MUST(!asked || (headers && n > 8 && data));
    if (statuses[asked] == 255) {
        snprintf(err, (size_t)errsz, "%s: Couldn't connect to server", url);
        return -1;
    }
    *status = codes[statuses[asked] % (int)(sizeof codes / sizeof codes[0])];
    MUST((*body = (char *)malloc(k + 1)) != NULL);
    memcpy(*body, answers + (asked ? half : 0), k);
    (*body)[k] = 0;
    *len = k;
    err[0] = 0;
    asked++;
    return 0;
}

/* ---- checks ---- */

static unsigned char *unzip(const unsigned char *gz, size_t n, size_t want)
{
    unsigned char *out = (unsigned char *)malloc(want + 16);
    z_stream z;

    memset(&z, 0, sizeof z);
    MUST(out && inflateInit2(&z, 16 + MAX_WBITS) == Z_OK);
    z.next_in = (Bytef *)gz;
    z.avail_in = (uInt)n;
    z.next_out = out;
    z.avail_out = (uInt)want + 16;
    MUST(inflate(&z, Z_FINISH) == Z_STREAM_END); /* its check and size too */
    MUST(z.total_out == want && z.avail_in == 0);
    inflateEnd(&z);
    return out;
}

/* One JSON value at p: where it ends. */
static const char *json(const char *p, const char *end, int depth)
{
    MUST(p < end && depth < 8);
    if (*p == '"') {
        for (p++; p < end && *p != '"'; p++) {
            MUST((unsigned char)*p >= 0x20);
            if (*p == '\\') {
                p++;
                MUST(p < end && strchr("\"\\/bfnrtu", *p) && *p);
                for (int i = 0; *p == 'u' && i < 4; i++)
                    MUST(end - p > 4 && strchr("0123456789abcdefABCDEF", p[1 + i]) && p[1 + i]);
            }
        }
        MUST(p < end);
        return p + 1;
    }
    if (*p == '{' || *p == '[') {
        char close = *p == '{' ? '}' : ']';
        p++;
        while (*p != close) {
            if (close == '}') {
                MUST(*p == '"');
                p = json(p, end, depth + 1);
                MUST(p < end && *p == ':');
                p++;
            }
            p = json(p, end, depth + 1);
            MUST(p < end && (*p == ',' || *p == close));
            if (*p == ',') {
                p++;
                MUST(p < end && *p != close);
            }
        }
        return p + 1;
    }
    MUST(*p >= '0' && *p <= '9');
    while (p < end && *p >= '0' && *p <= '9')
        p++;
    return p;
}

/* The bundle, read back. */
static void read_back(const GdlReport *r, const unsigned char *b, size_t n)
{
    size_t head, at;

    MUST(n > 8 && !memcmp(b, "LUR1", 4));
    head = b[4] | b[5] << 8 | b[6] << 16 | (size_t)b[7] << 24;
    MUST(head <= n - 8);
    MUST(json((const char *)b + 8, (const char *)b + 8 + head, 0) == (const char *)b + 8 + head);
    at = 8 + head;
    for (int i = 0; i < r->nfiles; i++) {
        unsigned char *plain, *gz;
        size_t gn;
        MUST(gdl_report_gzip((const unsigned char *)r->files[i].data, r->files[i].size, &gz, &gn) == 0);
        if (at + gn > n || memcmp(b + at, gz, gn)) { /* one that was cut to fit has other bytes */
            free(gz);
            return;
        }
        free(gz);
        plain = unzip(b + at, gn, r->files[i].size);
        MUST(!memcmp(plain, r->files[i].data, r->files[i].size));
        free(plain);
        at += gn;
    }
    MUST(at == n);
}

static void inputs_of(const uint8_t *d, size_t n)
{
    static char path[300];
    char said[1400], *text, *b, *e;
    unsigned char *gz;
    size_t tn, gn = 0;
    GdlReport r;
    struct stat st;
    FILE *f;

    if (!path[0])
        snprintf(path, sizeof path, "%s/filefuzz-dump-%d.txt", stat("/dev/shm", &st) == 0 ? "/dev/shm" : "/tmp",
                 (int)getpid());
    unlink(path);
    MUST(gdl_report_inputs_append(path, d, n, 0, 100, NULL, said, sizeof said) == 0 && said[0]);
    if (!(f = fopen(path, "rb")))
        return; /* beside it: too long for a report */
    text = (char *)malloc(1u << 20);
    MUST(text != NULL);
    tn = fread(text, 1, (1u << 20) - 1, f);
    text[tn] = 0;
    fclose(f);
    unlink(path);
    /* Into a report as it is. */
    gdl_report_init(&r, NULL, "gpu");
    MUST(gdl_report_add(&r, "desync-100-host.txt", text, tn) == 0);
    MUST(r.files[0].size == tn && !memcmp(r.files[0].data, text, tn));
    b = strstr(r.files[0].data, GDL_REPORT_INPUTS_BEGIN "\n");
    e = strstr(r.files[0].data, GDL_REPORT_INPUTS_END);
    if (n) {
        unsigned bits = 0, have = 0;
        MUST(b && e && e > b);
        MUST((gz = (unsigned char *)malloc(tn)) != NULL);
        for (b += sizeof GDL_REPORT_INPUTS_BEGIN; b < e; b++) {
            static const char set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            const char *at = strchr(set, *b);
            if (*b == '\n' || *b == '=')
                continue;
            MUST(at != NULL);
            bits = bits << 6 | (unsigned)(at - set);
            if ((have += 6) >= 8)
                gz[gn++] = (unsigned char)(bits >> (have -= 8));
        }
        text = (char *)realloc(text, n + 16);
        {
            unsigned char *plain = unzip(gz, gn, n);
            MUST(!memcmp(plain, d, n));
            free(plain);
        }
        free(gz);
    }
    free(text);
    gdl_report_free(&r);
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t size)
{
    static const char *const names[] = {"gdl.log", "gdl.ini", "last-run.log", "crash-20261210-180501.txt"};
    static const char *const planted[] = {KEY, "8D2KX-Q7MNP-4RT0V-W3YZ6", "K7QM-3XRA", "8d2kxq7mnp4rt0vw3yz6",
                                          HOME, "/" HOME "/"};
    /* Around it: nothing a key, a name or the inputs' base64 goes on with. */
    static const char around[] = " \"'()<>[]{}:;,|";
    unsigned pick, where;
    size_t tn, at, on, bn;
    char *text, *out, q[64]; /* what is planted, with what is around it */
    unsigned char *gz, *bundle = NULL;
    const char *what, *name;
    char code[64], err[300], url[GDL_REPORT_URL_MAX + 1];
    volatile int cancel = 0;
    GdlReport r;

    if (size < 6)
        return 0;
    pick = d[0];
    where = d[1];
    statuses[0] = d[2];
    statuses[1] = d[3];
    answers_n = d[4] < size - 5 ? d[4] : size - 5;
    answers = d + 5;
    d += 5 + answers_n;
    size -= 5 + answers_n;
    name = names[pick % 4];
    what = planted[pick / 4 % 6];

    /* The text, with what is planted in it. */
    MUST((text = (char *)malloc(size + 64)) != NULL);
    at = size * where / 255;
    memcpy(text, d, at);
    tn = at;
    snprintf(q, sizeof q, "%c%s%c", around[where % (sizeof around - 1)], what,
             around[(where >> 4) % (sizeof around - 1)]);
    memcpy(text + tn, q, strlen(q));
    tn += strlen(q);
    memcpy(text + tn, d + at, size - at);
    tn += size - at;
    text[tn] = 0;

    /* As it is found in a file. */
    setenv("HOME", HOME, 1);
    setenv("USER", "username", 1);
    gdl_report_init(&r, NULL, "gpu \"x\"\x01\xFF");
    MUST(!strcmp(r.home, HOME));
    MUST(gdl_report_add(&r, name, text, tn) == 0);
    MUST(r.nfiles == 1 && strlen(r.files[0].data) == r.files[0].size && r.files[0].size <= (1536u << 10));
    out = r.files[0].data;
    MUST(!strstr(out, q));

    /* Hidden once, there's nothing more to hide. */
    {
        size_t n1, n2;
        char *once = gdl_report_hide(text, tn, &n1), *twice = once ? gdl_report_hide(once, n1, &n2) : NULL;
        MUST(once && twice && strlen(once) == n1);
        MUST(n1 == n2 && !memcmp(once, twice, n1));
        MUST(pick / 4 % 6 >= 4 || !strstr(once, q));
        free(once);
        free(twice);
    }

    /* Typed as the description, and in the public form's link. */
    gdl_report_set_description(&r, text);
    MUST(pick / 4 % 6 >= 4 || !strstr(r.description, q)); /* the player may write of the folder */
    for (const char *p = r.description; *p; p++)
        MUST((unsigned char)*p >= 0x20 || *p == '\n' || *p == '\t');
    on = gdl_report_issue_url(url, sizeof url, "LU-7K3FQ-9M2XA", "linux", "1.4.0", pick & 128 ? NULL : text, where & 1);
    MUST(on == strlen(url) && on < GDL_REPORT_URL_MAX && !strncmp(url, "https://github.com/", 19));
    for (const char *p = url; *p; p++)
        MUST((unsigned char)*p > ' ' && (unsigned char)*p < 0x7F && !strchr("<>\"\\^`{|}", *p));
    {
        char *w = url;
        for (const char *p = url; *p; p++, w++) { /* as the form gets it */
            unsigned v;
            *w = *p == '+' ? ' ' : *p;
            if (*p == '%') {
                MUST(sscanf(p + 1, "%2x", &v) == 1);
                *w = v ? (char)v : ' ';
                p += 2;
            }
        }
        *w = 0;
    }
    MUST(pick / 4 % 6 >= 4 || !strstr(url, q));

    /* Packed, read back, sent. */
    MUST(gdl_report_pack(&r, &bundle, &bn) == 0);
    read_back(&r, bundle, bn);
    asked = 0;
    {
        /* A hard proof of work isn't worth the wait here. */
        const char *bits = NULL;
        char half[200];
        size_t k = answers_n / 2 < sizeof half - 1 ? answers_n / 2 : sizeof half - 1;
        memcpy(half, answers, k);
        half[k] = 0;
        for (const char *p = half; (p = strstr(p, "\"bits\"")) != NULL; p++) {
            bits = p + 6;
            break;
        }
        if (bits)
            bits += strspn(bits, " :");
        cancel = bits && strtoll(bits, NULL, 10) > 6;
    }
    {
        int s = gdl_report_send("https://service.test/", bundle, bn, code, sizeof code, &cancel, err, sizeof err);
        MUST(s == GDL_REPORT_SENT ? !strncmp(code, "LU-", 3) : !code[0] && err[0]);
    }
    free(bundle);
    gdl_report_free(&r);

    /* The gzip writer alone, on the bytes as they are. */
    MUST(gdl_report_gzip(d, size, &gz, &bn) == 0);
    MUST(gdl_report_crc32(d, size) == crc32(0, d, (uInt)size));
    {
        unsigned char *plain = unzip(gz, bn, size);
        MUST(!memcmp(plain, d, size));
        free(plain);
    }
    free(gz);
    if (where % 4 == 3)
        inputs_of(d, size);
    /* Any name: only those on the list. */
    {
        char any[64];
        size_t k = size < sizeof any - 1 ? size : sizeof any - 1;
        memcpy(any, d, k);
        any[k] = 0;
        MUST(!gdl_report_name_allowed(any) || (!strpbrk(any, "/\\:") && !strstr(any, "..")));
    }
    free(text);
    return 0;
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    static const struct {
        uint8_t pick, where, s0, s1;
        const char *answers, *text;
    } s[] = {
        {0, 130, 0, 0, "{\"challenge\":\"00ff\",\"bits\":2}  {\"code\":\"LU-7K3FQ-9M2XA\"}   ",
         "gdl: version 1.4.0\ngdl: settings from " HOME "/.local/share/gdl-port/gdl/gdl.ini\nusername is here\n"},
        {1, 0x83, 0, 5, "{\"challenge\":\"00ff\",\"bits\":0} {\"error\":\"the disk is full\"}   ",
         "[sync]\nkey = " KEY "\nurl = https://me:word" "@" "service.test/v1/key/" KEY "\n[video]\nscale = 4\n"},
        {18, 0xC7, 3, 0, "{\"error\":\"reports are off\"}",
         "\\\\home\\\\username\\\\x C:\\Users\\username\\y //home//username//z GDL_SYNC_KEY=" KEY " run\n"},
        {23, 0x1F, 255, 0, "",
         "gdl: crash: #0 gdl+0x1a2b3c rip 0x00007ff6b1c2d3e4\ncode K7QM-3XRA /v1/pair/K7QM3XRA ghp_0123456789abcdefghij\n"},
        {8, 0x43, 4, 9, "<html>sign in</html>",
         GDL_REPORT_INPUTS_BEGIN "\nH4sIAAAAAAAA/0tMTEpOSU1Lz8jMys7Jzcsvsvv\n" GDL_REPORT_INPUTS_END "\nafter\n"},
        {0x83, 0x20, 0, 0, "{\"challenge\":\"zz\",\"bits\":99999999999999999999}", "\xF0\x9F\x8E\xAE \xE2\x82 \xFF\xFE caf\xC3\xA9 \xED\xA0\x80\n"},
    };
    size_t an, tn;

    if (i >= sizeof s / sizeof s[0])
        return 0;
    an = strlen(s[i].answers);
    tn = strlen(s[i].text);
    if (5 + an + tn > max)
        return 0;
    out[0] = s[i].pick;
    out[1] = s[i].where;
    out[2] = s[i].s0;
    out[3] = s[i].s1;
    out[4] = (uint8_t)an;
    memcpy(out + 5, s[i].answers, an);
    memcpy(out + 5 + an, s[i].text, tn);
    return 5 + an + tn;
}
