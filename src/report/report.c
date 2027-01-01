/* Problem reports (gdl_report.h, docs/report.md): what goes in, the
 * redaction, the .lur bundle, the saved copy and the issue form's link. */
#include "gdl_report.h"
#include "gdl_replace.h"
#include "gdl_sync.h"
#include "gdl_update.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__SWITCH__)
#include <dirent.h>
#include <switch.h>
#else
#include <dirent.h>
#include <sys/utsname.h>
#endif

/* Each file's limit in a report, and the whole report's, before gzip. The
 * service refuses more than 8 MB unpacked and 2 MB packed. */
#define LOG_MAX (1536u << 10)
#define FILE_MAX (512u << 10)
#define TOTAL_MAX (6u << 20)
#define PACKED_MAX ((2u << 20) - (64u << 10))
/* The most read of one file: what is hidden in it can make it shorter. */
#define READ_MAX (8u << 20)

/* ---- the header ---- */

const char *gdl_report_platform(void)
{
#if defined(__SWITCH__)
    return "switch";
#elif defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "mac";
#elif defined(__ANDROID__)
    return "android";
#else
    const char *deck = getenv("SteamDeck");
    FILE *f;
    char line[256];

    if (deck && strcmp(deck, "1") == 0)
        return "steamdeck";
    /* SteamOS is the Deck's own system. */
    if ((f = fopen("/etc/os-release", "r")) != NULL) {
        int steamos = 0;
        while (fgets(line, sizeof line, f))
            if (strncmp(line, "ID=steamos", 10) == 0 || strncmp(line, "ID=\"steamos\"", 12) == 0)
                steamos = 1;
        fclose(f);
        if (steamos)
            return "steamdeck";
    }
    return "linux";
#endif
}

void gdl_report_os(char *out, size_t n)
{
#if defined(__SWITCH__)
    u32 v = hosversionGet();
    snprintf(out, n, "Horizon %u.%u.%u", (unsigned)HOSVER_MAJOR(v), (unsigned)HOSVER_MINOR(v),
             (unsigned)HOSVER_MICRO(v));
#elif defined(_WIN32)
    /* GetVersionEx reports 6.2 to programs without a manifest that names
     * Windows 10; ntdll's RtlGetVersion tells the truth. */
    typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOW *);
    OSVERSIONINFOW vi;
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    RtlGetVersionFn get = nt ? (RtlGetVersionFn)(void *)GetProcAddress(nt, "RtlGetVersion") : NULL;

    memset(&vi, 0, sizeof vi);
    vi.dwOSVersionInfoSize = sizeof vi;
    if (get && get(&vi) == 0)
        snprintf(out, n, "Windows %lu.%lu.%lu", (unsigned long)vi.dwMajorVersion, (unsigned long)vi.dwMinorVersion,
                 (unsigned long)vi.dwBuildNumber);
    else
        snprintf(out, n, "Windows");
#else
    struct utsname u;
    if (uname(&u) == 0)
        snprintf(out, n, "%s %s %s", u.sysname, u.release, u.machine);
    else
        snprintf(out, n, "unknown");
#endif
}

/* Printable ASCII and UTF-8 only, at most n - 1 bytes, for one line of the
 * header (the GPU string comes from the driver). */
static void copy_line(char *dst, size_t n, const char *src)
{
    size_t k = 0;

    for (; src && *src && k + 1 < n; src++)
        dst[k++] = (unsigned char)*src < 0x20 ? ' ' : *src;
    dst[k] = 0;
}

#ifdef _WIN32
/* s, in the system's code page, in UTF-8: "" when it is the same. */
static void utf8_of(const char *s, char *out, size_t n)
{
    wchar_t w[600];

    out[0] = 0;
    if (!MultiByteToWideChar(CP_ACP, 0, s, -1, w, 600) ||
        !WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)n, NULL, NULL) || strcmp(s, out) == 0)
        out[0] = 0;
}
#endif

void gdl_report_init(GdlReport *r, const char *version, const char *gpu)
{
    const char *home, *user;
    char os[128];

    memset(r, 0, sizeof *r);
    copy_line(r->version, sizeof r->version, version ? version : gdl_version());
    copy_line(r->platform, sizeof r->platform, gdl_report_platform());
    gdl_report_os(os, sizeof os);
    copy_line(r->os, sizeof r->os, os);
    copy_line(r->gpu, sizeof r->gpu, gpu ? gpu : "");
#ifdef _WIN32
    home = getenv("USERPROFILE");
    user = getenv("USERNAME");
#else
    home = getenv("HOME");
    user = getenv("USER");
    if (!user || !*user)
        user = getenv("LOGNAME");
#endif
    /* A home of "/" or a short one would match everywhere. */
    if (home && strlen(home) >= 4 && strlen(home) < sizeof r->home)
        snprintf(r->home, sizeof r->home, "%s", home);
    if (user && strlen(user) < sizeof r->user)
        snprintf(r->user, sizeof r->user, "%s", user);
#ifdef _WIN32
    /* The environment's are in the system's code page; SDL and the log
     * write paths in UTF-8. A name in plain ASCII is the same in both. */
    utf8_of(r->home, r->home8, sizeof r->home8);
    utf8_of(r->user, r->user8, sizeof r->user8);
#endif
}

void gdl_report_free(GdlReport *r)
{
    for (int i = 0; i < r->nfiles; i++)
        free(r->files[i].data);
    r->nfiles = 0;
}

/* ---- names ---- */

static int digits(const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (!isdigit((unsigned char)s[i]))
            return 0;
    return n > 0;
}

