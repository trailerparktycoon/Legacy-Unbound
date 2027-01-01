/* The launcher's updates (lc_update.c, lc_zip.c, docs/updater.md) on a
 * made-up install: when it looks for a newer release and what it finds,
 * that the release page is a web page, which files an update changes and
 * that it changes nothing else, and that a bad release, a file in use or a
 * broken-off update leaves the install working.
 *
 * Replaced here: every gdl_http_* function, by a release server in memory;
 * gdl_setting, by what a check sets; lc_exe_dir, lc_user_dir and
 * lc_app_bundle, by folders in the test's own. The release's zip is made
 * here, stored, as tools/release.py makes it.
 *
 * Installing is checked on Windows only. The Mac's and Linux's updates run
 * ditto and tar (update_e2e_mac.py, update_e2e_linux.py), so there this test
 * only gives them releases they must refuse before that. */
#include "gdl_platform.h"
#include "launcher_core.h"
#include "lc_test.h"
#include "lc_update.h"

#if defined(__APPLE__)
#define ASSET LC_MAC_ASSET
#elif defined(__linux__)
#define ASSET GDL_UPDATE_LINUX_ASSET
#else
#define ASSET LC_WIN_ASSET
#endif

#define N(a) (sizeof(a) / sizeof((a)[0]))
#define PAGE "https://github.com/o/r/releases/tag/v1.1.0"
#define DL "https://dl.test/"

static LcUpdate u;

/* ---- the release server ---- */

static struct {
    int no_http;            /* a build without HTTP */
    const char *down;       /* why the feed doesn't answer; NULL: it does */
    const char *no_files;   /* why the release's files don't */
    int cut;                /* the line drops half-way through the file */
    const char *scan;       /* a file a virus scanner opens in update\ meanwhile */
    FILE *scanned;
    const char *block;      /* a file in update\ that can't be written, as on a full drive */
    const char *feed_url;   /* where the feed is */
    char feed[4096];        /* its answer */
    char sums[256];         /* the release's SHA256SUMS */
    int feeds, files;       /* how often the feed, and a file, was asked for */
    char token[32];         /* the token the feed got */
} srv;

/* The release's download for this system. */
static unsigned char zip[16 * 1024];
static size_t zip_n;

int gdl_http_get(const char *url, const char *accept, const char *token, const char *save_path, char **body,
                 size_t *len, GdlHttpProgress progress, void *user, char *err, int errsz)
{
    const void *data = NULL;
    const char *why = srv.no_files;
    size_t n = 0;
    char part[LT_PATH];
    FILE *f;

    (void)accept;
    err[0] = 0;
    if (!strcmp(url, srv.feed_url)) {
        srv.feeds++;
        snprintf(srv.token, sizeof srv.token, "%s", token ? token : "");
        data = srv.feed;
        n = strlen(srv.feed);
        why = srv.down;
    } else if (!strcmp(url, DL "SHA256SUMS")) {
        srv.files++;
        data = srv.sums;
        n = strlen(srv.sums);
    } else if (!strcmp(url, DL ASSET)) {
        srv.files++;
        data = zip;
        n = zip_n;
    }
    if (why || !data) {
        snprintf(err, (size_t)errsz, "%s", why ? why : "the server answered HTTP 404");
        return -1;
    }
    if (body) {
        *body = (char *)malloc(n + 1);
        if (!*body)
            return -1;
        memcpy(*body, data, n);
        (*body)[n] = 0;
        *len = n;
        return 0;
    }
    /* To save_path.part, then renamed, as src/update/update_http.c does. */
    snprintf(part, sizeof part, "%s.part", save_path);
    f = fopen(part, "wb");
    if (!f) {
        snprintf(err, (size_t)errsz, "couldn't write %s", part);
        return -1;
    }
    fwrite(data, 1, n / 2, f);
    progress(user, (long long)(n / 2), (long long)n);
    /* The launcher says it is updating, its bar half-way. */
    CHECK_INT(u.state, LU_APPLYING);
    CHECK_INT(u.got, n / 2);
    CHECK_INT(u.total, n);
    if (srv.scan)
        srv.scanned = fopen(srv.scan, "wb");
    if (srv.block)
        lt_mkdirs(srv.block);
    if (srv.cut) {
        fclose(f);
        remove(part);
        snprintf(err, (size_t)errsz, "the download broke off");
        return -1;
    }
    fwrite((const char *)data + n / 2, 1, n - n / 2, f);
    progress(user, (long long)n, (long long)n);
    fclose(f);
    remove(save_path);
    return rename(part, save_path);
}

