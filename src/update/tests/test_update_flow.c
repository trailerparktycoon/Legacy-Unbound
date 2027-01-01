/* The updater's steps over HTTP (gdl_update.h, docs/updater.md), which every
 * platform's updates stand on: the look for a newer release, SHA256SUMS, a
 * file downloaded and checked, and the new program put in the old one's
 * place. A release server in memory replaces all of gdl_http_*, so nothing
 * here uses the network. What needs no server (comparing versions, reading
 * the feed's JSON, SHA-256 itself) is test_update.c's. */
#include "gdl_update.h"
#include "lc_test.h"

#define FEED "https://api.github.com/repos/o/r/releases/latest"
#define LINKS "https://github.com/o/r/releases/download/v1.3.0/"
#define API "https://api.github.com/repos/o/r/releases/assets/"
#define TOKEN "a-token"
#define WIN_ZIP "legacy-unbound-windows-x64.zip"

/* ---- the release server ---- */

enum {
    WHOLE,   /* sends all of it */
    MISSING, /* says HTTP 404 */
    DOWN,    /* never answers */
    BROKEN,  /* stops halfway, and says so */
    CUT,     /* stops halfway, and says all went well */
    TAKEN    /* sends all of it, and a virus scanner takes the file away at once */
};

typedef struct Page {
    char url[160];
    const void *data;
    size_t n;
    int how;
    int locked; /* only for the token, as everything in a private repository is */
    int asset;  /* GitHub's API: the file when asked for as an octet-stream, else JSON about it */
} Page;

typedef struct Asked {
    char url[160], accept[48], token[32];
} Asked;

static Page pages[16];
static int npages;
static Asked asked[32];
static int nasked;

static Page *page(const char *url)
{
    int i;

    for (i = 0; i < npages; i++)
        if (!strcmp(pages[i].url, url))
            return &pages[i];
    return NULL;
}

/* data at url, in place of what was there. */
static Page *serve(const char *url, const void *data, size_t n)
{
    Page *p = page(url);

    if (!p) {
        p = &pages[npages++];
        snprintf(p->url, sizeof p->url, "%s", url);
    }
    p->data = data;
    p->n = n;
    p->how = WHOLE;
    p->locked = p->asset = 0;
    return p;
}

/* How many requests went to addresses that begin with start. */
static int asks(const char *start)
{
    int i, n = 0;

    for (i = 0; i < nasked; i++)
        n += strncmp(asked[i].url, start, strlen(start)) == 0;
    return n;
}

int gdl_http_token_allowed(const char *url)
{
    static const char api[] = "https://api.github.com/";

    return url && strncmp(url, api, sizeof api - 1) == 0;
}

/* Keeps what gdl_update.h says of the real one: save_path gets the whole
 * answer or isn't touched, and err says why it failed. */
int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    static const char about[] = "{\"id\": 11, \"state\": \"uploaded\"}";
    const Page *p = page(url);
    int known = token && !strcmp(token, TOKEN) && gdl_http_token_allowed(url);
    const void *data;
    size_t n;

    if (nasked < (int)(sizeof asked / sizeof asked[0])) {
        Asked *a = &asked[nasked++];
        snprintf(a->url, sizeof a->url, "%s", url);
        snprintf(a->accept, sizeof a->accept, "%s", accept ? accept : "");
        snprintf(a->token, sizeof a->token, "%s", token ? token : "");
    }
    err[0] = 0;
    if (body)
        *body = NULL;
    if (p && p->how == DOWN) {
        snprintf(err, (size_t)errsz, "no answer from the server");
        return -1;
    }
    if (!p || p->how == MISSING || (p->locked && !known)) {
        snprintf(err, (size_t)errsz, "%s answered HTTP 404", url);
        return -1;
    }
    data = p->data;
    n = p->n;
    if (p->asset && (!accept || strcmp(accept, "application/octet-stream") != 0)) {
        data = about;
        n = sizeof about - 1;
    }
    if (progress && progress(user, (long long)(n / 2), (long long)n)) {
        snprintf(err, (size_t)errsz, "cancelled");
        return -1;
    }
    if (p->how == BROKEN) {
        snprintf(err, (size_t)errsz, "the download broke off");
        return -1;
    }
    if (p->how == CUT)
        n /= 2;
    else if (progress)
        progress(user, (long long)n, (long long)n);
    if (save_path) {
        FILE *f = fopen(save_path, "wb");
        if (!f || fwrite(data, 1, n, f) != n) {
            fprintf(stderr, "CHECK failed: the server can't write %s\n", save_path);
            exit(1);
        }
        fclose(f);
        if (p->how == TAKEN)
            remove(save_path);
    } else {
        *body = (char *)malloc(n + 1);
        if (!*body)
            exit(1);
        memcpy(*body, data, n);
        (*body)[n] = 0;
        *len = n;
    }
    return 0;
}

