/* The updater's core with no network (gdl_update.h): versions, SHA-256,
 * SHA256SUMS, the release JSON, URLs and the file swap. argv[1] is a
 * scratch folder for the file tests. */
#include "gdl_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

#define CHECK(cond)                                                                                                 \
    do {                                                                                                            \
        if (!(cond)) {                                                                                              \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                  \
            fails++;                                                                                                \
        }                                                                                                           \
    } while (0)

static void hash_str(const char *s, size_t n, char hex[65])
{
    GdlSha256 h;
    unsigned char d[32];
    gdl_sha256_init(&h);
    gdl_sha256_update(&h, s, n);
    gdl_sha256_final(&h, d);
    gdl_sha256_hex(d, hex);
}

static void test_versions(void)
{
    int p[4];

    CHECK(gdl_version_parse("1.2.3", p) == 3 && p[0] == 1 && p[1] == 2 && p[2] == 3);
    CHECK(gdl_version_parse("v10", p) == 1 && p[0] == 10);
    CHECK(gdl_version_parse("V1.0.0.7", p) == 4 && p[3] == 7);
    CHECK(gdl_version_parse("dev", p) < 0);
    CHECK(gdl_version_parse("", p) < 0);
    CHECK(gdl_version_parse("1..2", p) < 0);
    CHECK(gdl_version_parse("1.2.", p) < 0);
    CHECK(gdl_version_parse("1.2-rc1", p) < 0);
    CHECK(gdl_version_parse("1.2.3.4.5", p) < 0);
    CHECK(gdl_version_parse(NULL, p) < 0);
    CHECK(gdl_version_compare("1.10.0", "1.9.9") > 0);
    CHECK(gdl_version_compare("1.2", "1.2.0") == 0);
    CHECK(gdl_version_compare("v1.2.1", "1.2") > 0);
    CHECK(gdl_version_compare("0.9", "1.0") < 0);
    CHECK(gdl_version_compare("2", "10") < 0);
    CHECK(gdl_version_compare("1.0", "dev") == -2);
    CHECK(gdl_version_compare("dev", "1.0") == -2);
    CHECK(gdl_version_is_release("1.0"));
    CHECK(!gdl_version_is_release("dev"));
    /* A test build is configured as dev. */
    CHECK(gdl_version()[0] != 0);
    /* The mode: a valid setting wins over the build's; junk is ignored. */
    if (!getenv("GDL_UPDATE_MODE")) {
        const char *def = gdl_update_mode(NULL);
        CHECK(!strcmp(def, "apply") || !strcmp(def, "notify"));
        CHECK(!strcmp(gdl_update_mode("notify"), "notify") && gdl_update_notify_only("notify"));
        CHECK(!strcmp(gdl_update_mode("apply"), "apply") && !gdl_update_notify_only("apply"));
        CHECK(!strcmp(gdl_update_mode("sometimes"), def) && !strcmp(gdl_update_mode(""), def));
    }
}