int gdl_http_available(void)
{
    return !srv.no_http;
}

int gdl_http_token_allowed(const char *url)
{
    return !strncmp(url, "https://api.github.com/", 23);
}

int gdl_http_request(const char *method, const char *url, const char *headers, const void *data, size_t n,
                     size_t max, const char *want_header, char *header_out, size_t header_n, int *status,
                     char **body, size_t *len, char *err, int errsz)
{
    (void)method, (void)url, (void)headers, (void)data, (void)n, (void)max, (void)want_header;
    (void)header_out, (void)header_n, (void)status, (void)body, (void)len, (void)err, (void)errsz;
    CHECK(!"an update sends nothing");
    return -1;
}

int gdl_http_post(const char *url, const char *headers, const void *data, size_t n, int *status, char **body,
                  size_t *len, char *err, int errsz)
{
    return gdl_http_request("POST", url, headers, data, n, 0, NULL, NULL, 0, status, body, len, err, errsz);
}

void gdl_http_cleanup(void)
{
}

/* ---- the settings and folders ---- */

static const char *set_check, *set_url; /* [update] check and url in gdl.ini */
static char exe_dir[LT_PATH], user_dir[LT_PATH], app_bundle[LT_PATH];

const char *gdl_setting(const char *env)
{
    if (!strcmp(env, "GDL_UPDATE_CHECK"))
        return set_check;
    if (!strcmp(env, "GDL_UPDATE_URL"))
        return set_url;
    return getenv(env);
}

const char *lc_exe_dir(void)
{
    return exe_dir;
}

const char *lc_user_dir(void)
{
    return user_dir;
}

const char *lc_app_bundle(void)
{
    return app_bundle;
}

/* ---- making a release ---- */

static struct {
    char name[96];
    uint32_t crc, size, at;
} ent[24];
static int nent;

static void put(const void *p, size_t n)
{
    if (n > sizeof zip - zip_n) {
        fprintf(stderr, "CHECK failed: the test's zip is too big\n");
        exit(1);
    }
    memcpy(zip + zip_n, p, n);
    zip_n += n;
}

static void put16(unsigned v)
{
    unsigned char b[2];

    b[0] = (unsigned char)(v & 255);
    b[1] = (unsigned char)(v >> 8 & 255);
    put(b, 2);
}

static void put32(uint32_t v)
{
    put16(v & 0xFFFF);
    put16(v >> 16);
}

static uint32_t crc_of(const char *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    int k;

    while (n--) {
        c ^= (unsigned char)*p++;
        for (k = 0; k < 8; k++)
            c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    }
    return ~c;
}

/* One stored entry; name ends in / for a folder. */
static void zip_add(const char *name, const char *text)
{
    size_t nl = strlen(name), n = strlen(text);

    snprintf(ent[nent].name, sizeof ent[nent].name, "%s", name);
    ent[nent].crc = crc_of(text, n);
    ent[nent].size = (uint32_t)n;
    ent[nent].at = (uint32_t)zip_n;
    put32(0x04034b50);
    put16(20), put16(0), put16(0), put16(0), put16(0x21);
    put32(ent[nent].crc), put32((uint32_t)n), put32((uint32_t)n);
    put16((unsigned)nl), put16(0);
    put(name, nl);
    put(text, n);
    nent++;
}