/* An update only ever gets. */
int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    (void)headers, (void)data, (void)n, (void)max, (void)want_header, (void)header_out, (void)header_n;
    (void)status, (void)body, (void)len;
    fprintf(stderr, "CHECK failed: the updater sent a %s to %s\n", method, url);
    lt_failures++;
    snprintf(err, (size_t)errsz, "not here");
    return -1;
}

int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz)
{
    return gdl_http_request("POST", url, headers, data, n, 0, NULL, NULL, 0, status, body, len, err, errsz);
}

int gdl_http_available(void)
{
    return 1;
}

void gdl_http_cleanup(void)
{
}

/* ---- the release ---- */

/* The new programs: over 64 KB, with bytes that reading or writing them as
 * text would change. */
static unsigned char nro[100000], zip[70000];
static char json[4096], sums[512];

static void fill(unsigned char *p, size_t n, unsigned step)
{
    size_t i;

    for (i = 0; i < n; i++)
        p[i] = (unsigned char)(i * step + i / 256);
    memcpy(p + 200, "\r\n\n\x1a\0\r", 6);
}

static void hash(const void *data, size_t n, char hex[65])
{
    GdlSha256 h;
    unsigned char d[32];

    gdl_sha256_init(&h);
    gdl_sha256_update(&h, data, n);
    gdl_sha256_final(&h, d);
    gdl_sha256_hex(d, hex);
}

/* A release as the project makes them: the programs and their SHA256SUMS,
 * each with its public link and the API's copy at api and a number (api "":
 * the feed gives none). without: a file it lacks, or NULL. */
static void publish(const char *tag, const char *api, const char *without)
{
    static const char *const names[] = {WIN_ZIP, "gdl.nro", "SHA256SUMS"};
    const void *data[] = {zip, nro, sums};
    size_t n[] = {sizeof zip, sizeof nro, 0}, k;
    char hz[65], hn[65], url[160], copy[160];
    const char *sep = "";
    int i;

    npages = nasked = 0;
    hash(zip, sizeof zip, hz);
    hash(nro, sizeof nro, hn);
    snprintf(sums, sizeof sums, "%s  %s\n%s  %s\n", hz, names[0], hn, names[1]);
    n[2] = strlen(sums);
    k = (size_t)snprintf(json, sizeof json, "{\"tag_name\": \"%s\", \"assets\": [", tag);
    for (i = 0; i < 3; i++) {
        if (without && !strcmp(names[i], without))
            continue;
        snprintf(url, sizeof url, "%s%s", LINKS, names[i]);
        serve(url, data[i], n[i]);
        k += (size_t)snprintf(json + k, sizeof json - k, "%s{\"name\": \"%s\", ", sep, names[i]);
        if (*api) {
            Page *p;
            snprintf(copy, sizeof copy, "%s%d", api, 11 + i);
            p = serve(copy, data[i], n[i]);
            p->locked = p->asset = 1;
            k += (size_t)snprintf(json + k, sizeof json - k, "\"url\": \"%s\", ", copy);
        }
        k += (size_t)snprintf(json + k, sizeof json - k, "\"browser_download_url\": \"%s\"}", url);
        sep = ", ";
    }
    snprintf(json + k, sizeof json - k, "], \"draft\": false}");
    serve(FEED, json, strlen(json));
}

