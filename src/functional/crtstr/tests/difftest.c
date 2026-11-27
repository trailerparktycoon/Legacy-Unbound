/* Differential test: each original routine in gdlboot.exe against its
 * functional C, with the same inputs (boot path, 32-bit Windows only).
 *
 * GDL_FCTEST=1 runs it on the game thread after the C runtime's
 * initialisers and before main, with the GDL_FUNCTIONAL_C=OFF build, where
 * the originals are still in the image. It compares return values, every
 * byte the routines may write, and for qsort and bsearch the order of the
 * comparator calls. Inputs come from a fixed-seed generator, so a failure
 * repeats. Prints one line per function and returns the number that
 * failed.
 */
#include <ctype.h>
#include <math.h>
#include <search.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../xcrt.h"

typedef void *(*Lookup)(const char *name);

void gdl_xcrt_bind_xbox(void);
void gdl__ftol2(void);
void gdl__aulldiv(void);

static uint32_t rng = 0x2545F491u;
static uint32_t rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}
static uint32_t below(uint32_t n) { return n ? rnd() % n : 0; }

static int fails;
static const char *cur;
static uint32_t cur_fails, cur_cases;

static void begin(const char *name) { cur = name; cur_fails = cur_cases = 0; }
static void check(int ok, uint32_t iter)
{
    cur_cases++;
    if (!ok && cur_fails++ < 3)
        fprintf(stderr, "fctest: %s differs at case %u\n", cur, iter);
}
static void end(void)
{
    fprintf(stderr, "fctest: %-10s %s (%u cases)\n", cur, cur_fails ? "FAIL" : "pass", cur_cases);
    fails += cur_fails != 0;
}

/* A string of 0..maxlen bytes: mostly a small alphabet, so searches and
 * compares find things, with any byte 1..255 mixed in. */
static void rand_str(char *p, uint32_t maxlen)
{
    static const char alpha[] = "aAbBzZ09._/\\";
    uint32_t n = below(maxlen + 1), i;
    for (i = 0; i < n; i++)
        p[i] = below(4) ? alpha[below(sizeof alpha - 1)] : (char)(1 + below(255));
    p[n] = 0;
}

static void garbage(char *p, uint32_t n)
{
    while (n--)
        *p++ = (char)rnd();
}

#define BUF 160
#define ITERS 20000

typedef char *(*StrN)(char *, const char *, uint32_t);
typedef int (*CmpN)(const char *, const char *, uint32_t);
typedef char *(*Chr)(const char *, int);
typedef char *(*Str2)(const char *, const char *);
typedef void *(*Mem)(const void *, int, uint32_t);
typedef int (*Cmp2)(const char *, const char *);
typedef int (*Ctype)(int);
typedef xcrt_wchar *(*WcsN)(xcrt_wchar *, const xcrt_wchar *, uint32_t);
typedef xcrt_wchar *(*Wcs2)(const xcrt_wchar *, const xcrt_wchar *);
typedef uint32_t (*WcsLen)(const xcrt_wchar *);
typedef int (*WcsCmp)(const xcrt_wchar *, const xcrt_wchar *);
typedef void *(*Bsearch)(const void *, const void *, uint32_t, uint32_t, xcrt_cmp);
typedef void (*Qsort)(void *, uint32_t, uint32_t, xcrt_cmp);
typedef uint64_t (__stdcall *Aulldiv)(uint64_t, uint64_t);

/* Offset of a result in its buffer, or -1 for NULL, so two buffers'
 * results compare. */
static long off(const void *r, const void *base)
{
    return r ? (long)((const char *)r - (const char *)base) : -1;
}

static void test_strn(const char *name, StrN orig, StrN fc, int cat)
{
    static char src[BUF], a[BUF], b[BUF];
    uint32_t i;
    begin(name);
    for (i = 0; i < ITERS; i++) {
        uint32_t so = below(4), d = below(4), n = below(60);
        garbage(src, BUF);
        rand_str(src + so, 50);
        garbage(a, BUF);
        if (cat)
            rand_str(a + d, 40);
        memcpy(b, a, BUF);
        check(off(orig(a + d, src + so, n), a) == off(fc(b + d, src + so, n), b)
              && memcmp(a, b, BUF) == 0, i);
    }
    end();
}