/* The central directory and the end record. */
static void zip_end(void)
{
    uint32_t cd = (uint32_t)zip_n, size;
    int i;

    for (i = 0; i < nent; i++) {
        size_t nl = strlen(ent[i].name);
        put32(0x02014b50);
        put16(3 << 8 | 20), put16(20), put16(0), put16(0), put16(0), put16(0x21);
        put32(ent[i].crc), put32(ent[i].size), put32(ent[i].size);
        put16((unsigned)nl), put16(0), put16(0), put16(0), put16(0);
        put32((uint32_t)(ent[i].name[nl - 1] == '/' ? 040755 : 0100644) << 16);
        put32(ent[i].at);
        put(ent[i].name, nl);
    }
    size = (uint32_t)zip_n - cd;
    put32(0x06054b50);
    put16(0), put16(0), put16((unsigned)nent), put16((unsigned)nent);
    put32(size), put32(cd), put16(0);
}

/* What the first install (1.0.0) and every release after it have: a
 * release has files the install hasn't, and the install one that releases
 * no longer have. */
static const char *const first[] = {"gdl-launcher.exe", "gdl.exe",     "SDL2.dll",
                                    "avcodec-61.dll",   "LICENSE.txt", "THIRD_PARTY.md"};
static const char *const later[] = {"gdl-launcher.exe", "gdl.exe",   "SDL2.dll",        "avformat-61.dll",
                                    "LICENSE.txt",      "NOTICE.md", "SDL2-LICENSE.txt"};

/* A program file's made-up contents. */
static const char *program(const char *name, const char *ver)
{
    static char t[128];
    snprintf(t, sizeof t, "%s of %s\n", name, ver);
    return t;
}

/* The zip of release ver, all but its end; skip: a file left out. */
static void zip_begin(const char *ver, const char *skip)
{
    char name[96];
    size_t i;

    zip_n = 0;
    nent = 0;
    zip_add(LC_WIN_TOP "/", "");
    for (i = 0; i < N(later); i++)
        if (!skip || strcmp(skip, later[i]) != 0) {
            snprintf(name, sizeof name, LC_WIN_TOP "/%s", later[i]);
            zip_add(name, program(later[i], ver));
        }
}

/* The feed of release ver with the zip as it is now; file and sums: whether
 * the release has them. page goes in as JSON. */
static void publish(const char *ver, const char *page, int file, int sums)
{
    GdlSha256 h;
    unsigned char d[32];
    char hex[65];

    gdl_sha256_init(&h);
    gdl_sha256_update(&h, zip, zip_n);
    gdl_sha256_final(&h, d);
    gdl_sha256_hex(d, hex);
    snprintf(srv.sums, sizeof srv.sums, "%064d  gdl.nro\n%s  %s\n", 7, hex, ASSET);
    snprintf(srv.feed, sizeof srv.feed,
             "{\"tag_name\": \"v%s\", \"html_url\": \"%s\", \"body\": \"* Faster\", \"assets\": ["
             "%s%s%s{\"name\": \"gdl.nro\", \"browser_download_url\": \"" DL "gdl.nro\"}]}",
             ver, page, file ? "{\"name\": \"" ASSET "\", \"browser_download_url\": \"" DL ASSET "\"}, " : "",
             sums ? "{\"name\": \"SHA256SUMS\", \"browser_download_url\": \"" DL "SHA256SUMS\"}" : "",
             sums ? ", " : "");
}

/* A good release. */
static void release(const char *ver)
{
    zip_begin(ver, NULL);
    zip_end();
    publish(ver, PAGE, 1, 1);
}

/* ---- the install ---- */

typedef struct File {
    const char *path, *text;
} File;