/* ---- the player's side ---- */

static const char running[] = "the program that is running";
static char self[LT_PATH], next[LT_PATH + 8], aside[LT_PATH + 8]; /* it, its .new and its .old */
static GdlRelease rel;
static int newer;
static char err[512];

static int file_is(const char *path, const void *data, size_t n)
{
    size_t got;
    const char *b = lt_read_bytes(path, &got);

    return lt_exists(path) && got == n && memcmp(b, data, n) == 0;
}

static int files_in(const char *dir)
{
    int n = 0;
#ifdef _WIN32
    char p[LT_PATH + 8];
    struct _finddata_t e;
    intptr_t h;

    snprintf(p, sizeof p, "%s/*", dir);
    if ((h = _findfirst(p, &e)) != -1) {
        do {
            n += strcmp(e.name, ".") != 0 && strcmp(e.name, "..") != 0;
        } while (_findnext(h, &e) == 0);
        _findclose(h);
    }
#else
    struct dirent *e;
    DIR *d = opendir(dir);

    if (d) {
        while ((e = readdir(d)) != NULL)
            n += strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0;
        closedir(d);
    }
#endif
    return n;
}

/* A player's folder: v1.2.0, the settings and a save. */
static void install(void)
{
    lt_remove(lt_path("switch"));
    lt_write(self, running);
    lt_write(lt_path("switch/gdl.ini"), "[video]\n");
    lt_write(lt_path("switch/saves/slot1"), "a long game");
}

/* That folder now: its program's version, and how many files are there that
 * weren't. */
static const char *folder(void)
{
    static char now[80];
    const char *program = "no whole program";

    if (file_is(self, running, strlen(running)))
        program = "v1.2.0";
    else if (file_is(self, nro, sizeof nro))
        program = "v1.3.0";
    if (strcmp(lt_read(lt_path("switch/gdl.ini")), "[video]\n") != 0 ||
        strcmp(lt_read(lt_path("switch/saves/slot1")), "a long game") != 0)
        return "the player's own files changed";
    snprintf(now, sizeof now, "%s, %d more", program, files_in(lt_path("switch")) - 3);
    return now;
}

/* The look for an update. An offer from an earlier look must not stay. */
static int look(const char *token)
{
    newer = 1;
    err[0] = 0;
    return gdl_update_fetch(FEED, token, &rel, &newer, err, (int)sizeof err);
}

/* A file as the launcher gets it: SHA256SUMS, then into update/. */
static int get(const char *name, const char *token)
{
    char dest[LT_PATH + 140];
    char *list;
    int rc;

    err[0] = 0;
    list = gdl_update_fetch_sums(&rel, token, err, (int)sizeof err);
    if (!list)
        return -1;
    snprintf(dest, sizeof dest, "%s/%s", lt_path("update"), name);
    rc = gdl_update_download(&rel, list, name, dest, token, NULL, NULL, err, (int)sizeof err);
    free(list);
    return rc;
}

/* As the Switch does: gdl.nro.new beside the running gdl.nro. */
static int get_self(const char *token)
{
    err[0] = 0;
    return gdl_update_self_download(&rel, "gdl.nro", self, token, NULL, NULL, err, (int)sizeof err);
}

/* Names the case when a check failed since before. */
static void say(int before, const char *what)
{
    if (lt_failures != before)
        fprintf(stderr, "  with %.90s\n", what);
}

/* ---- the look for a newer release ---- */

static int offered(const char *current, const char *tag)
{
    lt_setenv("GDL_UPDATE_CURRENT", current);
    publish(tag, API, NULL);
    CHECK_INT(look(NULL), 0);
    return newer;
}