static void mutate(char *b, const char *a)
{
    size_t n = strlen(a);
    strcpy(b, a);
    if (n && below(2)) {
        size_t k = below((uint32_t)n);
        switch (below(4)) {
        case 0: b[k] ^= 0x20; break;                    /* case */
        case 1: b[k] = (char)rnd(); break;
        case 2: b[k] = 0; break;
        default: b[k] = (char)(0x80 | rnd()); break;    /* high bytes compare unsigned */
        }
    } else if (below(2)) {
        rand_str(b, 30);
    }
}

static void test_strncmp(CmpN orig, CmpN fc)
{
    static char a[BUF], b[BUF];
    uint32_t i;
    begin("strncmp");
    for (i = 0; i < ITERS; i++) {
        uint32_t n = below(50);
        rand_str(a, 40);
        mutate(b, a);
        check(orig(a, b, n) == fc(a, b, n), i);
    }
    end();
}

static void test_chr(const char *name, Chr orig, Chr fc)
{
    static char s[BUF];
    uint32_t i;
    begin(name);
    for (i = 0; i < ITERS; i++) {
        uint32_t o = below(4);
        int c;
        size_t n;
        garbage(s, BUF);
        rand_str(s + o, 60);
        n = strlen(s + o);
        switch (below(5)) {
        case 0: c = 0; break;
        case 1: c = n ? (uint8_t)s[o + below((uint32_t)n)] : 'a'; break;
        case 2: c = (int)rnd(); break;                  /* only the low byte counts */
        case 3: c = 0x100 + 'a'; break;
        default: c = 'a' + (int)below(3); break;
        }
        check(off(orig(s + o, c), s) == off(fc(s + o, c), s), i);
    }
    end();
}

static void test_strstr(Str2 orig, Str2 fc)
{
    static char h[BUF], nd[16];
    uint32_t i;
    begin("strstr");
    for (i = 0; i < ITERS; i++) {
        uint32_t o = below(4);
        size_t n;
        garbage(h, BUF);
        rand_str(h + o, 60);
        n = strlen(h + o);
        if (n && below(2)) {
            uint32_t at = below((uint32_t)n), len = below(6);
            if (at + len > n)
                len = (uint32_t)n - at;
            memcpy(nd, h + o + at, len);
            nd[len] = 0;
            if (len && below(3) == 0)
                nd[below(len)] ^= 1;
        } else {
            rand_str(nd, 4);
        }
        check(off(orig(h + o, nd), h) == off(fc(h + o, nd), h), i);
    }
    end();
}

static void test_memchr(Mem orig, Mem fc)
{
    static char s[BUF];
    uint32_t i;
    begin("memchr");
    for (i = 0; i < ITERS; i++) {
        uint32_t o = below(4), n = below(BUF - 8);
        int c = below(3) ? (int)below(4) : (int)rnd();
        uint32_t k;
        for (k = 0; k < BUF; k++)
            s[k] = (char)below(below(2) ? 4 : 256);
        check(off(orig(s + o, c, n), s) == off(fc(s + o, c, n), s), i);
    }
    end();
}

static void test_stricmp(Cmp2 orig, Cmp2 fc)
{
    static char a[BUF], b[BUF];
    uint32_t *handle = (uint32_t *)(uintptr_t)0x001A82ACu;
    uint32_t saved = *handle, pass;
    begin("stricmp");
    /* Both of the original's paths: the C locale's ASCII fold, then the
     * _tolower one (any non-zero handle). */
    for (pass = 0; pass < 2; pass++) {
        uint32_t i;
        *handle = pass ? 1 : saved;
        for (i = 0; i < ITERS; i++) {
            rand_str(a, 30);
            mutate(b, a);
            check(orig(a, b) == fc(a, b), i + pass * ITERS);
        }
    }
    *handle = saved;
    end();
}