/* What an update must leave as it is, in the install and the user folder. */
static const File theirs[] = {
    {"install/gdl.ini", "[video]\nvsync = 1\n"},
    {"install/env.txt", "GDL_GLYPHS=xbox\n"},
    {"install/portable.txt", "settings and saves are in user-data\n"},
    {"install/user-data/gdl.ini", "[audio]\nmusic = 40\n"},
    {"install/user-data/xbox/u/slot0.sav", "a save beside the game"},
    {"install/saves/slot1.sav", "another save"},
    {"install/disc/default.xbe", "the player's disc"},
    {"install/disc/SDL2.dll", "a file of the disc's"},
    {"install/gdl.iso", "the player's disc image"},
    {"install/data/tables.bin", "made from the disc at the first start"},
    {"install/hd-textures.gtp", "an HD pack"},
    {"install/gdl.canon", "an old release's table"},
    /* These only look like the release's. */
    {"install/gdl.exe.bak", "a copy the player made"},
    {"install/my gdl.exe", "another copy"},
    {"install/gdl-launcher.exe.keep", "a third"},
    {"install/gdl.ini.old", "older settings"},
    {"install/LICENSE.txt.txt", "notes"},
    {"install/avcodec-60.dll", "another program's"},
    {"user/gdl.ini", "[video]\nfullscreen = 1\n"},
    {"user/xbox/u/slot0.sav", "a save in the user folder"},
    {"user/hd-textures.gtp", "the user folder's HD pack"},
};

static const char *installed; /* the last release put in; NULL: the first install */

static int listed(const char *const *names, size_t n, const char *name)
{
    size_t i;

    for (i = 0; i < n; i++)
        if (!strcmp(names[i], name))
            return 1;
    return 0;
}

static const char *in_install(const char *name, const char *end)
{
    char p[300];
    snprintf(p, sizeof p, "install/%s%s", name, end);
    return lt_path(p);
}

/* path holds want byte for byte; want NULL: it isn't there. */
static void check_file(const char *when, const char *path, const char *want)
{
    size_t n;
    const char *got = lt_read_bytes(path, &n);

    if (want ? !lt_exists(path) || n != strlen(want) || memcmp(got, want, n) != 0 : lt_exists(path)) {
        fprintf(stderr, "CHECK failed: %s: %s is \"%s\", not \"%s\"\n", when, path + strlen(lt_root) + 1,
                lt_exists(path) ? got : "(not there)", want ? want : "(not there)");
        lt_failures++;
    }
}

/* The program files are installed's, everything of the player's is as it
 * was, and nothing of the update's own is left. */
static void check_install(const char *when)
{
    size_t i;

    for (i = 0; lc_update_files[i]; i++) {
        const char *name = lc_update_files[i];
        const char *ver = installed && listed(later, N(later), name) ? installed
                          : listed(first, N(first), name)            ? "1.0.0"
                                                                     : NULL;
        check_file(when, in_install(name, ""), ver ? program(name, ver) : NULL);
        check_file(when, in_install(name, ".old"), NULL);
        check_file(when, in_install(name, ".part"), NULL);
    }
    for (i = 0; i < N(theirs); i++)
        check_file(when, lt_path(theirs[i].path), theirs[i].text);
    check_file(when, in_install("update", ""), NULL);
#if defined(__APPLE__)
    check_file(when, in_install(".legacy-unbound-update", ""), NULL);
    check_file(when, in_install(LC_MAC_APP, ".old"), NULL);
#elif defined(__linux__)
    check_file(when, in_install("gdl.old", ""), NULL);
    check_file(when, in_install("gdl-launcher.old", ""), NULL);
    check_file(when, in_install("lib.old", ""), NULL);
#endif
}

/* The names an update installs are never names the game or the launcher
 * writes (docs/updater.md), so an update can't replace those files. */
static void names_apart(void)
{
    size_t i, k;

    for (k = 0; lc_update_files[k]; k++)
        for (i = 0; i < N(theirs); i++)
            if (!strcmp(lt_path(theirs[i].path), in_install(lc_update_files[k], ""))) {
                fprintf(stderr, "CHECK failed: an update would install %s, a file of the player's\n",
                        lc_update_files[k]);
                lt_failures++;
            }
}