static void offers(void)
{
    CHECK(offered("1.2.0", "v1.3.0"));
    CHECK_STR(rel.version, "1.3.0");
    CHECK(offered("1.9.0", "1.10"));
    CHECK(!offered("1.2.0", "v1.2.0"));
    CHECK(!offered("1.2.0", "v1.2"));
    CHECK(!offered("1.2.0", "v1.1.9"));
    /* Names that say no version, and one that isn't finished. */
    CHECK(!offered("1.2.0", "nightly"));
    CHECK(!offered("1.2.0", "v2.0-rc1"));
    /* Someone's own build is never replaced. */
    CHECK(!offered("dev", "v1.3.0"));
    lt_setenv("GDL_UPDATE_CURRENT", "1.2.0");
}

/* text as the feed's answer: no offer, and a reason. */
static void no_feed(const char *text, int how, const char *why)
{
    int before = lt_failures;

    serve(FEED, text, strlen(text))->how = how;
    CHECK(look(NULL) != 0);
    CHECK(!newer);
    CHECK_HAS(err, why);
    say(before, *text ? text : "an empty feed");
}

static void feed_fails(void)
{
    publish("v1.3.0", API, NULL);
    no_feed(json, DOWN, "no answer");
    no_feed(json, MISSING, "HTTP 404");
    no_feed(json, CUT, "feed");
    no_feed("<html>Sign in to this hotel's Wi-Fi</html>", WHOLE, "feed");
    no_feed("{\"name\": \"v1.3.0\", \"assets\": []}", WHOLE, "feed");
    no_feed("{\"tag_name\": \"\", \"assets\": []}", WHOLE, "feed");
    no_feed("", WHOLE, "feed");
}

/* ---- downloads ---- */

static void good_update(void)
{
    publish("v1.3.0", API, NULL);
    install();
    CHECK(look(NULL) == 0 && newer);
    CHECK_INT(get(WIN_ZIP, NULL), 0);
    CHECK(file_is(lt_path("update/" WIN_ZIP), zip, sizeof zip));
    lt_write(next, "what an earlier update left");
    CHECK_INT(get_self(NULL), 0);
    CHECK(file_is(next, nro, sizeof nro));
    CHECK_STR(folder(), "v1.2.0, 1 more");
    CHECK_INT(gdl_update_replace(self, next, err, (int)sizeof err), 0);
    CHECK_STR(folder(), "v1.3.0, 0 more");
}

/* The release as it is now is refused, for a reason with why in it, and
 * leaves no file behind, in update/ or beside the running program. */
static void refused(const char *what, const char *why)
{
    int before = lt_failures;

    install();
    remove(lt_path("update/gdl.nro"));
    CHECK_INT(look(NULL), 0);
    CHECK(get("gdl.nro", NULL) != 0);
    CHECK_HAS(err, why);
    CHECK(!lt_exists(lt_path("update/gdl.nro")));
    CHECK(get_self(NULL) != 0);
    CHECK_HAS(err, why);
    CHECK_STR(folder(), "v1.2.0, 0 more");
    say(before, what);
}

static void bad_sums(void)
{
    static const char wifi[] = "<html>Sign in to this hotel's Wi-Fi</html>";

    publish("v1.3.0", API, "SHA256SUMS");
    refused("a release that has no SHA256SUMS", "SHA256SUMS");
    /* What can't be checked isn't downloaded first. */
    CHECK_INT(asks(LINKS "gdl.nro"), 0);

    publish("v1.3.0", API, NULL);
    serve(LINKS "SHA256SUMS", sums, (size_t)(strchr(sums, '\n') + 1 - sums));
    refused("a file that SHA256SUMS doesn't list", "gdl.nro");
    CHECK_INT(asks(LINKS "gdl.nro"), 0);

    serve(LINKS "SHA256SUMS", sums, strlen(sums))->how = CUT;
    refused("half of SHA256SUMS", "gdl.nro");
    serve(LINKS "SHA256SUMS", wifi, sizeof wifi - 1);
    refused("a web page for SHA256SUMS", "gdl.nro");
    page(LINKS "SHA256SUMS")->how = DOWN;
    refused("SHA256SUMS out of reach", "no answer");
}