int gdl_report_name_allowed(const char *name)
{
    static const char *const fixed[] = {"report.txt",      "gdl.log",           "last-run.log",
                                        "previous-run.log", "gdl.ini",          "netplay-stats.txt",
                                        "exit-state.txt",   "missing.txt",      "fatal.txt"};
    size_t n = name ? strlen(name) : 0;

    for (size_t i = 0; i < sizeof fixed / sizeof fixed[0]; i++)
        if (strcmp(name ? name : "", fixed[i]) == 0)
            return 1;
    if (n < 5 || strcmp(name + n - 4, ".txt") != 0)
        return 0;
    /* crash-YYYYMMDD-HHMMSS.txt */
    if (n == 25 && strncmp(name, "crash-", 6) == 0 && digits(name + 6, 8) && name[14] == '-' &&
        digits(name + 15, 6))
        return 1;
    /* crash-tick<n>.txt (the Switch before its clock is known) */
    if (strncmp(name, "crash-tick", 10) == 0 && n > 14 && n <= 34 && digits(name + 10, n - 14))
        return 1;
    /* desync-<frame>-host.txt, desync-<frame>-join.txt */
    if (strncmp(name, "desync-", 7) == 0 && n >= 17) {
        const char *dash = strchr(name + 7, '-');
        size_t fl = dash ? (size_t)(dash - (name + 7)) : 0;
        if (dash && fl <= 10 && digits(name + 7, fl) && (strcmp(dash, "-host.txt") == 0 || strcmp(dash, "-join.txt") == 0))
            return 1;
    }
    return 0;
}

typedef struct Buf {
    char *p;
    size_t n, cap;
    int failed;
} Buf;

static void buf_add(Buf *b, const void *data, size_t n)
{
    if (b->failed)
        return;
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        char *nb;
        while (cap < b->n + n + 1)
            cap *= 2;
        nb = (char *)realloc(b->p, cap);
        if (!nb) {
            b->failed = 1;
            return;
        }
        b->p = nb;
        b->cap = cap;
    }
    memcpy(b->p + b->n, data, n);
    b->n += n;
    b->p[b->n] = 0;
}

static void buf_str(Buf *b, const char *s)
{
    buf_add(b, s, strlen(s));
}

/* ---- redaction ---- */

static int word_char(unsigned char c)
{
    return isalnum(c) || c == '_' || c >= 0x80;
}

static int slash(char c)
{
    return c == '/' || c == '\\';
}

/* s[i..n) starts with this, in any case. */
static int starts(const char *s, size_t n, size_t i, const char *with)
{
    for (; *with; with++, i++)
        if (i >= n || tolower((unsigned char)s[i]) != *with)
            return 0;
    return 1;
}

static int all_hex(const char *s)
{
    for (; *s; s++)
        if (!isxdigit((unsigned char)*s))
            return 0;
    return 1;
}

#if defined(_WIN32) || defined(__APPLE__)
#define FOLD(c) tolower((unsigned char)(c))
#else
#define FOLD(c) ((unsigned char)(c))
#endif

/* Past a few slashes in a row ("C:\\\\Users" in quoted text). */
static size_t past_slashes(const char *s, size_t n, size_t i)
{
    for (int k = 0; k < 8 && i < n && slash(s[i]); k++)
        i++;
    return i;
}

/* How long home is at s (any slashes matching any), or 0. */
static size_t home_at(const char *s, size_t left, const char *home, size_t hn)
{
    size_t i = 0, j = 0;

    if (hn == 0)
        return 0;
    while (j < hn) {
        if (i >= left)
            return 0;
        if (slash(home[j])) {
            if (!slash(s[i]))
                return 0;
            i = past_slashes(s, left, i);
            j = past_slashes(home, hn, j);
            continue;
        }
        if (FOLD(s[i]) != FOLD(home[j]))
            return 0;
        i++;
        j++;
    }
    /* The whole folder, not the start of a longer name. */
    if (i < left && word_char((unsigned char)s[i]))
        return 0;
    return i;
}

/* The length of the inputs block starting at s[i] (a line's start, its
 * BEGIN line through its END line's newline), or 0. Only what
 * report_inputs.c writes: a gzip member in base64, 76 a line. Anything
 * else between the two lines is text, and redacted as text. */
static size_t inputs_block(const char *s, size_t n, size_t i)
{
    static const char begin[] = GDL_REPORT_INPUTS_BEGIN "\n", end[] = GDL_REPORT_INPUTS_END;
    size_t bl = sizeof begin - 1, el = sizeof end - 1, j = i + bl, line = 76;

    if ((i && s[i - 1] != '\n') || n - i < bl || memcmp(s + i, begin, bl) != 0 || n - j < 4 ||
        memcmp(s + j, "H4sI", 4) != 0)
        return 0;
    while (n - j < el || memcmp(s + j, end, el) != 0) {
        size_t k = j;
        while (k < n && k - j < 76 && (isalnum((unsigned char)s[k]) || s[k] == '+' || s[k] == '/' || s[k] == '='))
            k++;
        if (line != 76 || k == j || k >= n || s[k] != '\n')
            return 0; /* only the last line is shorter */
        line = k - j;
        j = k + 1;
    }
    j += el;
    if (j < n && s[j] == '\r')
        j++;
    if (j < n && s[j] == '\n')
        j++;
    return j - i;
}

static const char *find_inputs(const char *s, size_t n, size_t *len)
{
    for (size_t i = 0; i < n; i++)
        if ((i == 0 || s[i - 1] == '\n') && (*len = inputs_block(s, n, i)) != 0)
            return s + i;
    return NULL;
}

/* A symbol of a sync key or a code (gdl_sync.h) as it may be typed. */
static int code_symbol(char c)
{
    return ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) && c != 'U' && c != 'u';
}

/* Past what a key, a code or a token is made of. */
static size_t past_secret(const char *s, size_t n, size_t i)
{
    while (i < n && ((unsigned char)s[i] < 0x80) && (isalnum((unsigned char)s[i]) || strchr("-_%~.", s[i])) && s[i])
        i++;
    return i;
}