static void test_ctype(const char *name, Ctype orig, Ctype fc)
{
    int32_t *mb = (int32_t *)(uintptr_t)0x0013222Cu;
    int32_t saved = *mb;
    int pass, c;
    begin(name);
    /* Every byte and EOF, through the table and through _isctype. */
    for (pass = 0; pass < 2; pass++) {
        *mb = pass ? 2 : saved;
        for (c = -1; c < 256; c++)
            check(orig(c) == fc(c), (uint32_t)(c + 1 + pass * 257));
    }
    *mb = saved;
    end();
}

static void rand_wcs(xcrt_wchar *p, uint32_t maxlen)
{
    uint32_t n = below(maxlen + 1), i;
    for (i = 0; i < n; i++)
        p[i] = (xcrt_wchar)(below(4) ? 'a' + below(3) : 1 + below(0xFFFF));
    p[n] = 0;
}

static void test_wcs(WcsN o_ncpy, Wcs2 o_str, WcsLen o_len, WcsCmp o_cmp,
                     WcsN f_ncpy, Wcs2 f_str, WcsLen f_len, WcsCmp f_cmp)
{
    static xcrt_wchar a[BUF], b[BUF], s[BUF], nd[8];
    uint32_t i;

    begin("wcsncpy");
    for (i = 0; i < ITERS; i++) {
        uint32_t d = below(3), n = below(60), k;
        for (k = 0; k < BUF; k++)
            a[k] = (xcrt_wchar)rnd();
        memcpy(b, a, sizeof a);
        rand_wcs(s, 50);
        check(off(o_ncpy(a + d, s, n), a) == off(f_ncpy(b + d, s, n), b)
              && memcmp(a, b, sizeof a) == 0, i);
    }
    end();

    begin("wcsstr");
    for (i = 0; i < ITERS; i++) {
        uint32_t n, len;
        rand_wcs(s, 60);
        n = xcrt_wcslen(s);
        len = below(5);
        if (n && below(2)) {
            uint32_t at = below(n);
            if (at + len > n)
                len = n - at;
            memcpy(nd, s + at, len * sizeof *nd);
            nd[len] = 0;
        } else {
            rand_wcs(nd, 3);
        }
        check(off(o_str(s, nd), s) == off(f_str(s, nd), s), i);
    }
    end();

    begin("wcslen");
    for (i = 0; i < ITERS; i++) {
        rand_wcs(s + below(2), 100);
        check(o_len(s) == f_len(s), i);
    }
    end();

    begin("wcscmp");
    for (i = 0; i < ITERS; i++) {
        uint32_t n;
        rand_wcs(a, 30);
        n = xcrt_wcslen(a);
        memcpy(b, a, (n + 1) * sizeof *a);
        if (n && below(2))
            b[below(n)] = (xcrt_wchar)(below(2) ? 0x8000 | rnd() : 0);
        else if (below(2))
            rand_wcs(b, 30);
        check(o_cmp(a, b) == f_cmp(a, b), i);
    }
    end();
}

/* Comparator for qsort and bsearch: orders on the first int only, so
 * elements with equal keys and different payloads show where each ended
 * up. Every call is logged as the two element indices. */
static const char *cmp_base;
static uint32_t cmp_width, cmp_n, cmp_log[8192];
static int __cdecl cmp_key(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    if (cmp_n < 8192 - 1) {
        cmp_log[cmp_n++] = (uint32_t)(((const char *)a - cmp_base) / cmp_width);
        cmp_log[cmp_n++] = (uint32_t)(((const char *)b - cmp_base) / cmp_width);
    }
    return x < y ? -1 : x > y;
}