static void test_sha256(void)
{
    char hex[65], hex2[65];
    char *mil;
    GdlSha256 h;
    unsigned char d[32];
    size_t i;

    hash_str("", 0, hex);
    CHECK(!strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    hash_str("abc", 3, hex);
    CHECK(!strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    hash_str("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, hex);
    CHECK(!strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    mil = (char *)malloc(1000000);
    memset(mil, 'a', 1000000);
    hash_str(mil, 1000000, hex);
    CHECK(!strcmp(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
    /* The same bytes in uneven pieces. */
    gdl_sha256_init(&h);
    for (i = 0; i < 1000000;) {
        size_t n = (i * 7 + 13) % 131 + 1;
        if (n > 1000000 - i)
            n = 1000000 - i;
        gdl_sha256_update(&h, mil + i, n);
        i += n;
    }
    gdl_sha256_final(&h, d);
    gdl_sha256_hex(d, hex2);
    CHECK(!strcmp(hex, hex2));
    /* Every length around the 55/56/64 byte padding edges. */
    for (i = 50; i < 70; i++) {
        size_t k;
        hash_str(mil, i, hex);
        gdl_sha256_init(&h);
        for (k = 0; k < i; k++)
            gdl_sha256_update(&h, mil + k, 1);
        gdl_sha256_final(&h, d);
        gdl_sha256_hex(d, hex2);
        CHECK(!strcmp(hex, hex2));
    }
    free(mil);
}

static void test_sums(void)
{
    const char *sums = "# not a line\n"
                       "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855  empty.txt\r\n"
                       "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD *gdl.exe\n"
                       "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1  gdl-launcher.exe";
    char hex[65];

    CHECK(gdl_sums_lookup(sums, "empty.txt", hex) == 0 &&
          !strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    CHECK(gdl_sums_lookup(sums, "gdl.exe", hex) == 0 &&
          !strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK(gdl_sums_lookup(sums, "gdl-launcher.exe", hex) == 0 && hex[0] == '2');
    CHECK(gdl_sums_lookup(sums, "gdl", hex) != 0);
    CHECK(gdl_sums_lookup(sums, "gdl.nro", hex) != 0);
    CHECK(gdl_sums_lookup("abc  gdl.exe\n", "gdl.exe", hex) != 0);
    CHECK(gdl_sums_lookup("", "gdl.exe", hex) != 0);
}

static void test_notes(void)
{
    static const char md[] = "**Legacy Unbound 1.2 (beta)**\r\n\r\n"
                             "**Everyone should update.** It plays [online](https://x/y) now.\n"
                             "A second line of it.\n\n"
                             "<!-- not shown -->\n"
                             "## What's new\n"
                             "- **Online:** rooms ![pic](a.png)keep `codes`\n"
                             "  - nested item\n"
                             "1. first step &amp; more\n\n"
                             "| Platform | File |\n| --- | --- |\n| Mac | mac.zip |\n\n"
                             "***\n"
                             "*Fan project*, file_name stays\n";
    static const char want[] = "# Legacy Unbound 1.2 (beta)\n\n"
                               "**Everyone should update.** It plays online now. A second line of it.\n\n"
                               "# What's new\n"
                               "- **Online:** rooms keep codes\n"
                               "  - nested item\n"
                               "1. first step & more\n\n"
                               "- Mac: mac.zip\n\n"
                               "Fan project, file_name stays";
    char out[512], small[40];

    CHECK(gdl_release_notes(md, out, sizeof out) == strlen(want) && !strcmp(out, want));
    if (strcmp(out, want))
        printf("notes:\n%s\n--\n", out);
    /* Too small: cut at a whole line. */
    gdl_release_notes(md, small, sizeof small);
    CHECK(!strcmp(small, "# Legacy Unbound 1.2 (beta)"));
    CHECK(gdl_release_notes("", out, sizeof out) == 0 && !out[0]);
}

static void test_json(void)
{
    /* As GitHub sends it: the uploader's own "url" must not win over the
     * asset's, and unknown values of every kind are skipped. */
    const char *json =
        "{\n"
        "  \"url\": \"https://api.github.com/repos/o/r/releases/1\",\n"
        "  \"author\": {\"login\": \"x\", \"url\": \"https://api.github.com/users/x\", \"site_admin\": false},\n"
        "  \"tag_name\": \"v1.4.0\",\n"
        "  \"html_url\": \"https://github.com/o/r/releases/tag/v1.4.0\",\n"
        "  \"name\": \"Caf\\u00e9 \\\"quoted\\\" \\\\ release\",\n"
        "  \"draft\": false, \"prerelease\": false, \"id\": 12345, \"score\": -1.5e3, \"none\": null,\n"
        "  \"assets\": [\n"
        "    {\"url\": \"https://api.github.com/repos/o/r/releases/assets/9\",\n"
        "     \"uploader\": {\"url\": \"https://api.github.com/users/y\", \"list\": [1, [2, {}], \"]\"]},\n"
        "     \"name\": \"gdl.exe\", \"size\": 1048576, \"label\": null,\n"
        "     \"browser_download_url\": \"https://github.com/o/r/releases/download/v1.4.0/gdl.exe\"},\n"
        "    {\"name\": \"SHA256SUMS\", \"size\": 200, \"url\": \"https://api.github.com/repos/o/r/releases/assets/10\",\n"
        "     \"browser_download_url\": \"https://github.com/o/r/releases/download/v1.4.0/SHA256SUMS\"}\n"
        "  ],\n"
        "  \"body\": \"notes with { and [ inside\"\n"
        "}\n";
    GdlRelease r;
    const GdlUpdateAsset *a;

    CHECK(gdl_release_parse(json, strlen(json), &r) == 0);
    CHECK(!strcmp(r.tag, "v1.4.0") && !strcmp(r.version, "1.4.0"));
    CHECK(!strcmp(r.notes, "notes with { and [ inside"));
    CHECK(!strcmp(r.page, "https://github.com/o/r/releases/tag/v1.4.0"));
    CHECK(r.nassets == 2);
    a = gdl_release_asset(&r, "gdl.exe");
    CHECK(a && a->size == 1048576);
    CHECK(a && !strcmp(a->api_url, "https://api.github.com/repos/o/r/releases/assets/9"));
    CHECK(a && !strcmp(a->url, "https://github.com/o/r/releases/download/v1.4.0/gdl.exe"));
    CHECK(gdl_release_asset(&r, "SHA256SUMS") != NULL);
    CHECK(gdl_release_asset(&r, "gdl.nro") == NULL);
#define PARSE(s) gdl_release_parse(s, strlen(s), &r)
    CHECK(PARSE("{\"message\": \"Not Found\"}") != 0);
    CHECK(PARSE("[]") != 0);
    CHECK(PARSE("{\"tag_name\": \"v1\", \"assets\": [") != 0);
    CHECK(PARSE("{\"tag_name\": \"v1\", \"assets\": [{\"name\": \"a\"}") != 0);
    CHECK(PARSE("{\"tag_name\": \"v2\", \"assets\": []}") == 0 && r.nassets == 0);
    CHECK(PARSE("") != 0);
#undef PARSE
}

static void test_urls(void)
{
    CHECK(gdl_http_token_allowed("https://api.github.com/repos/o/r/releases/latest"));
    CHECK(gdl_http_token_allowed("HTTPS://API.GITHUB.COM/x"));
    CHECK(gdl_http_token_allowed("https://api.github.com:443/x"));
    CHECK(!gdl_http_token_allowed("http://api.github.com/x"));
    CHECK(!gdl_http_token_allowed("https://api.github.com:8443/x"));
    CHECK(!gdl_http_token_allowed("https://api.github.com.evil.example/x"));
    CHECK(!gdl_http_token_allowed("https://objects.githubusercontent.com/x"));
    CHECK(!gdl_http_token_allowed("https://github.com/o/r/releases/download/v1/gdl.exe"));
    CHECK(!gdl_http_token_allowed("https://user:pw@127.0.0.1/"));
    CHECK(!gdl_http_token_allowed("http://127.0.0.1:8000/releases/latest"));
    CHECK(!gdl_http_token_allowed(NULL));
    CHECK(!strcmp(gdl_update_url("http://set/in/ini"), getenv("GDL_UPDATE_URL") ? getenv("GDL_UPDATE_URL")
                                                                                 : "http://set/in/ini"));
}

static int write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;
    fputs(text, f);
    return fclose(f);
}

static int read_is(const char *path, const char *text)
{
    char buf[256];
    size_t n;
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    return !strcmp(buf, text);
}

static void test_files(const char *dir)
{
    char target[1024], newf[1024], old[1100], err[256], hex[65], tok[1024];
    FILE *f;

    snprintf(target, sizeof target, "%s/target.bin", dir);
    snprintf(newf, sizeof newf, "%s/target.bin.new", dir);
    snprintf(old, sizeof old, "%s.old", target);
    remove(target);
    remove(newf);
    remove(old);
    CHECK(write_file(target, "old") == 0 && write_file(newf, "new") == 0);
    CHECK(gdl_update_replace(target, newf, err, sizeof err) == 0);
    CHECK(read_is(target, "new"));
    CHECK((f = fopen(old, "rb")) == NULL);
    if (f)
        fclose(f);
    CHECK((f = fopen(newf, "rb")) == NULL);
    if (f)
        fclose(f);
    /* No new file: the old one stays where it was. */
    CHECK(gdl_update_replace(target, newf, err, sizeof err) != 0);
    CHECK(read_is(target, "new"));
    /* Nothing there yet: the new file just moves in. */
    remove(target);
    CHECK(write_file(newf, "first") == 0);
    CHECK(gdl_update_replace(target, newf, err, sizeof err) == 0 && read_is(target, "first"));
    CHECK(gdl_sha256_file(target, hex) == 0);
    {
        char want[65];
        hash_str("first", 5, want);
        CHECK(!strcmp(hex, want));
    }
    CHECK(gdl_sha256_file(newf, hex) != 0);
    remove(target);

    /* The token file's first line, when the environment has none. */
    if (!getenv("GDL_UPDATE_TOKEN")) {
        snprintf(tok, sizeof tok, "%s/update-token.txt", dir);
        CHECK(write_file(tok, "  \n") == 0);
        CHECK(gdl_update_token(dir) == NULL);
        CHECK(write_file(tok, "abc123\r\nsecond") == 0);
        CHECK(gdl_update_token(dir) && !strcmp(gdl_update_token(dir), "abc123"));
        remove(tok);
        CHECK(gdl_update_token(dir) == NULL);
    }
}

/* test_update switch-apply <nro> <feed>: gdl.nro's update steps as the
 * start screen runs them (src/game/net_screen.c), against a feed, for
 * tools/scripts/update_e2e.py: the check, gdl_update_self_download and
 * gdl_update_replace. */
static int switch_apply(const char *nro, const char *feed)
{
    GdlRelease r;
    char err[512];
    int newer = 0;
    const char *token = gdl_update_token(NULL);

    if (gdl_update_fetch(feed, token, &r, &newer, err, (int)sizeof err) != 0) {
        printf("switch-apply: fail: %s\n", err);
        return 1;
    }
    if (!newer || !gdl_release_asset(&r, "gdl.nro")) {
        printf("switch-apply: nothing to do (v%s)\n", r.version);
        return 0;
    }
    if (gdl_update_self_download(&r, "gdl.nro", nro, token, NULL, NULL, err, (int)sizeof err) != 0) {
        printf("switch-apply: fail: %s\n", err);
        return 1;
    }
    {
        char next[1100];
        snprintf(next, sizeof next, "%s.new", nro);
        if (gdl_update_replace(nro, next, err, (int)sizeof err) != 0) {
            remove(next);
            printf("switch-apply: fail: %s\n", err);
            return 1;
        }
    }
    printf("switch-apply: updated to v%s\n", r.version);
    return 0;
}

#if defined(__linux__) && !defined(__SWITCH__)
/* test_update linux-apply <install folder> <feed>: the Linux folder
 * build's update as the launcher and the start screen run it, for
 * tools/scripts/update_e2e_linux.py. */
static int linux_apply(const char *dir, const char *feed)
{
    GdlRelease r;
    char err[512], applied[512];
    int newer = 0;
    const char *token = gdl_update_token(NULL);

    if (gdl_update_fetch(feed, token, &r, &newer, err, (int)sizeof err) != 0) {
        printf("linux-apply: fail: %s\n", err);
        return 1;
    }
    if (!newer) {
        printf("linux-apply: nothing to do (v%s)\n", r.version);
        return 0;
    }
    if (gdl_update_linux_apply(&r, dir, token, NULL, NULL, applied, (int)sizeof applied, err, (int)sizeof err) !=
        0) {
        printf("linux-apply: fail: %s\n", err);
        return 1;
    }
    printf("linux-apply: updated to v%s: %s\n", r.version, applied);
    return 0;
}
#endif

int main(int argc, char **argv)
{
    if (argc > 3 && !strcmp(argv[1], "switch-apply"))
        return switch_apply(argv[2], argv[3]);
#if defined(__linux__) && !defined(__SWITCH__)
    if (argc > 3 && !strcmp(argv[1], "linux-apply"))
        return linux_apply(argv[2], argv[3]);
#endif
    test_versions();
    test_sha256();
    test_sums();
    test_json();
    test_notes();
    test_urls();
    test_files(argc > 1 ? argv[1] : ".");
    printf("test_update: %s (version %s)\n", fails ? "FAIL" : "PASS", gdl_version());
    return fails != 0;
}
