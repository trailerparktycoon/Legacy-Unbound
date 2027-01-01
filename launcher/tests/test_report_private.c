/* A problem report never holds the sync key (docs/report.md): whoever has
 * it can read and replace the player's saves. gdl.ini goes into a report
 * without it, however the line is written, and with every other setting;
 * a log goes without the key or code in a cross-save address. The .lur is
 * read back as it is kept on disk, which is also what is sent.
 * argv[1]: a scratch folder, made and removed here. No network. */
#include "gdl_report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define remove_dir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0777)
#define remove_dir(p) rmdir(p)
#endif

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

#define KEY "7K3FQ9M2XAB4CDE5FGH6"
#define FILE_MOST (512u << 10) /* what a report takes of gdl.ini */

static const char *folder;
static char text[4u << 20]; /* all the last report holds */

/* ---- reading a .lur: the manifest, then gzip members with fixed codes ---- */

static const unsigned char *z;
static size_t z_bit, z_end; /* in bits */

static unsigned bits(int n)
{
    unsigned v = 0;
    int i;

    for (i = 0; i < n && z_bit < z_end; i++, z_bit++)
        v |= (unsigned)(z[z_bit >> 3] >> (z_bit & 7) & 1) << i;
    return v;
}

static unsigned code(unsigned v, int n)
{
    while (n--)
        v = v << 1 | bits(1);
    return v;
}

static int symbol(void)
{
    unsigned v = code(0, 7);

    if (v <= 23)
        return 256 + (int)v;
    v = code(v, 1);
    if (v <= 0xBF)
        return (int)v - 0x30;
    if (v <= 0xC7)
        return 280 + (int)v - 0xC0;
    return 144 + (int)code(v, 1) - 0x190;
}

/* Unpacks the member at z_bit after text's first k bytes; the new length,
 * or 0 when it can't be read. */
static size_t unpack(size_t k)
{
    static const int len0[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                               31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int dist0[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};

    if (bits(16) != 0x8B1F)
        return 0;
    z_bit += 64; /* the rest of the gzip header */
    if (bits(1) != 1 || bits(2) != 1)
        return 0;
    while (z_bit < z_end && k + 300 < sizeof text) {
        int s = symbol(), n, d;
        size_t back;
        if (s < 256) {
            text[k++] = (char)s;
            continue;
        }
        if (s == 256) {
            z_bit = (z_bit + 7) / 8 * 8 + 64; /* the CRC and the size */
            return z_bit <= z_end ? k : 0;
        }
        s -= 257;
        if (s > 28)
            return 0;
        n = len0[s] + (int)bits(s < 8 || s == 28 ? 0 : s / 4 - 1);
        d = (int)code(0, 5);
        if (d > 29)
            return 0;
        back = (size_t)dist0[d] + bits(d < 4 ? 0 : d / 2 - 1);
        if (back > k)
            return 0;
        for (; n > 0; n--, k++)
            text[k] = text[k - back];
    }
    return 0;
}

/* Saves r as a .lur, and reads all of it back into text. */
static void keep_and_read(const GdlReport *r)
{
    unsigned char *lur = NULL, *back;
    size_t n = 0, got = 0, k = 0;
    char path[1200];
    FILE *f;

    text[0] = 0;
    CHECK(gdl_report_pack(r, &lur, &n) == 0);
    CHECK(gdl_report_save(lur, n, folder, path, sizeof path) == 0);
    back = (unsigned char *)calloc(1, n + 1);
    f = fopen(path, "rb");
    if (f && back)
        got = fread(back, 1, n + 1, f);
    if (f)
        fclose(f);
    remove(path);
    CHECK(got == n && n > 8);
    if (got == n && n > 8) {
        size_t m = back[4] | (size_t)back[5] << 8 | (size_t)back[6] << 16;
        CHECK(m < n - 8 && m < 65536);
        if (m < n - 8 && m < 65536) {
            memcpy(text, back + 8, k = m);
            z = back;
            z_bit = (8 + m) * 8;
            z_end = n * 8;
            while (k && z_bit < z_end)
                k = unpack(k);
            CHECK(k != 0);
        }
    }
    text[k] = 0;
    free(back);
    free(lur);
}

/* ---- gdl.ini in a report ---- */

static void in_folder(char *path, size_t n, const char *name)
{
    snprintf(path, n, "%s/%s", folder, name);
}

/* The report of a folder with this gdl.ini, from a player called user. */
static void report_of(const char *ini, size_t n, const char *user)
{
    const char *dirs[2];
    static GdlReport r;
    char path[1200];
    FILE *f;

    in_folder(path, sizeof path, "gdl.ini");
    f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f) {
        fwrite(ini, 1, n, f);
        fclose(f);
    }
    dirs[0] = folder;
    dirs[1] = NULL;
    gdl_report_init(&r, "1.0", NULL);
    snprintf(r.home, sizeof r.home, "%s", "");
    snprintf(r.user, sizeof r.user, "%s", user);
    CHECK(gdl_report_collect(&r, dirs) == 2); /* report.txt and gdl.ini */
    keep_and_read(&r);
    gdl_report_free(&r);
    remove(path);
}