/* groups of len symbols from s[i], a - or a space between: where they end,
 * or 0. *digit and *letter: whether one is among them. */
static size_t groups(const char *s, size_t n, size_t i, int count, int len, int *digit, int *letter)
{
    char sep = 0;

    *digit = *letter = 0;
    for (int g = 0; g < count; g++) {
        if (g) {
            if (i >= n || (s[i] != '-' && s[i] != ' ') || (sep && s[i] != sep))
                return 0;
            sep = s[i++];
        }
        for (int k = 0; k < len; k++, i++) {
            if (i >= n || !code_symbol(s[i]))
                return 0;
            if (isdigit((unsigned char)s[i]))
                *digit = 1;
            else
                *letter = 1;
        }
    }
    return i < n && (word_char((unsigned char)s[i]) || (count > 1 && s[i] == '-')) ? 0 : i;
}

/* A secret at s[i]: where it ends, with *from its start, or 0. */
static size_t secret_at(const char *s, size_t n, size_t i, size_t *from)
{
    static const char *const tokens[] = {"ghp_", "gho_", "ghu_", "ghs_", "ghr_", "github_pat_"};
    int digit, letter, fresh = i == 0 || (!word_char((unsigned char)s[i - 1]) && s[i - 1] != '-');
    size_t j, e;

    /* Cross-save's addresses, as older logs have them: .../v1/key/<key>. */
    if (slash(s[i])) {
        static const char *const names[] = {"key", "pair", "sync"};
        j = past_slashes(s, n, i);
        if (!starts(s, n, j, "v1") || (e = past_slashes(s, n, j + 2)) == j + 2)
            return 0;
        for (size_t k = 0; k < 3; k++)
            if (starts(s, n, e, names[k])) {
                j = e + strlen(names[k]);
                *from = past_slashes(s, n, j);
                if (*from > j && (e = past_secret(s, n, *from)) > *from)
                    return e;
                return 0;
            }
        return 0;
    }
    /* A name and password in an address. */
    if (s[i] == ':' && n - i > 3 && s[i + 1] == '/' && s[i + 2] == '/') {
        for (j = i + 3; j < n && j - i < 300 && (unsigned char)s[j] > ' ' && !strchr("/\\\"'<>@", s[j]); j++)
            ;
        *from = i + 3;
        return j < n && s[j] == '@' && j > *from ? j : 0;
    }
    /* gdl.ini's [sync] key, commented out or under any section. */
    if (i == 0 || s[i - 1] == '\n' || s[i - 1] == '\r') {
        for (j = i; j < n && j - i < 32 && s[j] != '\n' && s[j] != '\r' && !isalnum((unsigned char)s[j]); j++)
            ;
        if (starts(s, n, j, "key")) {
            for (j += 3; j < n && (s[j] == ' ' || s[j] == '\t'); j++)
                ;
            if (j < n && s[j] == '=') {
                for (j++; j < n && (s[j] == ' ' || s[j] == '\t'); j++)
                    ;
                for (e = j; e < n && s[e] != '\n' && s[e] != '\r'; e++)
                    ;
                *from = j;
                if (e > j)
                    return e;
            }
        }
    }
    if (!word_char((unsigned char)s[i]))
        return 0;
    if (starts(s, n, i, "sync_key")) { /* GDL_SYNC_KEY=... */
        for (j = i + 8; j < n && j - i < 16 && s[j] && strchr(" \t\"'=:", s[j]); j++)
            ;
        *from = j;
        e = past_secret(s, n, j);
        return memchr(s + i, '=', j - i) || memchr(s + i, ':', j - i) ? (e > j ? e : 0) : 0;
    }
    if (!fresh && (i == 0 || s[i - 1] != '-'))
        return 0;
    *from = i;
    for (size_t k = 0; k < sizeof tokens / sizeof tokens[0]; k++)
        if (starts(s, n, i, tokens[k]) && (e = past_secret(s, n, i)) - i > strlen(tokens[k]) + 8)
            return e;
    /* A key on its own, whole or in fives; a code as it is shown. */
    if ((e = groups(s, n, i, 1, GDL_SYNC_KEY, &digit, &letter)) != 0 && digit)
        return e;
    if (!fresh)
        return 0;
    if ((e = groups(s, n, i, 4, 5, &digit, &letter)) != 0 && (digit || s[i + 5] == '-'))
        return e;
    if ((e = groups(s, n, i, 2, 4, &digit, &letter)) != 0 && letter && s[i + 4] == '-') {
        for (j = i; j < e && !islower((unsigned char)s[j]); j++)
            ;
        if (j == e)
            return e;
    }
    return 0;
}

char *gdl_report_hide(const char *s, size_t n, size_t *out_n)
{
    Buf b;
    char *plain;
    size_t i = 0, from = 0, kept = 0, k = 0;

    /* Text in two bytes a character, or a file padded with zeros, reads as
     * the text it is. */
    if (!(plain = (char *)malloc(n + 1)))
        return NULL;
    for (i = 0; i < n; i++)
        if (s[i])
            plain[k++] = s[i];
    n = k;
    memset(&b, 0, sizeof b);
    buf_add(&b, "", 0);
    for (i = 0; i < n;) {
        size_t e = inputs_block(plain, n, i);
        if (e) {
            i += e; /* pads only, and a run of base64 could look like a key */
            continue;
        }
        e = secret_at(plain, n, i, &from);
        if (!e) {
            i++;
            continue;
        }
        buf_add(&b, plain + kept, from - kept);
        buf_str(&b, "<hidden>");
        i = kept = e;
    }
    buf_add(&b, plain + kept, n - kept);
    free(plain);
    if (b.failed) {
        free(b.p);
        return NULL;
    }
    if (out_n)
        *out_n = b.n;
    return b.p;
}