static void bad_files(void)
{
    static unsigned char other[sizeof nro];

    publish("v1.3.0", API, "gdl.nro");
    refused("a release without the file", "gdl.nro");

    publish("v1.3.0", API, NULL);
    memcpy(other, nro, sizeof nro);
    other[sizeof other - 1] ^= 1;
    serve(LINKS "gdl.nro", other, sizeof other);
    refused("one byte changed", "gdl.nro");
    /* In SHA256SUMS, but not under this name. */
    serve(LINKS "gdl.nro", zip, sizeof zip);
    refused("another platform's file", "gdl.nro");
    serve(LINKS "gdl.nro", nro, 0);
    refused("an empty file", "gdl.nro");
    serve(LINKS "gdl.nro", nro, sizeof nro)->how = CUT;
    refused("a download cut short", "gdl.nro");
    page(LINKS "gdl.nro")->how = TAKEN;
    refused("a file that is gone before it's checked", "gdl.nro");
    page(LINKS "gdl.nro")->how = BROKEN;
    refused("a download that broke off", "broke off");
    page(LINKS "gdl.nro")->how = DOWN;
    refused("a server that went away", "no answer");
    page(LINKS "gdl.nro")->how = MISSING;
    refused("a file that was taken down", "gdl.nro");
}

/* The progress bar, and the player's Cancel. */
typedef struct Bar {
    long long got, total;
    int stop;
} Bar;

static int draw_bar(void *user, long long got, long long total)
{
    Bar *b = (Bar *)user;

    b->got = got;
    b->total = total;
    return b->stop;
}

static void bar_and_cancel(void)
{
    Bar b = {0, 0, 0};

    publish("v1.3.0", API, NULL);
    install();
    CHECK_INT(look(NULL), 0);
    CHECK_INT(gdl_update_self_download(&rel, "gdl.nro", self, NULL, draw_bar, &b, err, (int)sizeof err), 0);
    CHECK_INT(b.got, sizeof nro);
    CHECK_INT(b.total, sizeof nro);
    install();
    b.stop = 1;
    CHECK(gdl_update_self_download(&rel, "gdl.nro", self, NULL, draw_bar, &b, err, (int)sizeof err) != 0);
    CHECK_HAS(err, "cancelled");
    CHECK_STR(folder(), "v1.2.0, 0 more");
    /* Update chosen again, and left to finish. */
    b.stop = 0;
    CHECK_INT(gdl_update_self_download(&rel, "gdl.nro", self, NULL, draw_bar, &b, err, (int)sizeof err), 0);
    CHECK(file_is(next, nro, sizeof nro));
}

/* ---- with a token, and without ---- */

/* The file arrives both ways, the launcher's and the Switch's. After the
 * look that is four requests: each asks for SHA256SUMS first. */
static void arrives(const char *token, const char *what)
{
    int before = lt_failures;

    install();
    remove(lt_path("update/gdl.nro"));
    nasked = 0;
    CHECK_INT(look(token), 0);
    CHECK_INT(get("gdl.nro", token), 0);
    CHECK(file_is(lt_path("update/gdl.nro"), nro, sizeof nro));
    CHECK_INT(get_self(token), 0);
    CHECK(file_is(next, nro, sizeof nro));
    say(before, what);
}

static void private_repo(void)
{
    int i;

    /* Without the token GitHub says there is no such repository, and its
     * public links say so to everyone. */
    publish("v1.3.0", API, NULL);
    page(FEED)->locked = 1;
    page(LINKS "gdl.nro")->how = page(LINKS "SHA256SUMS")->how = MISSING;
    CHECK(look(NULL) != 0);
    arrives(TOKEN, "a private repository");
    CHECK_INT(asks(API), 4);
    for (i = 0; i < nasked; i++) {
        CHECK_STR(asked[i].token, TOKEN);
        if (strncmp(asked[i].url, API, strlen(API)) == 0)
            CHECK_STR(asked[i].accept, "application/octet-stream");
    }
}