static void test_sort(Bsearch o_bs, Qsort o_qs, Bsearch f_bs, Qsort f_qs)
{
    static char a[200 * 12], b[200 * 12];
    static uint32_t log_a[8192];
    static const uint32_t widths[] = {4, 8, 12};
    uint32_t i, na;

    begin("qsort");
    for (i = 0; i < ITERS / 4; i++) {
        uint32_t w = widths[below(3)], n = below(below(4) ? 20 : 200), k;
        uint32_t keys = 1 + below(below(2) ? 4 : 1000);
        for (k = 0; k < n * w; k++)
            a[k] = (char)rnd();
        for (k = 0; k < n; k++)
            *(int *)(a + k * w) = (int)below(keys) - (int)(keys / 2);
        memcpy(b, a, n * w);
        cmp_width = w;
        cmp_base = a;
        cmp_n = 0;
        o_qs(a, n, w, cmp_key);
        na = cmp_n;
        memcpy(log_a, cmp_log, na * sizeof *cmp_log);
        cmp_base = b;
        cmp_n = 0;
        f_qs(b, n, w, cmp_key);
        check(memcmp(a, b, n * w) == 0 && na == cmp_n
              && memcmp(log_a, cmp_log, na * sizeof *cmp_log) == 0, i);
    }
    end();

    /* test_xcrt.c's known answer: keys (k * 7) % 4, payload k. */
    {
        int pairs[24][2], k;
        for (k = 0; k < 24; k++) {
            pairs[k][0] = (k * 7) % 4;
            pairs[k][1] = k;
        }
        cmp_width = sizeof pairs[0];
        cmp_base = (const char *)pairs;
        o_qs(pairs, 24, sizeof pairs[0], cmp_key);
        fprintf(stderr, "fctest: original qsort payload order");
        for (k = 0; k < 24; k++)
            fprintf(stderr, " %d", pairs[k][1]);
        fputc('\n', stderr);
    }

    begin("bsearch");
    for (i = 0; i < ITERS; i++) {
        uint32_t w = widths[below(3)], n = below(40), k;
        int key[3], v = -5;
        void *ra, *rb;
        for (k = 0; k < n; k++) {
            v += (int)below(3);                 /* sorted, with runs of equal keys */
            *(int *)(a + k * w) = v;
        }
        key[0] = (int)below(n * 2 + 10) - 6;
        key[1] = key[2] = 0;
        cmp_width = w;
        cmp_base = a;
        cmp_n = 0;
        ra = o_bs(key, a, n, w, cmp_key);
        na = cmp_n;
        memcpy(log_a, cmp_log, na * sizeof *cmp_log);
        cmp_n = 0;
        rb = f_bs(key, a, n, w, cmp_key);
        /* The key isn't in the array, so its logged "index" is the same
         * garbage in both runs. */
        check(ra == rb && na == cmp_n && memcmp(log_a, cmp_log, na * sizeof *cmp_log) == 0, i);
    }
    end();
}

/* Calls an __ftol2-style routine: the value in ST(0), the result in edx:eax. */
static __declspec(naked) int64_t __cdecl call_ftol2(void (*fn)(void), double x)
{
    __asm {
        fld qword ptr [esp + 8]
        call dword ptr [esp + 4]
        ret
    }
}

static unsigned fpu_top(void)
{
    unsigned short sw;
    __asm fnstsw sw
    return (sw >> 11) & 7;
}

static double rand_double(void)
{
    static const double special[] = {
        0.0, -0.0, 0.5, -0.5, 0.49999999999999994, 1.5, -1.5, 2.5, -2.5,
        2147483647.0, 2147483647.5, 2147483648.0, -2147483648.0, -2147483648.5,
        -2147483649.0, 4294967295.0, 4294967296.5, 9007199254740993.0,
        9223372036854774784.0, 9223372036854775808.0, -9223372036854775808.0,
        -9223372036854777856.0, 1e300, -1e300, 1e-300, -1e-300,
    };
    union { uint64_t u; double d; } v;
    switch (below(6)) {
    case 0:
        return special[below(sizeof special / sizeof special[0])];
    case 1:
        v.u = ((uint64_t)rnd() << 32) | rnd();          /* any bits: NaNs, infinities, denormals */
        return v.d;
    case 2:
        return (double)(float)((double)(int32_t)rnd() / 256.0);  /* game-like floats */
    case 3:
        return ldexp((double)(int32_t)rnd(), (int)below(64) - 20);
    default:
        return ((double)(int32_t)rnd() + (double)rnd() / 4294967296.0) * (below(2) ? 1.0 : 65536.0);
    }
}