char *gdl_report_redact(const char *s, size_t n, const char *home, const char *user, size_t *out_n)
{
    static const char rep[] = "<home>";
    size_t hn = home ? strlen(home) : 0, un = user ? strlen(user) : 0, cap = n + 64, k = 0, i = 0;
    char *out = (char *)malloc(cap + 1);
    char msys[600];
    size_t mn = 0;

    if (!out)
        return NULL;
    /* A user name that could be part of a number is left alone, as are
     * one- and two-letter ones: addresses and offsets stay as they are. */
    if (un < 3 || all_hex(user) || strspn(user, "0123456789") == un)
        un = 0;
    /* Nor one that is a word the game's own lines start with ("gdl:
     * crash:", "gdl: version"), which a crash report's reader matches. */
    if (un) {
        static const char *const words[] = {"gdl", "crash", "version", "frame", "base", "stub", "watchdog", "net"};
        for (size_t w = 0; w < sizeof words / sizeof words[0]; w++) {
            size_t j = 0;
            while (j < un && words[w][j] && tolower((unsigned char)user[j]) == words[w][j])
                j++;
            if (j == un && !words[w][j])
                un = 0;
        }
    }
    while (hn > 1 && (home[hn - 1] == '/' || home[hn - 1] == '\\'))
        hn--;
    /* C:\Users\name is also /c/Users/name in a Git Bash or MSYS path. */
    if (hn > 3 && home[1] == ':' && hn + 2 < sizeof msys) {
        msys[0] = '/';
        msys[1] = (char)tolower((unsigned char)home[0]);
        memcpy(msys + 2, home + 2, hn - 2);
        mn = hn;
        msys[mn] = 0;
    }
    while (i < n) {
        size_t m, blk = inputs_block(s, n, i);
        if (blk) {
            /* A desync's inputs (report_inputs.c): generated bytes, pads
             * only, where a name could turn up in the base64 by chance. */
            if (k + blk > cap) {
                char *nb;
                cap = k + blk + cap;
                nb = (char *)realloc(out, cap + 1);
                if (!nb) {
                    free(out);
                    return NULL;
                }
                out = nb;
            }
            memcpy(out + k, s + i, blk);
            k += blk;
            i += blk;
            continue;
        }
        m = home_at(s + i, n - i, home, hn);
        if (!m && mn)
            m = home_at(s + i, n - i, msys, mn);
        if (!m && un && n - i >= un && (i == 0 || !word_char((unsigned char)s[i - 1]))) {
            size_t j;
            for (j = 0; j < un && FOLD(s[i + j]) == FOLD(user[j]); j++)
                ;
            if (j == un && (i + un == n || !word_char((unsigned char)s[i + un])))
                m = un;
        }
        if (k + sizeof rep > cap) {
            char *nb;
            cap = cap * 2 + sizeof rep;
            nb = (char *)realloc(out, cap + 1);
            if (!nb) {
                free(out);
                return NULL;
            }
            out = nb;
        }
        if (m) {
            memcpy(out + k, rep, sizeof rep - 1);
            k += sizeof rep - 1;
            i += m;
        } else {
            out[k++] = s[i++];
        }
    }
    out[k] = 0;
    if (out_n)
        *out_n = k;
    return out;
}

/* ---- files ---- */