static void public_links(void)
{
    /* Feeds whose "url" isn't GitHub's API over https: a token must not
     * send the updater there. */
    static const char *const elsewhere[] = {"https://updates.example.org/assets/",
                                            "https://api.github.com.example.org/assets/",
                                            "http://api.github.com/repos/o/r/releases/assets/", ""};
    int i;

    publish("v1.3.0", API, NULL);
    arrives(NULL, "no token");
    CHECK_INT(asks(API), 0);
    CHECK_INT(asks(LINKS), 4);
    for (i = 0; i < 4; i++) {
        publish("v1.3.0", elsewhere[i], NULL);
        arrives(TOKEN, *elsewhere[i] ? elsewhere[i] : "a feed that has no \"url\"");
        CHECK_INT(asks(LINKS), 4);
        if (elsewhere[i][0])
            CHECK_INT(asks(elsewhere[i]), 0);
    }
}

/* ---- the new program in the old one's place ---- */

static void downloaded(void)
{
    publish("v1.3.0", API, NULL);
    install();
    CHECK_INT(look(NULL), 0);
    CHECK_INT(get_self(NULL), 0);
}

/* The new program can't be moved in: the player keeps the one they had,
 * under its own name, and not one that an update before this left. */
static void put_back(void)
{
    downloaded();
    remove(next); /* as a virus scanner may do */
    lt_write(aside, "v1.1.0");
    CHECK(gdl_update_replace(self, next, err, (int)sizeof err) != 0);
    CHECK_HAS(err, "gdl.nro");
    CHECK_STR(folder(), "v1.2.0, 0 more");
#ifdef _WIN32
    {
        /* Windows moves no file that another program has open; once that
         * one is done, the update goes in. */
        FILE *f;
        downloaded();
        f = fopen(next, "rb");
        CHECK(f && gdl_update_replace(self, next, err, (int)sizeof err) != 0);
        CHECK_HAS(err, "gdl.nro");
        CHECK_STR(folder(), "v1.2.0, 1 more");
        if (f)
            fclose(f);
        CHECK_INT(gdl_update_replace(self, next, err, (int)sizeof err), 0);
        CHECK_STR(folder(), "v1.3.0, 0 more");
    }
#endif
}

static void old_one_aside(void)
{
    /* What an update before this left aside is no trouble. */
    downloaded();
    lt_write(aside, "v1.1.0");
    CHECK_INT(gdl_update_replace(self, next, err, (int)sizeof err), 0);
    CHECK_STR(folder(), "v1.3.0, 0 more");
    /* The old program can't go aside: nothing changes, and the download
     * is still there. */
    downloaded();
    lt_mkdirs(lt_path("switch/gdl.nro.old/in the way"));
    CHECK(gdl_update_replace(self, next, err, (int)sizeof err) != 0);
    CHECK_HAS(err, "gdl.nro");
    CHECK_STR(folder(), "v1.2.0, 2 more");
    CHECK(file_is(next, nro, sizeof nro));
#ifdef _WIN32
    /* A running program's file can be renamed, not removed; a read-only
     * one is the same here. The update is in all the same. */
    downloaded();
    _chmod(self, _S_IREAD);
    CHECK_INT(gdl_update_replace(self, next, err, (int)sizeof err), 0);
    CHECK_STR(folder(), "v1.3.0, 1 more");
#endif
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "update_flow");
    snprintf(self, sizeof self, "%s", lt_path("switch/gdl.nro"));
    snprintf(next, sizeof next, "%s.new", self);
    snprintf(aside, sizeof aside, "%s.old", self);
    lt_mkdirs(lt_path("update"));
    fill(nro, sizeof nro, 31);
    fill(zip, sizeof zip, 7);
    offers();
    feed_fails();
    good_update();
    bad_sums();
    bad_files();
    bar_and_cancel();
    private_repo();
    public_links();
    put_back();
    old_one_aside();
    return lt_end("update_flow");
}