static void make_install(void)
{
    size_t i;

    for (i = 0; i < N(first); i++)
        lt_write(in_install(first[i], ""), program(first[i], "1.0.0"));
    for (i = 0; i < N(theirs); i++)
        lt_write(lt_path(theirs[i].path), theirs[i].text);
    check_install("before any update");
}

/* ---- the checks ---- */

/* The published release is found, and it doesn't go in: err has why and
 * more. */
static void apply_fails(const char *when, const char *why, const char *more)
{
    int rc;

    CHECK_INT(lc_update_check(&u), 0);
    CHECK_INT(u.state, LU_AVAILABLE);
    rc = lc_update_apply(&u);
    if (rc != -1 || u.state != LU_FAILED || !strstr(u.err, why) || !strstr(u.err, more)) {
        fprintf(stderr, "CHECK failed: %s: gave %d, state %d and \"%s\", not \"%s\" and \"%s\"\n", when, rc,
                u.state, u.err, why, more);
        lt_failures++;
    }
}

static void refused(const char *when, const char *why, const char *more)
{
    apply_fails(when, why, more);
    check_install(when);
}

/* Whether it looks by itself, and what it says when it doesn't. */
static void when_it_looks(void)
{
    CHECK(lc_update_off() == NULL);
    set_check = "1";
    CHECK(lc_update_off() == NULL);
    set_check = "0";
    CHECK_HAS(lc_update_off(), "check is 0 in gdl.ini");
    set_check = NULL;
    srv.no_http = 1;
    CHECK_HAS(lc_update_off(), "no HTTP");
    srv.no_http = 0;
    lt_setenv("GDL_UPDATE_CURRENT", "dev");
    CHECK_HAS(lc_update_off(), "dev build");
    /* Asked all the same, a dev build finds nothing newer. */
    release("1.1.0");
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_INT(u.state, LU_NONE);
    lt_setenv("GDL_UPDATE_CURRENT", "1.0.0");
#ifdef __APPLE__
    {
        char app = app_bundle[0];
        app_bundle[0] = 0;
        CHECK_HAS(lc_update_off(), "not a build folder");
        app_bundle[0] = app;
    }
#endif
    CHECK(lc_update_off() == NULL);
}

static void what_it_finds(void)
{
    release("1.1.0");
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_INT(u.state, LU_AVAILABLE);
    CHECK_STR(u.version, "1.1.0");
    CHECK_STR(u.err, "");
    CHECK_STR(srv.token, "");
    /* The same release, and an older one than the build. */
    lt_setenv("GDL_UPDATE_CURRENT", "1.1.0");
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_INT(u.state, LU_NONE);
    lt_setenv("GDL_UPDATE_CURRENT", "1.10.0");
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_INT(u.state, LU_NONE);
    lt_setenv("GDL_UPDATE_CURRENT", "1.0.0");

    srv.down = "no answer from feed.test";
    CHECK_INT(lc_update_check(&u), -1);
    CHECK_INT(u.state, LU_FAILED);
    CHECK_STR(u.err, "no answer from feed.test");
    srv.down = NULL;
    snprintf(srv.feed, sizeof srv.feed, "{\"message\": \"Not Found\"}");
    CHECK_INT(lc_update_check(&u), -1);
    CHECK_INT(u.state, LU_FAILED);
    CHECK_HAS(u.err, "isn't a release");
    /* Trying again after a failure starts clean. */
    release("1.1.0");
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_INT(u.state, LU_AVAILABLE);
    CHECK_STR(u.err, "");

    /* [update] url in gdl.ini is asked instead, and the user folder's
     * token goes with it (a private repository). */
    set_url = srv.feed_url = "https://feed.test/latest";
    lt_write(lt_path("user/update-token.txt"), "made-up-token\r\n");
    srv.feeds = 0;
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_INT(u.state, LU_AVAILABLE);
    CHECK_INT(srv.feeds, 1);
    CHECK_STR(srv.token, "made-up-token");
    lt_remove(lt_path("user/update-token.txt"));
    set_url = NULL;
    srv.feed_url = gdl_update_default_url();
}