/* The length of a valid UTF-8 sequence at s (at most left bytes), or 0. */
static size_t utf8_len(const unsigned char *s, size_t left)
{
    size_t need;
    uint32_t cp;

    if (s[0] < 0x80)
        return 1;
    if ((s[0] & 0xE0) == 0xC0)
        need = 2, cp = s[0] & 0x1F;
    else if ((s[0] & 0xF0) == 0xE0)
        need = 3, cp = s[0] & 0x0F;
    else if ((s[0] & 0xF8) == 0xF0)
        need = 4, cp = s[0] & 0x07;
    else
        return 0;
    if (left < need)
        return 0;
    for (size_t i = 1; i < need; i++) {
        if ((s[i] & 0xC0) != 0x80)
            return 0;
        cp = cp << 6 | (s[i] & 0x3F);
    }
    if ((need == 2 && cp < 0x80) || (need == 3 && cp < 0x800) || (need == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
        (cp >= 0xD800 && cp <= 0xDFFF))
        return 0;
    return need;
}

/* Plain text as the service takes it, in place: valid UTF-8, no NUL and
 * no control characters but tab, CR and LF (others become '?'). */
static void plain_text(char *s, size_t *n)
{
    size_t i = 0, k = 0;

    while (i < *n) {
        unsigned char c = (unsigned char)s[i];
        size_t l = utf8_len((const unsigned char *)s + i, *n - i);
        if (l == 1 && c < 0x20 && c != '\t' && c != '\r' && c != '\n')
            l = 0;
        if (l == 1 && c == 0x7F)
            l = 0;
        if (l == 0) {
            s[k++] = '?';
            i++;
            continue;
        }
        memmove(s + k, s + i, l);
        k += l;
        i += l;
    }
    *n = k;
    s[k] = 0;
}

static int is_log(const char *name)
{
    size_t n = strlen(name);
    return n > 4 && strcmp(name + n - 4, ".log") == 0;
}

/* The last newline in s[0..n), or NULL. */
static const char *memrchr_compat(const char *s, size_t n)
{
    while (n--)
        if (s[n] == '\n')
            return s + n;
    return NULL;
}

/* Takes the key or code out of cross-save addresses, in place. A failed
 * request's error names its whole address (sync_net.c) and goes to the
 * log, and what follows /v1/key/, /v1/pair/ or /v1/sync/ opens the
 * player's saves. The word between the slashes can be <home> here. */
static void drop_codes(char *s, size_t *n)
{
    static const char at[] = "/v1/";
    size_t i = 0, k = 0;

    while (i < *n) {
        size_t e = i + sizeof at - 1, blk = inputs_block(s, *n, i);
        if (blk) {
            /* A desync's inputs: base64, where /v1/ can turn up by chance. */
            memmove(s + k, s + i, blk);
            k += blk;
            i += blk;
            continue;
        }
        if (*n - i < sizeof at - 1 || memcmp(s + i, at, sizeof at - 1) != 0) {
            s[k++] = s[i++];
            continue;
        }
        while (e < *n && s[e] != '/' && !isspace((unsigned char)s[e]))
            e++;
        if (e < *n && s[e] == '/')
            e++;
        memmove(s + k, s + i, e - i);
        k += e - i;
        for (i = e; i < *n && !isspace((unsigned char)s[i]) && s[i] != ':' && s[i] != ')'; i++)
            ;
    }
    *n = k;
}

int gdl_report_add(GdlReport *r, const char *name, const char *data, size_t n)
{
    static const char cut_head[] = "[earlier lines cut]\n", cut_tail[] = "\n[later lines cut]\n",
                      cut_mid[] = "[later lines cut]\n";
    size_t lim = is_log(name) ? LOG_MAX : FILE_MAX, rn = 0, bl = 0;
    const char *blk;
    char *plain, *red, *text;
    size_t pn = 0;
    int slot;

    if (!gdl_report_name_allowed(name))
        return -1;
    for (slot = 0; slot < r->nfiles && strcmp(r->files[slot].name, name) != 0; slot++)
        ;
    if (slot == GDL_REPORT_MAX_FILES)
        return -1;
    plain = gdl_report_hide(data, n, &pn);
    red = plain ? gdl_report_redact(plain, pn, r->home, r->user, &rn) : NULL;
    free(plain);
    if (red && (r->home8[0] || r->user8[0])) {
        plain = red;
        pn = rn;
        red = gdl_report_redact(plain, pn, r->home8, r->user8, &rn);
        free(plain);
    }
    if (!red)
        return -1;
    drop_codes(red, &rn);
    text = (char *)malloc(rn + sizeof cut_head + sizeof cut_tail + 1);
    if (!text) {
        free(red);
        return -1;
    }
    if (rn > lim && is_log(name)) {
        /* A log keeps its newest lines, from a line's start. */
        const char *p = red + (rn - lim), *nl = memchr(p, '\n', lim);
        size_t keep;
        if (nl)
            p = nl + 1;
        keep = (size_t)(red + rn - p);
        memcpy(text, cut_head, sizeof cut_head - 1);
        memcpy(text + sizeof cut_head - 1, p, keep);
        rn = sizeof cut_head - 1 + keep;
    } else if (rn > lim && (blk = find_inputs(red, rn, &bl)) != NULL && bl + 4096 < lim) {
        /* A desync dump keeps its inputs whole, and as much of the state
         * dump before them as fits. */
        size_t head = lim - bl;
        const char *nl;
        if (head > (size_t)(blk - red))
            head = (size_t)(blk - red);
        nl = head ? memrchr_compat(red, head) : NULL;
        head = nl ? (size_t)(nl - red) + 1 : 0;
        memcpy(text, red, head);
        memcpy(text + head, cut_mid, sizeof cut_mid - 1);
        memcpy(text + head + sizeof cut_mid - 1, blk, bl);
        rn = head + sizeof cut_mid - 1 + bl;
    } else if (rn > lim) {
        /* A report keeps its start, where the reason is. */
        memcpy(text, red, lim);
        memcpy(text + lim, cut_tail, sizeof cut_tail - 1);
        rn = lim + sizeof cut_tail - 1;
    } else {
        memcpy(text, red, rn);
    }
    free(red);
    plain_text(text, &rn);
    if (slot == r->nfiles) {
        r->nfiles++;
    } else {
        free(r->files[slot].data);
    }
    snprintf(r->files[slot].name, sizeof r->files[slot].name, "%s", name);
    r->files[slot].data = text;
    r->files[slot].size = rn;
    return 0;
}

/* A file, or of one past READ_MAX the part a report keeps: a log's end,
 * another's start. */
static char *read_file(const char *path, int log, size_t *n)
{
#ifdef _WIN32
    struct _stat64 st; /* a log past 2 GB too */
    int rc = _stat64(path, &st);
#else
    struct stat st;
    int rc = stat(path, &st);
#endif
    FILE *f;
    char *buf;

    *n = 0;
    /* A folder or a pipe by that name is no file of ours. */
    if (rc != 0 || (st.st_mode & S_IFMT) != S_IFREG || !(f = fopen(path, "rb")))
        return NULL;
    if (log && st.st_size > (long)READ_MAX && fseek(f, -(long)READ_MAX, SEEK_END) != 0)
        rewind(f);
    buf = (char *)malloc(READ_MAX + 1);
    if (buf)
        *n = fread(buf, 1, READ_MAX, f);
    if (buf && *n == 0 && ferror(f)) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    if (buf)
        buf[*n] = 0;
    return buf;
}

/* A folder's files whose names start with prefix: the newest `keep` of
 * them by time, newest first, into names (each 64 bytes). */
typedef struct Found {
    char name[64];
    char dir[1024];
    time_t t;
} Found;

static void consider(Found *best, int keep, int *have, const char *dir, const char *name, time_t t)
{
    int i, j;

    for (i = 0; i < *have; i++)
        if (strcmp(best[i].name, name) == 0)
            return; /* an earlier folder has it */
    for (i = 0; i < *have && best[i].t >= t; i++)
        ;
    if (i >= keep)
        return;
    if (*have < keep)
        (*have)++;
    for (j = *have - 1; j > i; j--)
        best[j] = best[j - 1];
    snprintf(best[i].name, sizeof best[i].name, "%s", name);
    snprintf(best[i].dir, sizeof best[i].dir, "%s", dir);
    best[i].t = t;
}

static void newest(const char *dir, const char *prefix, Found *best, int keep, int *have)
{
    char path[1200];
    struct stat st;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h;

    snprintf(path, sizeof path, "%s/%s*.txt", dir, prefix);
    h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (!gdl_report_name_allowed(fd.cFileName))
            continue;
        snprintf(path, sizeof path, "%s/%s", dir, fd.cFileName);
        if (stat(path, &st) == 0)
            consider(best, keep, have, dir, fd.cFileName, st.st_mtime);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    struct dirent *e;

    if (!d)
        return;
    while ((e = readdir(d)) != NULL) {
        if (strncmp(e->d_name, prefix, strlen(prefix)) != 0 || !gdl_report_name_allowed(e->d_name))
            continue;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (stat(path, &st) == 0)
            consider(best, keep, have, dir, e->d_name, st.st_mtime);
    }
    closedir(d);
#endif
}

static size_t total_size(const GdlReport *r)
{
    size_t t = 0;
    for (int i = 0; i < r->nfiles; i++)
        t += r->files[i].size;
    return t;
}

/* Whether s[0..n) starts with word (lower case), in any case and not as
 * part of a longer one. */
static int starts_with_word(const char *s, size_t n, const char *word)
{
    size_t i;

    for (i = 0; word[i]; i++)
        if (i == n || tolower((unsigned char)s[i]) != word[i])
            return 0;
    return i == n || !word_char((unsigned char)s[i]);
}

/* gdl.ini's text without the sync key, in place: whoever has the key can
 * read and replace the player's saves (docs/cross-save.md). Sections and
 * names are read as src/platform/sdl/config.c reads them. A line named key
 * goes from [sync] and from before any section. A key can be in a comment
 * too, so [sync]'s comments go, and a commented-out key line anywhere. */
static void drop_sync_key(char *s, size_t *n)
{
    size_t i = 0, k = 0;
    int in = 0; /* 0 before any section, 1 in [sync], 2 in another */

    while (i < *n) {
        size_t a = i, e = i;
        int note = 0;
        while (e < *n && s[e++] != '\n')
            ;
        for (; a < e && (isspace((unsigned char)s[a]) || s[a] == '#' || s[a] == ';'); a++)
            note |= s[a] == '#' || s[a] == ';';
        if (a < e && s[a] == '[') {
            const char *end = memchr(s + a, ']', e - a);
            size_t b = a + 1;
            while (b < e && isspace((unsigned char)s[b]))
                b++;
            /* A commented-out [sync] may have its key below it. */
            if (starts_with_word(s + b, e - b, "sync"))
                in = 1;
            else if (end && !note)
                in = 2;
            if (end)
                e = (size_t)(end - s) + 1; /* what follows on the line is looked at next */
        }
        if (starts_with_word(s + a, e - a, "key") ? !note && in == 2 : !note || in != 1) {
            memmove(s + k, s + i, e - i);
            k += e - i;
        }
        i = e;
    }
    *n = k;
}

static int add_path(GdlReport *r, const char *path, const char *name)
{
    size_t n;
    char *data = read_file(path, is_log(name), &n);
    int rc;

    if (!data)
        return -1;
    if (total_size(r) + (n < LOG_MAX ? n : LOG_MAX) > TOTAL_MAX) {
        free(data);
        return -1;
    }
    /* Before the redaction and the size limit, which could hide the line. */
    if (strcmp(name, "gdl.ini") == 0)
        drop_sync_key(data, &n);
    rc = gdl_report_add(r, name, data, n);
    free(data);
    return rc;
}

static void header_text(const GdlReport *r)
{
    char text[1024];
    time_t t = time(NULL);
    struct tm tm;

#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    snprintf(text, sizeof text,
             "Legacy Unbound problem report\nversion: %s\nplatform: %s\nos: %s\ngpu: %s\n"
             "made: %04d-%02d-%02d %02d:%02d:%02d UTC\n",
             r->version, r->platform, r->os, r->gpu[0] ? r->gpu : "unknown", tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    gdl_report_add((GdlReport *)r, "report.txt", text, strlen(text));
}

int gdl_report_collect(GdlReport *r, const char *const *dirs)
{
    static const char *const names[] = {"gdl.log",     "last-run.log",   "previous-run.log", "gdl.ini",
                                        "netplay-stats.txt", "exit-state.txt", "missing.txt", "fatal.txt"};
    Found crash[2], desync[2];
    int nc = 0, nd = 0, d, i;
    char path[1200];

    header_text(r);
    for (i = 0; i < 2; i++) {
        for (d = 0; dirs[d]; d++)
            newest(dirs[d], i == 0 ? "crash-" : "desync-", i == 0 ? crash : desync, 2, i == 0 ? &nc : &nd);
    }
    /* The crash and desync reports first: they are small and say the most. */
    for (i = 0; i < nc; i++) {
        snprintf(path, sizeof path, "%s/%s", crash[i].dir, crash[i].name);
        add_path(r, path, crash[i].name);
    }
    for (i = 0; i < nd; i++) {
        snprintf(path, sizeof path, "%s/%s", desync[i].dir, desync[i].name);
        add_path(r, path, desync[i].name);
    }
    for (i = 0; i < (int)(sizeof names / sizeof names[0]); i++) {
        for (d = 0; dirs[d]; d++) {
            snprintf(path, sizeof path, "%s/%s", dirs[d], names[i]);
            if (add_path(r, path, names[i]) == 0)
                break;
        }
    }
    return r->nfiles;
}

/* text without control characters (but new lines and tabs) and bytes that
 * aren't UTF-8, then without secrets: in that order, since a dropped byte
 * may have parted one. malloc'd, or NULL. */
static char *clean_text(const char *text)
{
    size_t n = strlen(text), i = 0, k = 0;
    char *plain = (char *)malloc(n + 1), *hidden;

    if (!plain)
        return NULL;
    while (i < n) {
        unsigned char c = (unsigned char)text[i];
        size_t l = utf8_len((const unsigned char *)text + i, n - i);
        if (l == 0 || (l == 1 && ((c < 0x20 && c != '\n' && c != '\t') || c == 0x7F)) ||
            (l == 2 && c == 0xC2 && (unsigned char)text[i + 1] < 0xA0)) {
            i++;
            continue;
        }
        memcpy(plain + k, text + i, l);
        k += l;
        i += l;
    }
    hidden = gdl_report_hide(plain, k, NULL);
    free(plain);
    return hidden;
}

void gdl_report_set_description(GdlReport *r, const char *text)
{
    size_t i = 0, chars = 0, n;
    char *clean = clean_text(text ? text : "");

    n = clean ? strlen(clean) : 0;
    while (i < n && chars < GDL_REPORT_DESC_MAX) {
        size_t l = utf8_len((const unsigned char *)clean + i, n - i);
        if (l == 0 || i + l >= sizeof r->description)
            break;
        i += l;
        chars++;
    }
    if (i)
        memcpy(r->description, clean, i);
    r->description[i] = 0;
    free(clean);
}

int gdl_report_count(const GdlReport *r)
{
    return r->nfiles;
}

const char *gdl_report_file_name(const GdlReport *r, int i)
{
    return i >= 0 && i < r->nfiles ? r->files[i].name : "";
}

size_t gdl_report_file_size(const GdlReport *r, int i)
{
    return i >= 0 && i < r->nfiles ? r->files[i].size : 0;
}

/* ---- the bundle ---- */

/* A JSON string. */
static void buf_json(Buf *b, const char *s)
{
    buf_str(b, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        char esc[8];
        if (c == '"' || c == '\\') {
            esc[0] = '\\';
            esc[1] = (char)c;
            buf_add(b, esc, 2);
        } else if (c == '\n') {
            buf_str(b, "\\n");
        } else if (c == '\t') {
            buf_str(b, "\\t");
        } else if (c < 0x20) {
            snprintf(esc, sizeof esc, "\\u%04x", c);
            buf_str(b, esc);
        } else {
            buf_add(b, s, 1);
        }
    }
    buf_str(b, "\"");
}

/* Packs with each log cut to at most log_max bytes from its end. */
static int pack_once(const GdlReport *r, size_t log_max, unsigned char **out, size_t *n)
{
    Buf man, body;
    unsigned char *gz[GDL_REPORT_MAX_FILES];
    size_t gzn[GDL_REPORT_MAX_FILES], sizes[GDL_REPORT_MAX_FILES];
    char num[64];
    unsigned char len4[4];
    int i, rc = -1;

    memset(&man, 0, sizeof man);
    memset(&body, 0, sizeof body);
    memset(gz, 0, sizeof gz);
    for (i = 0; i < r->nfiles; i++) {
        const char *d = r->files[i].data;
        size_t s = r->files[i].size;
        /* Only on a second try: the first sends what the confirm screen showed. */
        if (log_max < LOG_MAX && is_log(r->files[i].name) && s > log_max) {
            const char *p = d + (s - log_max), *nl = memchr(p, '\n', log_max);
            if (nl)
                p = nl + 1;
            s = (size_t)(d + s - p);
            d = p;
        }
        sizes[i] = s;
        if (gdl_report_gzip((const unsigned char *)d, s, &gz[i], &gzn[i]) != 0)
            goto out;
    }
    buf_str(&man, "{\"format\":1,\"version\":");
    buf_json(&man, r->version);
    buf_str(&man, ",\"platform\":");
    buf_json(&man, r->platform);
    buf_str(&man, ",\"os\":");
    buf_json(&man, r->os);
    buf_str(&man, ",\"gpu\":");
    buf_json(&man, r->gpu);
    buf_str(&man, ",\"description\":");
    buf_json(&man, r->description);
    buf_str(&man, ",\"files\":[");
    for (i = 0; i < r->nfiles; i++) {
        buf_str(&man, i ? ",{\"name\":" : "{\"name\":");
        buf_json(&man, r->files[i].name);
        snprintf(num, sizeof num, ",\"size\":%lu,\"gz\":%lu}", (unsigned long)sizes[i], (unsigned long)gzn[i]);
        buf_str(&man, num);
    }
    buf_str(&man, "]}");
    if (man.failed || man.n > 65536)
        goto out;
    buf_add(&body, "LUR1", 4);
    for (i = 0; i < 4; i++)
        len4[i] = (unsigned char)(man.n >> (8 * i));
    buf_add(&body, len4, 4);
    buf_add(&body, man.p, man.n);
    for (i = 0; i < r->nfiles; i++)
        buf_add(&body, gz[i], gzn[i]);
    if (body.failed)
        goto out;
    *out = (unsigned char *)body.p;
    *n = body.n;
    body.p = NULL;
    rc = 0;
out:
    for (i = 0; i < r->nfiles; i++)
        free(gz[i]);
    free(man.p);
    free(body.p);
    return rc;
}

int gdl_report_pack(const GdlReport *r, unsigned char **out, size_t *n)
{
    size_t log_max = LOG_MAX;

    *out = NULL;
    *n = 0;
    /* Over the service's 2 MB packed, the logs give up their oldest lines. */
    for (;;) {
        if (pack_once(r, log_max, out, n) != 0)
            return -1;
        if (*n <= PACKED_MAX || log_max < 4096)
            return *n <= PACKED_MAX ? 0 : -1;
        free(*out);
        *out = NULL;
        log_max /= 2;
    }
}

int gdl_report_save(const unsigned char *bundle, size_t n, const char *dir, char *path, size_t pathsz)
{
    time_t t = time(NULL);
    struct tm tm;

#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    snprintf(path, pathsz, "%s/legacy-unbound-report-%04d%02d%02d-%02d%02d%02d.lur", dir && *dir ? dir : ".",
             tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return gdl_replace_write(path, bundle, n, NULL);
}

/* ---- the issue form ---- */

static const char *form_platform(const char *p)
{
    if (!p)
        return "";
    if (!strcmp(p, "windows"))
        return "Windows";
    if (!strcmp(p, "linux"))
        return "Linux";
    if (!strcmp(p, "steamdeck"))
        return "Steam Deck";
    if (!strcmp(p, "mac"))
        return "Mac";
    if (!strcmp(p, "switch"))
        return "Switch";
    if (!strcmp(p, "android"))
        return "Android";
    return p;
}

/* s percent-encoded onto out at *k, stopping before a character that
 * would pass limit; how many bytes of s went. */
static size_t enc(char *out, size_t *k, size_t limit, const char *s, size_t n)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t i = 0;

    while (i < n) {
        size_t l = utf8_len((const unsigned char *)s + i, n - i), need = 0, j;
        if (l == 0)
            l = 1;
        for (j = 0; j < l; j++) {
            unsigned char c = (unsigned char)s[i + j];
            need += isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' ? 1 : 3;
        }
        if (*k + need >= limit)
            break;
        for (j = 0; j < l; j++) {
            unsigned char c = (unsigned char)s[i + j];
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                out[(*k)++] = (char)c;
            } else {
                out[(*k)++] = '%';
                out[(*k)++] = hex[c >> 4];
                out[(*k)++] = hex[c & 15];
            }
        }
        i += l;
    }
    out[*k] = 0;
    return i;
}