static void test_intcvt(void (*o_ftol2)(void), Aulldiv o_div, int64_t (*f_ftol)(double),
                        uint64_t (*f_div)(uint64_t, uint64_t), int thunks)
{
    uint32_t i;
    unsigned top = fpu_top();
    begin("ftol2");
    for (i = 0; i < ITERS * 5; i++) {
        double x = rand_double();
        int64_t r = call_ftol2(o_ftol2, x);
        check(r == f_ftol(x) && (!thunks || r == call_ftol2(gdl__ftol2, x)), i);
    }
    /* The thunk pops ST(0) like the original. */
    check(fpu_top() == top, i);
    end();

    begin("aulldiv");
    for (i = 0; i < ITERS * 5; i++) {
        uint64_t a = ((uint64_t)rnd() << 32) | rnd(), b;
        switch (below(4)) {
        case 0: b = 1 + below(0xFFFFFFFFu); break;
        case 1: b = ((uint64_t)(1 + below(0xFFFF)) << 32) | rnd(); break;
        case 2: b = (((uint64_t)rnd() << 32) | rnd()) >> below(64); break;
        default: b = a >> below(8); a >>= below(40); break;
        }
        if (b == 0)
            b = 1;
        check(o_div(a, b) == f_div(a, b) && (!thunks || o_div(a, b) == ((Aulldiv)(void *)gdl__aulldiv)(a, b)), i);
    }
    end();
}

/* The routines under test, in names[] order below. */
typedef struct Suite {
    StrN strncat_, strncpy_;
    CmpN strncmp_;
    Chr strchr_, strrchr_;
    Str2 strstr_;
    Mem memchr_;
    Cmp2 stricmp_;
    Ctype toupper_, tolower_;
    WcsN wcsncpy_;
    Wcs2 wcsstr_;
    WcsLen wcslen_;
    WcsCmp wcscmp_;
    Bsearch bsearch_;
    Qsort qsort_;
    int64_t (*ftol_)(double);
    uint64_t (*div_)(uint64_t, uint64_t);
} Suite;

static const Suite functional = {
    xcrt_strncat, xcrt_strncpy, xcrt_strncmp, xcrt_strchr, xcrt_strrchr, xcrt_strstr,
    xcrt_memchr, xcrt_stricmp, xcrt_toupper, xcrt_tolower, xcrt_wcsncpy, xcrt_wcsstr,
    xcrt_wcslen, xcrt_wcscmp, xcrt_bsearch, xcrt_qsort, xcrt_ftol2, xcrt_aulldiv,
};

/* The host's C runtime (the UCRT here), for comparison only: where it
 * differs from the Xbox's, a port that calls the host's library instead
 * would behave differently. */
static char *h_strncat(char *d, const char *s, uint32_t n) { return strncat(d, s, n); }
static char *h_strncpy(char *d, const char *s, uint32_t n) { return strncpy(d, s, n); }
static int h_strncmp(const char *a, const char *b, uint32_t n) { return strncmp(a, b, n); }
static char *h_strchr(const char *s, int c) { return strchr(s, c); }
static char *h_strrchr(const char *s, int c) { return strrchr(s, c); }
static char *h_strstr(const char *h, const char *n) { return strstr(h, n); }
static void *h_memchr(const void *s, int c, uint32_t n) { return memchr(s, c, n); }
static int h_stricmp(const char *a, const char *b) { return _stricmp(a, b); }
static int h_toupper(int c) { return toupper(c); }
static int h_tolower(int c) { return tolower(c); }
static xcrt_wchar *h_wcsncpy(xcrt_wchar *d, const xcrt_wchar *s, uint32_t n) { return (xcrt_wchar *)wcsncpy((wchar_t *)d, (const wchar_t *)s, n); }
static xcrt_wchar *h_wcsstr(const xcrt_wchar *h, const xcrt_wchar *n) { return (xcrt_wchar *)wcsstr((const wchar_t *)h, (const wchar_t *)n); }
static uint32_t h_wcslen(const xcrt_wchar *s) { return (uint32_t)wcslen((const wchar_t *)s); }
static int h_wcscmp(const xcrt_wchar *a, const xcrt_wchar *b) { return wcscmp((const wchar_t *)a, (const wchar_t *)b); }
static void *h_bsearch(const void *k, const void *b, uint32_t n, uint32_t w, xcrt_cmp c) { return bsearch(k, b, n, w, c); }
static void h_qsort(void *b, uint32_t n, uint32_t w, xcrt_cmp c) { qsort(b, n, w, c); }
static int64_t h_ftol(double x) { return (int64_t)x; }
static uint64_t h_div(uint64_t a, uint64_t b) { return a / b; }