/* The page the launcher opens is never anything but a web address. */
static void release_page(void)
{
    static const char *const never[] = {"",
                                        "file:///C:/Windows/System32/calc.exe",
                                        "javascript:alert(1)",
                                        "C:\\\\Windows\\\\System32\\\\calc.exe",
                                        "\\\\\\\\server\\\\share\\\\setup.exe",
                                        "/Applications/Calculator.app",
                                        "calc.exe",
                                        "ms-settings:about",
                                        "x https://github.com/o/r"};
    size_t i;

    publish("1.1.0", PAGE, 1, 1);
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_STR(lc_update_page(&u), PAGE);
    publish("1.1.0", "http://127.0.0.1:8000/page", 1, 1);
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_STR(lc_update_page(&u), "http://127.0.0.1:8000/page");
    for (i = 0; i < N(never); i++) {
        publish("1.1.0", never[i], 1, 1);
        CHECK_INT(lc_update_check(&u), 0);
        CHECK_INT(u.state, LU_AVAILABLE);
        CHECK_STR(lc_update_page(&u), "");
    }
}

/* A build that only points at the release page downloads nothing. */
static void notify_only(void)
{
    release("1.1.0");
    CHECK(!lc_update_notify_only());
    lt_setenv("GDL_UPDATE_MODE", "notify");
    CHECK(lc_update_notify_only());
    srv.files = 0;
    refused("notify mode", "only points at the release page", "");
    CHECK_INT(srv.files, 0);
    lt_setenv("GDL_UPDATE_MODE", "apply");
}

/* What an update that was broken off leaves. */
static void leave_half_an_update(void)
{
#if defined(__APPLE__)
    lt_write(in_install(LC_MAC_APP, ".old/Contents/MacOS/gdl-launcher"), "the launcher before");
    lt_write(in_install(".legacy-unbound-update/" ASSET, ".part"), "half a zip");
#elif defined(__linux__)
    lt_write(in_install("gdl.old", ""), "the game before");
    lt_write(in_install("gdl-launcher.old", ""), "the launcher before");
    lt_write(in_install("lib.old/libavcodec.so.61", ""), "a library before");
    lt_write(in_install("update/" ASSET, ".part"), "half a tarball");
    /* 0.9.8 and older made stage/ first: without it the rest could be a
     * player's own, and stays (update_linux.c, clear_older). */
    lt_write(in_install("update/stage/legacy-unbound-linux-x86_64/gdl", ""), "half a game");
#else
    lt_write(in_install("gdl-launcher.exe.old", ""), "the launcher before");
    lt_write(in_install("gdl.exe.old", ""), "the game before");
    lt_write(in_install("update/" ASSET, ".part"), "half a zip");
    lt_write(in_install("update/" ASSET, ""), "another release's zip");
    lt_write(in_install("update/gdl.exe", ""), "half a game");
    lt_write(in_install("update/avutil-59.dll", ""), "another release's");
#endif
}

/* The launcher's start clears that away and nothing else. */
static void start_clears_up(void)
{
    lc_update_cleanup();
    check_install("a start with nothing to clear up");
    leave_half_an_update();
    lc_update_cleanup();
    check_install("a start after a broken-off update");
}