static void lit(char *out, size_t *k, size_t limit, const char *s)
{
    size_t n = strlen(s);
    if (*k + n < limit) {
        memcpy(out + *k, s, n);
        *k += n;
        out[*k] = 0;
    }
}

size_t gdl_report_issue_url(char *out, size_t n, const char *code, const char *platform, const char *version,
                            const char *what, int from_crash)
{
    static const char more[] = " (full text in the report)";
    size_t limit = n < GDL_REPORT_URL_MAX ? n : GDL_REPORT_URL_MAX, k = 0;
    char *hidden;

    if (n == 0)
        return 0;
    what = hidden = what && *what ? clean_text(what) : NULL; /* the form is public */
    out[0] = 0;
    lit(out, &k, limit, GDL_REPORT_ISSUES "?template=bug.yml");
    if (code && *code) {
        lit(out, &k, limit, "&report=");
        enc(out, &k, limit, code, strlen(code));
    }
    lit(out, &k, limit, "&platform=");
    enc(out, &k, limit, form_platform(platform), strlen(form_platform(platform)));
    if (version && *version) {
        lit(out, &k, limit, "&version=");
        enc(out, &k, limit, version, strlen(version));
    }
    if (from_crash)
        lit(out, &k, limit, "&source=crash-prompt");
    if (what && *what) {
        /* The title: the description's first line, short. */
        size_t tl = strcspn(what, "\n"), wn = strlen(what), went, start;
        char title[80];
        if (tl > 60) {
            size_t c = 57;
            while (c > 0 && ((unsigned char)what[c] & 0xC0) == 0x80)
                c--;
            snprintf(title, sizeof title, "%.*s...", (int)c, what);
        } else {
            snprintf(title, sizeof title, "%.*s", (int)tl, what);
        }
        lit(out, &k, limit, "&title=");
        enc(out, &k, limit, title, strlen(title));
        lit(out, &k, limit, "&what=");
        start = k;
        /* Room kept for the note in case it's cut (3 bytes a character). */
        went = enc(out, &k, limit > 3 * sizeof more ? limit - 3 * sizeof more : 0, what, wn);
        if (went < wn) {
            (void)start;
            enc(out, &k, limit, more, sizeof more - 1);
        }
    }
    free(hidden);
    return k;
}