static const Suite host = {
    h_strncat, h_strncpy, h_strncmp, h_strchr, h_strrchr, h_strstr, h_memchr, h_stricmp,
    h_toupper, h_tolower, h_wcsncpy, h_wcsstr, h_wcslen, h_wcscmp, h_bsearch, h_qsort,
    h_ftol, h_div,
};

static void run(void *const *fn, const Suite *t, int thunks)
{
    rng = 0x2545F491u;                  /* the same inputs for every suite */
    test_strn("strncat", (StrN)fn[0], t->strncat_, 1);
    test_strn("strncpy", (StrN)fn[1], t->strncpy_, 0);
    test_strncmp((CmpN)fn[2], t->strncmp_);
    test_chr("strchr", (Chr)fn[3], t->strchr_);
    test_chr("strrchr", (Chr)fn[4], t->strrchr_);
    test_strstr((Str2)fn[5], t->strstr_);
    test_memchr((Mem)fn[6], t->memchr_);
    test_stricmp((Cmp2)fn[7], t->stricmp_);
    test_ctype("toupper", (Ctype)fn[8], t->toupper_);
    test_ctype("tolower", (Ctype)fn[9], t->tolower_);
    test_wcs((WcsN)fn[10], (Wcs2)fn[11], (WcsLen)fn[12], (WcsCmp)fn[13],
             t->wcsncpy_, t->wcsstr_, t->wcslen_, t->wcscmp_);
    test_sort((Bsearch)fn[14], (Qsort)fn[15], t->bsearch_, t->qsort_);
    test_intcvt((void (*)(void))fn[16], (Aulldiv)fn[17], t->ftol_, t->div_, thunks);
}

/* lookup gives each original's address in gdlboot.exe (gdl.syms names). */
int gdl_xcrt_difftest(Lookup lookup)
{
    static const char *const names[] = {
        "_strncat", "_strncpy", "_strncmp", "_strchr", "_strrchr", "_strstr", "_memchr",
        "_stricmp", "_toupper", "_tolower", "_wcsncpy", "_wcsstr", "_wcslen", "_wcscmp",
        "_bsearch", "_qsort", "__ftol2", "__aulldiv",
    };
    void *fn[sizeof names / sizeof names[0]];
    size_t k;
    for (k = 0; k < sizeof names / sizeof names[0]; k++) {
        const uint8_t *p = (const uint8_t *)lookup(names[k]);
        if (!p) {
            fprintf(stderr, "fctest: no %s in gdl.syms\n", names[k]);
            return 1;
        }
        if (p[0] == 0xFF && p[1] == 0x25) {
            /* A cut function's filler: the original isn't in this image. */
            fprintf(stderr, "fctest: %s is cut (GDL_FUNCTIONAL_C=ON); run the OFF build\n", names[k]);
            return 1;
        }
        fn[k] = (void *)p;
    }
    gdl_xcrt_bind_xbox();
    if (getenv("GDL_FCTEST_HOST") && atoi(getenv("GDL_FCTEST_HOST"))) {
        int differ;
        fprintf(stderr, "fctest: the host C runtime against the originals (information only)\n");
        run(fn, &host, 0);
        differ = fails;
        fails = 0;
        fprintf(stderr, "fctest: host differs in %d of %u functions\n", differ,
                (unsigned)(sizeof names / sizeof names[0]));
    }
    fprintf(stderr, "fctest: the functional C against the originals\n");
    run(fn, &functional, 1);
    fprintf(stderr, "fctest: %s, %d of %u functions differ\n", fails ? "FAIL" : "PASS", fails,
            (unsigned)(sizeof names / sizeof names[0]));
    return fails;
}