/* Refused on every system before anything is unpacked. */
static void refused_downloads(void)
{
    zip_begin("1.1.0", NULL);
    zip_end();
    publish("1.1.0", PAGE, 0, 1);
    refused("a release without this system's file", "the release has no " ASSET, "");
    publish("1.1.0", PAGE, 1, 0);
    refused("a release without SHA256SUMS", "has no SHA256SUMS", "");
    publish("1.1.0", PAGE, 1, 1);
    snprintf(srv.sums, sizeof srv.sums, "%064d  gdl.nro\n", 7);
    refused("a SHA256SUMS without the file", "isn't in the release's SHA256SUMS", "nothing was changed");
    publish("1.1.0", PAGE, 1, 1);
    zip[zip_n / 2] ^= 1;
    refused("a file that isn't the one in SHA256SUMS", "doesn't match SHA256SUMS", "nothing was changed");
    release("1.1.0");
    zip_n -= 40;
    refused("a file cut short", "doesn't match SHA256SUMS", "nothing was changed");
    release("1.1.0");
    srv.cut = 1;
    refused("a download that breaks off", "the download broke off", "nothing was changed");
    srv.cut = 0;
    srv.no_files = "the server answered HTTP 503";
    refused("a server that says no", "the server answered HTTP 503", "");
    srv.no_files = NULL;
}

#if defined(_WIN32)

/* The release last checked for goes in, and the new launcher starts. */
static void goes_in(const char *ver)
{
    CHECK_INT(lc_update_apply(&u), 0);
    CHECK_INT(u.state, LU_DONE);
    CHECK_STR(u.err, "");
    CHECK_HAS(u.applied, "gdl-launcher.exe");
    CHECK_HAS(u.applied, "gdl.exe");
    CHECK_INT(u.got, zip_n);
    installed = ver;
    lc_update_cleanup();
}

static void updates(const char *when, const char *ver)
{
    release(ver);
    CHECK_INT(lc_update_check(&u), 0);
    CHECK_INT(u.state, LU_AVAILABLE);
    goes_in(ver);
    check_install(when);
}

/* The hash is right and the zip isn't: a release made by hand. */
static void refused_zips(void)
{
    static const char *const stray[] = {LC_WIN_TOP "/gdl.ini",     LC_WIN_TOP "/evil.dll",
                                        LC_WIN_TOP "/../evil.exe", LC_WIN_TOP "/disc/default.xbe",
                                        "../../user/gdl.ini",      "gdl.exe"};
    char when[128];
    size_t i;

    for (i = 0; i < N(stray); i++) {
        zip_begin("1.1.0", NULL);
        zip_add(stray[i], "not for here");
        zip_end();
        publish("1.1.0", PAGE, 1, 1);
        snprintf(when, sizeof when, "a zip that also holds %s", stray[i]);
        refused(when, "isn't a file the launcher installs", "nothing was changed");
        check_file(when, lt_path("evil.exe"), NULL);
        check_file(when, in_install("evil.dll", ""), NULL);
    }
    zip_begin("1.1.0", "gdl-launcher.exe");
    zip_end();
    publish("1.1.0", PAGE, 1, 1);
    refused("a zip without the launcher", "has no gdl-launcher.exe", "nothing was changed");
    /* The last entry's first byte, after all the others were good. */
    zip_begin("1.1.0", NULL);
    zip[ent[nent - 1].at + 30 + strlen(ent[nent - 1].name)] ^= 1;
    zip_end();
    publish("1.1.0", PAGE, 1, 1);
    refused("a damaged file in the zip", "fails its CRC", "nothing was changed");
    zip_begin("1.1.0", NULL);
    zip_end();
    zip_n -= 40;
    publish("1.1.0", PAGE, 1, 1);
    refused("a zip cut short", "isn't a zip", "nothing was changed");
}

