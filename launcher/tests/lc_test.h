/* What the launcher's unit tests share: CHECK, a scratch folder of the
 * test's own, files in it, and the words a page drew. Everything a test
 * makes is under argv[1], a folder in the build that launcher/CMakeLists.txt
 * gives each one, so no test reads or writes the player's own user folder. */
#ifndef LC_TEST_H
#define LC_TEST_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#define LT_PATH 1200

static int lt_failures;
static char lt_root[LT_PATH]; /* the scratch folder, no slash at its end */

/* ---- checks ---- */

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            lt_failures++;                                                           \
        }                                                                            \
    } while (0)

#define CHECK_INT(got, want)                                                                                     \
    do {                                                                                                         \
        long long lt_a = (long long)(got), lt_b = (long long)(want);                                             \
        if (lt_a != lt_b) {                                                                                      \
            fprintf(stderr, "%s:%d: CHECK failed: %s is %lld, not %s (%lld)\n", __FILE__, __LINE__, #got, lt_a, \
                    #want, lt_b);                                                                                \
            lt_failures++;                                                                                       \
        }                                                                                                        \
    } while (0)

#define CHECK_STR(got, want)                                                                                     \
    do {                                                                                                         \
        const char *lt_a = (got), *lt_b = (want);                                                                \
        if (!lt_a || !lt_b || strcmp(lt_a, lt_b) != 0) {                                                         \
            fprintf(stderr, "%s:%d: CHECK failed: %s is \"%s\", not \"%s\"\n", __FILE__, __LINE__, #got,         \
                    lt_a ? lt_a : "(null)", lt_b ? lt_b : "(null)");                                             \
            lt_failures++;                                                                                       \
        }                                                                                                        \
    } while (0)

/* part is somewhere in text. */
#define CHECK_HAS(text, part)                                                                                    \
    do {                                                                                                         \
        const char *lt_a = (text), *lt_b = (part);                                                               \
        if (!lt_a || !strstr(lt_a, lt_b)) {                                                                      \
            fprintf(stderr, "%s:%d: CHECK failed: \"%s\" isn't in \"%s\"\n", __FILE__, __LINE__, lt_b,           \
                    lt_a ? lt_a : "(null)");                                                                     \
            lt_failures++;                                                                                       \
        }                                                                                                        \
    } while (0)

/* ---- files ---- */

/* value NULL takes the variable away. */
static inline void lt_setenv(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

static inline int lt_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* The folder and every one above it. */
static inline void lt_mkdirs(const char *path)
{
    char p[LT_PATH];
    char *s;

    snprintf(p, sizeof p, "%s", path);
    for (s = p + 1;; s++) {
        char c = *s;
        if (c != 0 && c != '/' && c != '\\')
            continue;
        *s = 0;
#ifdef _WIN32
        _mkdir(p);
#else
        mkdir(p, 0755);
#endif
        if (!c)
            break;
        *s = c;
    }
}

/* A file or a whole folder. */
static inline void lt_remove(const char *path)
{
    char p[LT_PATH];
#ifdef _WIN32
    struct _finddata_t e;
    intptr_t h;

    snprintf(p, sizeof p, "%s/*", path);
    if ((h = _findfirst(p, &e)) != -1) {
        do {
            if (strcmp(e.name, ".") && strcmp(e.name, "..")) {
                snprintf(p, sizeof p, "%s/%s", path, e.name);
                lt_remove(p);
            }
        } while (_findnext(h, &e) == 0);
        _findclose(h);
    }
    _chmod(path, _S_IREAD | _S_IWRITE);
    if (remove(path) != 0)
        _rmdir(path);
#else
    struct stat st;
    struct dirent *e;
    DIR *d;

    if (lstat(path, &st) == 0 && S_ISDIR(st.st_mode) && (d = opendir(path)) != NULL) {
        while ((e = readdir(d)) != NULL)
            if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) {
                snprintf(p, sizeof p, "%s/%s", path, e->d_name);
                lt_remove(p);
            }
        closedir(d);
        rmdir(path);
    } else {
        unlink(path);
    }
#endif
}

/* lt_root/name; good until 8 more calls. */
static inline const char *lt_path(const char *name)
{
    static char ring[8][LT_PATH];
    static int at;

    at = (at + 1) % 8;
    snprintf(ring[at], sizeof ring[at], "%.800s/%.390s", lt_root, name);
    return ring[at];
}

/* n bytes into path, its folder made first. */
static inline void lt_write_bytes(const char *path, const void *data, size_t n)
{
    char dir[LT_PATH];
    size_t k;
    FILE *f;

    snprintf(dir, sizeof dir, "%s", path);
    for (k = strlen(dir); k > 0 && dir[k] != '/' && dir[k] != '\\'; k--)
        ;
    dir[k] = 0;
    if (k)
        lt_mkdirs(dir);
    f = fopen(path, "wb");
    if (!f || (n && fwrite(data, 1, n, f) != n)) {
        fprintf(stderr, "CHECK failed: the test can't write %s\n", path);
        exit(1);
    }
    fclose(f);
}

static inline void lt_write(const char *path, const char *text)
{
    lt_write_bytes(path, text, strlen(text));
}

/* The file's bytes, NUL-terminated, or "" (*n 0) when there is none; good
 * until 4 more calls, up to 256 KB. */
static inline const char *lt_read_bytes(const char *path, size_t *n)
{
    static char ring[4][256 * 1024];
    static int at;
    FILE *f = fopen(path, "rb");
    size_t got = 0;

    at = (at + 1) % 4;
    if (f) {
        got = fread(ring[at], 1, sizeof ring[at] - 1, f);
        fclose(f);
    }
    ring[at][got] = 0;
    if (n)
        *n = got;
    return ring[at];
}

static inline const char *lt_read(const char *path)
{
    return lt_read_bytes(path, NULL);
}

/* ---- a test's start and end ---- */

/* A fresh, empty folder at argv[1]/run (argv[1] missing: ./<name>-scratch). */
static inline void lt_begin(int argc, char **argv, const char *name)
{
    char *p;

    if (argc > 1)
        snprintf(lt_root, sizeof lt_root, "%.700s/run", argv[1]);
    else
        snprintf(lt_root, sizeof lt_root, "%s-scratch/run", name);
    for (p = lt_root; *p; p++)
        if (*p == '\\')
            *p = '/';
    lt_remove(lt_root);
    lt_mkdirs(lt_root);
    if (!lt_exists(lt_root)) {
        fprintf(stderr, "CHECK failed: the test can't make %s\n", lt_root);
        exit(1);
    }
}

/* Clears the folder and says how it went; main returns it. */
static inline int lt_end(const char *name)
{
    lt_remove(lt_root);
    if (lt_failures) {
        fprintf(stderr, "%s: %d check(s) failed\n", name, lt_failures);
        return 1;
    }
    printf("%s: ok\n", name);
    return 0;
}

/* ---- the words on a page (GDL_UI_TEXTLOG, ui_font.h) ---- */

static char lt_log[LT_PATH];
static long lt_log_from;

/* Before the first page is drawn. The log is beside lt_root, not in it:
 * ui_font.c keeps it open until the program ends. */
static inline void lt_words_init(void)
{
    snprintf(lt_log, sizeof lt_log, "%.800s-words.txt", lt_root);
    remove(lt_log); /* an earlier run's, or the first page's words start past the new one's end */
    lt_setenv("GDL_UI_TEXTLOG", lt_log);
}

/* Words drawn from here on count. */
static inline void lt_words_mark(void)
{
    FILE *f = fopen(lt_log, "rb");

    lt_log_from = 0;
    if (f) {
        fseek(f, 0, SEEK_END);
        lt_log_from = ftell(f);
        fclose(f);
    }
}

/* Every string drawn since the mark, one space between two, so a wrapped
 * sentence reads as one. Good until the next call. */
static inline const char *lt_words(void)
{
    static char raw[128 * 1024], out[128 * 1024];
    FILE *f = fopen(lt_log, "rb");
    size_t n = 0, k = 0;
    char *line, *next;

    if (f) {
        fseek(f, lt_log_from, SEEK_SET);
        n = fread(raw, 1, sizeof raw - 1, f);
        fclose(f);
    }
    raw[n] = 0;
    for (line = raw; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next)
            *next++ = 0;
        if (strncmp(line, "text ", 5) == 0)
            line += 5;
        else if (strncmp(line, "page ", 5) == 0)
            continue;
        k += (size_t)snprintf(out + k, sizeof out - k, "%s%s", k ? " " : "", line);
        if (k >= sizeof out)
            break;
    }
    out[k < sizeof out ? k : sizeof out - 1] = 0;
    return out;
}

#endif