const char *gdl_report_url(const char *setting)
{
    const char *e = getenv("GDL_REPORT_URL");

    /* Empty means the default: gdl.ini's [report] url is empty until set. */
    if (e && *e)
        return e;
    if (setting && *setting)
        return setting;
    return GDL_REPORT_DEFAULT_URL;
}

/* ---- the crash prompt ---- */

int gdl_report_crash_pending(const char *dir, char *key, size_t n)
{
    Found best[1];
    int have = 0;
    char path[1200], seen[200] = "";
    struct stat st;
    FILE *f;

    key[0] = 0;
    newest(dir, "crash-", best, 1, &have);
    snprintf(path, sizeof path, "%s/fatal.txt", dir);
    if (stat(path, &st) == 0)
        consider(best, 1, &have, dir, "fatal.txt", st.st_mtime);
    if (!have || time(NULL) - best[0].t > 3 * 24 * 3600)
        return 0;
    snprintf(key, n, "%s %lld", best[0].name, (long long)best[0].t);
    snprintf(path, sizeof path, "%s/report-seen.txt", dir);
    if ((f = fopen(path, "r")) != NULL) {
        if (!fgets(seen, sizeof seen, f))
            seen[0] = 0;
        fclose(f);
        seen[strcspn(seen, "\r\n")] = 0;
    }
    return strcmp(seen, key) != 0;
}

void gdl_report_crash_seen(const char *dir, const char *key)
{
    char path[1200];
    FILE *f;

    snprintf(path, sizeof path, "%s/report-seen.txt", dir);
    if ((f = fopen(path, "w")) != NULL) {
        fprintf(f, "%s\n", key);
        fclose(f);
    }
}