/* One file can't be replaced: it and those before it go back. */
static void half_way(void)
{
    static const char *const in_use[] = {"gdl-launcher.exe", "gdl.exe", "LICENSE.txt"};
    const char *when;
    char scan[LT_PATH];
    size_t i;
    FILE *held;

    release("1.1.0");
    when = "a program file in use";
    for (i = 0; i < N(in_use); i++) {
        held = fopen(in_install(in_use[i], ""), "rb");
        CHECK(held != NULL);
        apply_fails(when, in_use[i], "the old files were put back");
        if (held)
            fclose(held);
        check_install(when);
    }
    /* The old one is already aside when the new one can't be moved. */
    when = "a new file still being scanned";
    snprintf(scan, sizeof scan, "%s", in_install("update/gdl.exe", ""));
    srv.scan = scan;
    apply_fails(when, "gdl.exe", "the old files were put back");
    srv.scan = NULL;
    CHECK(srv.scanned != NULL);
    if (srv.scanned)
        fclose(srv.scanned);
    lc_update_cleanup();
    check_install(when);
    when = "a folder in a new file's place";
    lt_write(in_install("SDL2-LICENSE.txt/mine.txt", ""), "the player's");
    apply_fails(when, "SDL2-LICENSE.txt", "the old files were put back");
    check_file(when, in_install("SDL2-LICENSE.txt/mine.txt", ""), "the player's");
    lt_remove(in_install("SDL2-LICENSE.txt", ""));
    check_install(when);
}

/* No writing to the install folder (a file is in update's place), or no
 * more once the zip is there (a folder is in the new gdl.exe's place). */
static void no_room(void)
{
    const char *when = "an install folder that can't be written";
    char block[LT_PATH];

    release("1.1.0");
    lt_write(in_install("update", ""), "the player's");
    apply_fails(when, "couldn't write", "nothing was changed");
    check_file(when, in_install("update", ""), "the player's");
    lt_remove(in_install("update", ""));
    check_install(when);
    when = "a drive that fills up while unpacking";
    snprintf(block, sizeof block, "%s", in_install("update/gdl.exe", ""));
    srv.block = block;
    apply_fails(when, "couldn't write", "nothing was changed");
    srv.block = NULL;
    lt_remove(in_install("update", ""));
    check_install(when);
}

static void good_updates(void)
{
    const char *when = "an update after a failed and a broken-off one";

    /* The launcher offers the same release again after a failure without
     * looking again; what a broken-off update left isn't in the way, nor
     * installed. */
    release("1.1.0");
    srv.cut = 1;
    apply_fails(when, "the download broke off", "nothing was changed");
    srv.cut = 0;
    leave_half_an_update();
    goes_in("1.1.0");
    check_install(when);
    updates("a second update", "1.2.0");
    updates("the same update again", "1.2.0");

    when = "a file of the player's own in update";
    leave_half_an_update();
    lt_write(in_install("update/mine.txt", ""), "the player's");
    release("1.3.0");
    CHECK_INT(lc_update_check(&u), 0);
    goes_in("1.3.0");
    check_file(when, in_install("update/mine.txt", ""), "the player's");
    lt_remove(in_install("update", ""));
    check_install(when);

    release("1.4.0");
    zip[zip_n / 2] ^= 1;
    refused("a bad release after three good ones", "doesn't match SHA256SUMS", "nothing was changed");
}

#endif

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "lc_update");
    lt_setenv("GDL_UPDATE_URL", NULL);
    lt_setenv("GDL_UPDATE_TOKEN", NULL);
    lt_setenv("GDL_UPDATE_MODE", "apply"); /* whatever this build's own is */
    lt_setenv("GDL_UPDATE_CURRENT", "1.0.0");
    snprintf(exe_dir, sizeof exe_dir, "%s", lt_path("install"));
    snprintf(user_dir, sizeof user_dir, "%s", lt_path("user"));
#ifdef __APPLE__
    snprintf(app_bundle, sizeof app_bundle, "%s", lt_path("install/" LC_MAC_APP));
#endif
    srv.feed_url = gdl_update_default_url();
    names_apart();
    make_install();
    when_it_looks();
    what_it_finds();
    release_page();
    notify_only();
    start_clears_up();
    refused_downloads();
#if defined(_WIN32)
    refused_zips();
    half_way();
    no_room();
    good_updates();
#endif
    return lt_end("lc_update");
}