/* The key is in none of the ways gdl.ini can hold it. */
static void key_never_goes(void)
{
    static const char *const ways[] = {
        "[video]\nfullscreen = 1\n[sync]\nkey = " KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n[sync]\nKey = " KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n[SYNC]\nKEY=" KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n  [ Sync ]  \n \t key\t =\t " KEY " \nurl = off\n",
        "[video]\nfullscreen = 1\n[sync]\n; key = " KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n[sync]\n# key = " KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n[sync]\n#;KEY=" KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n[sync]\n# the old key: " KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n;[sync]\n;key = " KEY "\n[sync]\nurl = off\n",
        "[video]\nfullscreen = 1\n;[sync]\nkey = " KEY "\n[sync]\nurl = off\n",
        "[video]\nfullscreen = 1\n; key = " KEY "\n[sync]\nurl = off\n",
        "[video]\nfullscreen = 1\n[sync]\n;[video]\nkey = " KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n[sync]\n[video\nkey = " KEY "\nurl = off\n",
        "[video]\nfullscreen = 1\n[sync] key = " KEY "\nurl = off\n",
        "[sync]\nkey =\n[video]\nfullscreen = 1\n[sync]\nurl = off\nkey = " KEY "\n",
        "[video]\r\nfullscreen = 1\r\n[sync]\r\nkey = " KEY "\r\nurl = off\r\n",
        "[video]\nfullscreen = 1\n[sync]\nurl = off\nkey = " KEY,
        "key = " KEY "\n[video]\nfullscreen = 1\n[sync]\nurl = off\n",
        "\xEF\xBB\xBF[sync]\nkey = " KEY "\nurl = off\n[video]\nfullscreen = 1\n",
    };
    size_t i;

    for (i = 0; i < sizeof ways / sizeof ways[0]; i++) {
        int before = failures;
        report_of(ways[i], strlen(ways[i]), "");
        CHECK(!strstr(text, KEY));
        CHECK(strstr(text, "fullscreen = 1") != NULL);
        CHECK(strstr(text, "url = off") != NULL);
        if (failures != before)
            fprintf(stderr, "  with gdl.ini:\n%s\n  the report has:\n%s\n", ways[i], text);
    }
}

/* A player's name that is one of the line's own words hides neither. */
static void key_never_goes_by_name(void)
{
    static const char ini[] = "[video]\nfullscreen = 1\n[sync]\nkey = " KEY "\n";

    report_of(ini, sizeof ini - 1, "key");
    CHECK(!strstr(text, KEY));
    report_of(ini, sizeof ini - 1, "sync");
    CHECK(!strstr(text, KEY));
}

/* Nor is part of it left where a very long gdl.ini is cut. */
static void key_never_goes_cut(void)
{
    static char ini[FILE_MOST + 4096];
    size_t at = 0, n = (size_t)snprintf(ini, sizeof ini, "[video]\nfullscreen = 1\n[sync]\n");

    while (n < FILE_MOST - 16)
        at = n, n += (size_t)snprintf(ini + n, 32, "x%u = 1\n", (unsigned)n);
    n = at + (size_t)snprintf(ini + at, 64, "key = " KEY "\nurl = off\n");
    CHECK(at + 6 < FILE_MOST && at + 26 > FILE_MOST); /* the limit is inside the key */
    while (n < FILE_MOST + 2048)
        n += (size_t)snprintf(ini + n, 32, "y%u = 1\n", (unsigned)n);
    report_of(ini, n, "");
    CHECK(strstr(text, "fullscreen = 1") != NULL);
    CHECK(strstr(text, "[later lines cut]") != NULL);
    CHECK(!strstr(text, "7K3F"));
}

/* All else goes as it is written: it helps to find the problem. A line named
 * key, which no setting outside [sync] is, goes without its value wherever it
 * stands: the player may have moved it. */
static void the_rest_goes(void)
{
    static const char ini[] = "# Legacy Unbound settings.\n\n[controls]\nkeys = Return\nkey = Space\n"
                              "# keys of player 1\n[sync]\nurl = https://example.com/key\nkeep = 1\n[video]\nkey = 5";
    static const char sent[] = "# Legacy Unbound settings.\n\n[controls]\nkeys = Return\nkey = <hidden>\n"
                               "# keys of player 1\n[sync]\nurl = https://example.com/key\nkeep = 1\n[video]\n"
                               "key = <hidden>";

    report_of(ini, sizeof ini - 1, "");
    CHECK(strstr(text, sent) != NULL);
}

/* A sync that can't reach the service prints the address it asked, with
 * the key or a code in it. */
static void codes_never_go(const char *user)
{
    static const char log[] =
        "gdl: sync: at start: The cross-save service couldn't be reached (https://example.com/v1/key/" KEY
        ": Couldn't resolve host name).\n"
        "gdl: saves: request 2: result 3: (https://example.com/v1/sync/ABCD2345: Timeout was reached).\n"
        "gdl: saves: request 4: result 3: (https://example.com/v1/pair/WXYZ6789 answered with too much).\n"
        "gdl: report not sent (https://example.com/v1/challenge: Timeout was reached)\n"
        "a service address that ends in /v1 itself: https://example.com/v1/v1/key/" KEY " failed\n"
        "https://example.com/v1/key/" KEY;
    static GdlReport r;

    gdl_report_init(&r, "1.0", NULL);
    r.home[0] = 0;
    snprintf(r.user, sizeof r.user, "%s", user);
    CHECK(gdl_report_add(&r, "last-run.log", log, sizeof log - 1) == 0);
    keep_and_read(&r);
    gdl_report_free(&r);
    CHECK(!strstr(text, KEY));
    CHECK(!strstr(text, "ABCD2345"));
    CHECK(!strstr(text, "WXYZ6789"));
    CHECK(strstr(text, "/: Couldn't resolve host name).\ngdl: saves: request 2: result 3: (https://example.com/v1/"));
    CHECK(strstr(text, "/ answered with too much).\ngdl: report not sent (https://example.com/v1/challenge: Timeout"));
}

/* A desync's inputs are base64, which can have /v1/ in it by chance: they
 * go byte for byte, or the session can't be replayed. An address before or
 * after them still loses its key. */
static void inputs_go_whole(void)
{
#define INPUTS                                                                                       \
    GDL_REPORT_INPUTS_BEGIN "\nH4sIAAAAAAAA/v1/ab/cdefghijklmnop+/v1/qr/st/v1/AAAAAAAAAAAAAAAAAAAAAAAAAAAAA\n/v1/uv/wx/v1/yz==\n" \
    GDL_REPORT_INPUTS_END "\n"
    static const char dump[] = "gdl: desync at 120 (https://example.com/v1/key/" KEY ": Timeout was reached)\n" INPUTS
                               "https://example.com/v1/key/" KEY " again\n";
    static const char sent[] = "gdl: desync at 120 (https://example.com/v1/key/: Timeout was reached)\n" INPUTS
                               "https://example.com/v1/key/ again\n";
    static GdlReport r;

    gdl_report_init(&r, "1.0", NULL);
    r.home[0] = r.user[0] = 0;
    CHECK(gdl_report_add(&r, "desync-120-host.txt", dump, sizeof dump - 1) == 0);
    CHECK(r.files[0].size == sizeof sent - 1);
    keep_and_read(&r);
    gdl_report_free(&r);
    CHECK(strstr(text, INPUTS) != NULL);
    CHECK(!strstr(text, KEY));
    CHECK(strstr(text, sent) != NULL);
}

/* The service refuses a description with control characters, and a paste
 * can hold ones of two bytes (U+0080 to U+009F). */
static void description_is_plain(void)
{
    static GdlReport r;

    gdl_report_init(&r, "1.0", NULL);
    gdl_report_set_description(&r, "It won\xC2\x92" "t start\xC2\x85" "\x07 again\xC2\xA0\xC3\xA9");
    CHECK(strcmp(r.description, "It wont start again\xC2\xA0\xC3\xA9") == 0);
    gdl_report_free(&r);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: test_report_private <scratch folder>\n");
        return 2;
    }
    folder = argv[1];
    make_dir(folder);
    key_never_goes();
    key_never_goes_by_name();
    key_never_goes_cut();
    the_rest_goes();
    codes_never_go("");
    codes_never_go("key");
    inputs_go_whole();
    description_is_plain();
    remove_dir(folder);
    if (failures) {
        fprintf(stderr, "report_private: %d checks failed\n", failures);
        return 1;
    }
    printf("report_private: ok\n");
    return 0;
}
