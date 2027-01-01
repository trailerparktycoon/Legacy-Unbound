/* A made-up game for canon.c's test and fuzzer (test_canon.c,
 * tools/scripts/netfuzz/fuzz_canon.c): canon.c whole, so its static parts can
 * be reached, over two consoles in one process. Each console has its own
 * globals, pool (AllocHiMem's part at the top), host blocks and Xbox shadow,
 * and a symbol table and string literals that differ from the other's as
 * two builds' do: one lacks a static, one has a flag at another size, and
 * nothing sits at the same address. No game files.
 *
 *   world_start(w)     console w's memory and table, once
 *   world_use(w)       canon.c works on console w from here on
 *   world_fill(w, s)   its game from seed s: data and pointers of every kind
 *   world_check_copy   console `to` holds what a copy of the other leaves
 *
 * Without AddressSanitizer every block canon.c allocates, the pools, the
 * host blocks and the gaps between the globals have guard bytes that
 * world_guards() checks; with it, the guards are poisoned. */
#ifndef GDL_CANON_WORLD_H
#define GDL_CANON_WORLD_H

/* What canon.c includes, before the allocator's names are taken over. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <unistd.h>
#elif defined(__linux__)
#include <link.h>
#include <unistd.h>
#endif

#if defined(__SANITIZE_ADDRESS__)
#define WORLD_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define WORLD_ASAN 1
#endif
#endif
#ifdef WORLD_ASAN
#include <sanitizer/asan_interface.h>
#endif

/* ---- canon.c's allocations -------------------------------------------- */

#define WORLD_GUARD 65536u /* past each block */
#define WORLD_HEAD 16u
#define WORLD_GUARD_BYTE 0xC7
#define WORLD_MOST ((size_t)512 << 20) /* more than this at once fails */

static size_t world_biggest;     /* the largest block asked for since it was last zeroed */
static unsigned long world_nth;  /* blocks asked for since it was last zeroed */
static unsigned long world_fail; /* this one gets no memory, 0 for none */
static int world_damaged;        /* a block's guard was written over */

static int world_refuse(size_t n)
{
    if (n > world_biggest)
        world_biggest = n;
    world_nth++;
    return n > WORLD_MOST || (world_fail && world_nth == world_fail);
}

#ifdef WORLD_ASAN
static void *world_malloc(size_t n)
{
    return world_refuse(n) ? NULL : malloc(n);
}
static void *world_calloc(size_t c, size_t n)
{
    return world_refuse(c * n) ? NULL : calloc(c, n);
}
static void *world_realloc(void *p, size_t n)
{
    return world_refuse(n) ? NULL : realloc(p, n);
}
#ifdef WORLD_FREE_HOOK
static void WORLD_FREE_HOOK(void *p);
#endif
static void world_free(void *p)
{
#ifdef WORLD_FREE_HOOK
    WORLD_FREE_HOOK(p);
#endif
    free(p);
}
#else
static size_t world_len(const void *p)
{
    size_t n;
    memcpy(&n, (const unsigned char *)p - WORLD_HEAD, sizeof n);
    return n;
}
static void world_look(const void *p)
{
    const unsigned char *g = (const unsigned char *)p + world_len(p);
    for (size_t i = 0; i < WORLD_GUARD; i++)
        if (g[i] != WORLD_GUARD_BYTE) {
            world_damaged = 1;
            break;
        }
}
static void *world_malloc(size_t n)
{
    unsigned char *b = world_refuse(n) ? NULL : (unsigned char *)malloc(WORLD_HEAD + n + WORLD_GUARD);
    if (!b)
        return NULL;
    memcpy(b, &n, sizeof n);
    memset(b + WORLD_HEAD, 0xDD, n);
    memset(b + WORLD_HEAD + n, WORLD_GUARD_BYTE, WORLD_GUARD);
    return b + WORLD_HEAD;
}
static void *world_calloc(size_t c, size_t n)
{
    void *p = world_malloc(c * n);
    if (p)
        memset(p, 0, c * n);
    return p;
}
static void world_free(void *p)
{
    if (!p)
        return;
    world_look(p);
    free((unsigned char *)p - WORLD_HEAD);
}
static void *world_realloc(void *p, size_t n)
{
    void *q = world_malloc(n);
    if (q && p) {
        memcpy(q, p, world_len(p) < n ? world_len(p) : n);
        world_free(p);
    }
    return q;
}
#endif

#define malloc(n) world_malloc(n)
#define calloc(c, n) world_calloc(c, n)
#define realloc(p, n) world_realloc(p, n)
#define free(p) world_free(p)

/* The game's and the port's names canon.c uses. */
#include "gdl_netstate.h"
int *lbl_00B89168;
int lbl_00B891A0;
int MEM_BYTES;
unsigned int himem_alloced;
int lbl_00BCDF8C = 9;
int audQuePos[2]; /* the sounds waiting, which canon.c prints and a check empties */
uintptr_t gdl_watch_addr[16];
int gdl_watch_n;

#ifndef CANON_C /* another version of it, to compare */
#define CANON_C "../canon.c"
#endif
#include CANON_C

/* ---- The two consoles --------------------------------------------------- */

#define POOL_BYTES 0x10000 /* 16 pages */
#define ARENA_BYTES 0x8000
#define SHADOW_BYTES 0x800
#define LOCAL_BYTES 0x100
#define HOLE_AT 0x1230 /* a hole in the pool, as the music's buffer is */
#define HOLE_BYTES 0x90
#define TEXTS 3 /* string literals, the last only in the first build */
#define TEXTS_BYTES 256

typedef struct {
    const char *name;
    char cls;
    unsigned size[2]; /* on each console, 0 when its build lacks it */
} WorldSym;

static const WorldSym world_syms[] = {
    {"pointers", 'D', {512, 512}},
    {"odd", 'D', {13, 13}},
    {"big", 'B', {10000, 10000}}, /* over a page: sent by the chunk */
    {"flag", 'D', {4, 1}},        /* as Android's flags of a byte */
    {"word", 'D', {8, 8}},
    {"text", 'D', {64, 64}},      /* a word slot at +8 */
    {"only_0", 'B', {48, 0}},
    {"only_1", 'B', {0, 40}},
    {"lbl_00BDFBA0", 'B', {96, 96}},          /* the pool may point inside it */
    {"pb_global_attribute", 'B', {2048, 2048}}, /* has field holes */
    {"function_a", 'F', {32, 32}},
    {"function_b", 'F', {32, 32}},
    {"function_0", 'F', {32, 0}},
    {"table", 'R', {256, 256}},
    {"wider_0", 'R', {128, 64}},
    {"last", 'B', {24, 24}},
};
#define WORLD_SYMS ((int)(sizeof world_syms / sizeof world_syms[0]))
#define WORLD_HOSTS 2
static const size_t world_host_len[WORLD_HOSTS] = {424, 4104};
static const char *const world_text[TEXTS] = {"a string", "another string", "only one build's"};

typedef struct {
    unsigned char *at[sizeof world_syms / sizeof world_syms[0]]; /* NULL when lacked */
    unsigned char *pool, *host[WORLD_HOSTS], *shadow, *local;
    const char *text[TEXTS]; /* in world_ro, NULL when lacked */
    int *base; /* the pool globals' values while the other console is in use */
    int used, mem;
    unsigned int hi;
    Sym *gl, *fn, *ot;
    Sym **gl_addr, **fn_key, **ot_key;
    int ngl, nfn, notr;
} World;

static World world[2];
static int world_now = -1;
static uint64_t world_arena[2][ARENA_BYTES / 8];
static char world_ro[2][TEXTS_BYTES]; /* what canon.c takes for its program's read-only part */

/* A block with guards of its own (not one of canon.c's). */
static unsigned char *world_block(size_t n)
{
    unsigned char *b = (unsigned char *)(malloc)(WORLD_GUARD + n + WORLD_GUARD);
    if (!b)
        exit(2);
    memset(b, WORLD_GUARD_BYTE, WORLD_GUARD + n + WORLD_GUARD);
    memset(b + WORLD_GUARD, 0, n);
#ifdef WORLD_ASAN
    __asan_poison_memory_region(b, WORLD_GUARD);
    __asan_poison_memory_region(b + WORLD_GUARD + n, WORLD_GUARD);
#endif
    return b + WORLD_GUARD;
}

#ifndef WORLD_ASAN
static int world_block_ok(const unsigned char *p, size_t n)
{
    for (size_t i = 0; i < WORLD_GUARD; i++)
        if (p[-(ptrdiff_t)WORLD_GUARD + (ptrdiff_t)i] != WORLD_GUARD_BYTE || p[n + i] != WORLD_GUARD_BYTE)
            return 0;
    return 1;
}
#endif

/* Whether nothing was written outside the game's memory or canon.c's own
 * blocks (AddressSanitizer says so itself). */
static int world_guards(void)
{
#ifndef WORLD_ASAN
    for (int w = 0; w < 2; w++) {
        const unsigned char *a = (const unsigned char *)world_arena[w];
        size_t gap = 0;
        for (int i = 0; i < WORLD_SYMS; i++) /* the arena's bytes outside every symbol */
            if (world[w].at[i])
                gap += world_syms[i].size[w];
        for (size_t k = 0; k < ARENA_BYTES; k++)
            gap += a[k] == WORLD_GUARD_BYTE;
        for (int i = 0; i < WORLD_SYMS; i++)
            for (size_t k = 0; world[w].at[i] && k < world_syms[i].size[w]; k++)
                gap -= world[w].at[i][k] == WORLD_GUARD_BYTE;
        if (gap != ARENA_BYTES || !world_block_ok(world[w].pool, POOL_BYTES) ||
            !world_block_ok(world[w].shadow, SHADOW_BYTES) || !world_block_ok(world[w].local, LOCAL_BYTES))
            return 0;
        for (int i = 0; i < WORLD_HOSTS; i++)
            if (!world_block_ok(world[w].host[i], world_host_len[i]))
                return 0;
    }
#endif
    return !world_damaged;
}

static Sym *world_table(const Sym *s, int n)
{
    Sym *t = (Sym *)(malloc)(sizeof(Sym) * (size_t)(n + 1));
    if (!t)
        exit(2);
    memcpy(t, s, sizeof(Sym) * (size_t)n);
    return t;
}

static Sym **world_ptrs(Sym *s, int n, int (*cmp)(const void *, const void *))
{
    Sym **p = (Sym **)(malloc)(sizeof(Sym *) * (size_t)(n + 1));
    if (!p)
        exit(2);
    for (int i = 0; i < n; i++)
        p[i] = &s[i];
    qsort(p, (size_t)n, sizeof(Sym *), cmp);
    return p;
}

static Sym world_sym(const char *name, char cls, const void *at, size_t size)
{
    Sym s;
    const char *k = key_hashed(name);
    s.key = (char *)(malloc)(strlen(k) + 1);
    if (!s.key)
        exit(2);
    strcpy(s.key, k);
    s.addr = (uintptr_t)at;
    s.size = size;
    s.cls = cls;
    return s;
}

static void world_use(int w)
{
    World *o = world_now >= 0 ? &world[world_now] : NULL, *n = &world[w];
    if (w == world_now)
        return;
    if (o) {
        o->base = lbl_00B89168;
        o->used = lbl_00B891A0;
        o->mem = MEM_BYTES;
        o->hi = himem_alloced;
    }
    lbl_00B89168 = n->base;
    lbl_00B891A0 = n->used;
    MEM_BYTES = n->mem;
    himem_alloced = n->hi;
    gl = n->gl, ngl = n->ngl, gl_addr = n->gl_addr;
    fn = n->fn, nfn = n->nfn, fn_key = n->fn_key;
    ot = n->ot, notr = n->notr, ot_key = n->ot_key;
    table_state = 1;
    ro_lo[0] = (uintptr_t)world_ro[w], ro_hi[0] = ro_lo[0] + TEXTS_BYTES;
    nro = 1;
    ntext_holes = -1; /* found again: the other console's */
    world_now = w;
}

/* Console w's memory and table. The second has its symbols in the opposite
 * order, so no two builds' addresses go the same way. */
static void world_start(int w)
{
    World *n = &world[w];
    Sym g[WORLD_SYMS + 4], f[WORLD_SYMS], o[WORLD_SYMS];
    unsigned char *a = (unsigned char *)world_arena[w];
    size_t at = 64;

    memset(a, WORLD_GUARD_BYTE, ARENA_BYTES);
    for (int k = 0; k < WORLD_SYMS; k++) {
        int i = w ? WORLD_SYMS - 1 - k : k;
        const WorldSym *s = &world_syms[i];
        if (!s->size[w])
            continue;
        n->at[i] = a + at;
        at += ((s->size[w] + 15) & ~(size_t)15) + 32;
        memset(n->at[i], 0, s->size[w]);
        if (s->cls == 'F')
            f[n->nfn++] = world_sym(s->name, 'F', n->at[i], 0);
        else if (s->cls == 'R')
            o[n->notr++] = world_sym(s->name, 'R', n->at[i], s->size[w]);
        else
            g[n->ngl++] = world_sym(s->name, s->cls, n->at[i], s->size[w]);
    }
    if (at > ARENA_BYTES)
        exit(2);
    g[n->ngl++] = world_sym("lbl_00B89168", 'B', &lbl_00B89168, sizeof lbl_00B89168);
    g[n->ngl++] = world_sym("lbl_00B891A0", 'B', &lbl_00B891A0, sizeof lbl_00B891A0);
    g[n->ngl++] = world_sym("MEM_BYTES", 'D', &MEM_BYTES, sizeof MEM_BYTES);
    g[n->ngl++] = world_sym("himem_alloced", 'B', &himem_alloced, sizeof himem_alloced);
#ifdef WORLD_ASAN
    __asan_poison_memory_region(a, ARENA_BYTES);
    for (int i = 0; i < WORLD_SYMS; i++)
        if (n->at[i])
            __asan_unpoison_memory_region(n->at[i], world_syms[i].size[w]);
#endif
    qsort(g, (size_t)n->ngl, sizeof(Sym), by_key);
    qsort(f, (size_t)n->nfn, sizeof(Sym), by_addr);
    qsort(o, (size_t)n->notr, sizeof(Sym), by_addr);
    n->gl = world_table(g, n->ngl);
    n->fn = world_table(f, n->nfn);
    n->ot = world_table(o, n->notr);
    n->gl_addr = world_ptrs(n->gl, n->ngl, by_addr_p);
    n->fn_key = world_ptrs(n->fn, n->nfn, by_key_p);
    n->ot_key = world_ptrs(n->ot, n->notr, by_key_p);
    n->pool = world_block(POOL_BYTES);
    n->shadow = world_block(SHADOW_BYTES);
    n->local = world_block(LOCAL_BYTES);
    for (int i = 0; i < WORLD_HOSTS; i++)
        n->host[i] = world_block(world_host_len[i]);
    for (int i = 0; i < TEXTS - w; i++)
        n->text[i] = strcpy(world_ro[w] + (w ? 160 - 64 * i : 32 + 48 * i), world_text[i]);
    n->base = (int *)(void *)n->pool;
    n->mem = 0xE000;
    n->hi = POOL_BYTES - 0xE000;
    n->used = 0x9000;
}

static int world_find(const char *name)
{
    for (int i = 0; i < WORLD_SYMS; i++)
        if (!strcmp(world_syms[i].name, name))
            return i;
    exit(2);
}

/* ---- The port's side ---------------------------------------------------- */

/* As netstate.c's, over the console in use: each global a region of its
 * own, for the gaps between them. */
int gdl_netstate_regions(GdlNetRegion *r, int max)
{
    const World *n = &world[world_now];
    int k = 0;

    (void)max;
    for (int i = 0; i < WORLD_SYMS; i++)
        if (n->at[i] && (world_syms[i].cls == 'D' || world_syms[i].cls == 'B'))
            r[k++] = (GdlNetRegion){GDL_NET_REGION_DATA, n->at[i], world_syms[i].size[world_now]};
    r[k++] = (GdlNetRegion){GDL_NET_REGION_BSS, &lbl_00B89168, sizeof lbl_00B89168};
    r[k++] = (GdlNetRegion){GDL_NET_REGION_BSS, &lbl_00B891A0, sizeof lbl_00B891A0};
    r[k++] = (GdlNetRegion){GDL_NET_REGION_BSS, &MEM_BYTES, sizeof MEM_BYTES};
    r[k++] = (GdlNetRegion){GDL_NET_REGION_BSS, &himem_alloced, sizeof himem_alloced};
    if (lbl_00B89168) {
        size_t hw = (size_t)lbl_00B891A0;
        if (hw > (size_t)MEM_BYTES)
            hw = (size_t)MEM_BYTES;
        r[k++] = (GdlNetRegion){GDL_NET_REGION_POOL, lbl_00B89168, hw};
        if (himem_alloced)
            r[k++] = (GdlNetRegion){GDL_NET_REGION_POOL_HI, (char *)lbl_00B89168 + MEM_BYTES, himem_alloced};
    }
    for (int i = 0; i < WORLD_HOSTS; i++)
        r[k++] = (GdlNetRegion){GDL_NET_REGION_HOST, n->host[i], world_host_len[i]};
    return k;
}

static const void *world_hole; /* one more, of 4 bytes, when a case has it */

int gdl_netstate_hole_list(uintptr_t *a, size_t *n, int max)
{
    (void)max;
    a[0] = (uintptr_t)world[world_now].pool + HOLE_AT;
    n[0] = HOLE_BYTES;
    a[1] = (uintptr_t)world_hole;
    n[1] = 4;
    return world_hole ? 2 : 1;
}

void gdl_netstate_mask(unsigned char *buf, uintptr_t at, size_t len)
{
    uintptr_t a[2], end;
    size_t n[2];
    for (int i = gdl_netstate_hole_list(a, n, 2) - 1; i >= 0; i--) {
        end = a[i] + n[i] < at + len ? a[i] + n[i] : at + len;
        if (a[i] < at)
            a[i] = at;
        if (a[i] < end)
            memset(buf + (a[i] - at), 0, end - a[i]);
    }
}

void gdl_netstate_put_at(void *dst, const void *src, size_t len, const uintptr_t *ha, const size_t *hn, int nh)
{
    for (size_t k = 0; k < len; k++) {
        uintptr_t a = (uintptr_t)dst + k;
        int in = 0;
        for (int i = 0; i < nh; i++)
            in |= a >= ha[i] && a < ha[i] + hn[i];
        if (!in)
            ((unsigned char *)dst)[k] = ((const unsigned char *)src)[k];
    }
}

void gdl_netstate_keep(int put)
{
    (void)put;
}

void gdl_datafill_shadow(const unsigned char **base, size_t *len)
{
    *base = world[world_now].shadow;
    *len = SHADOW_BYTES;
}

#define TEXT_SLOT 8 /* in "text": each machine's own word */
#define TEXT_SLOT_BYTES 8
void gdl_datafill_word_slots(void (*f)(unsigned char *at, size_t len, void *arg), void *arg)
{
    f(world[world_now].at[world_find("text")] + TEXT_SLOT, TEXT_SLOT_BYTES, arg);
}

int gdl_host_targets(uintptr_t **out)
{
    uintptr_t *t = (uintptr_t *)malloc(2 * sizeof *t);
    if (!t)
        return -1;
    t[0] = (uintptr_t)world[world_now].local;
    t[1] = t[0] + LOCAL_BYTES;
    *out = t;
    return 1;
}

void gdl_statehash_spoil_lasting(void)
{
}
void gdl_smooth_cancel(void)
{
}
void gdl_mb_rewalk(void)
{
}
void gdl_read_log_note(const char *line)
{
    (void)line;
}
void gdl_watch_check(const char *where)
{
    (void)where;
}

/* ---- A game ------------------------------------------------------------- */

static uint32_t world_rnd(uint64_t *s)
{
    *s ^= *s << 13;
    *s ^= *s >> 7;
    *s ^= *s << 17;
    return (uint32_t)(*s >> 16);
}

/* One 8-byte word of a game, apart from any console. */
typedef struct {
    int kind, i;
    size_t off;
    uint64_t data;
} Word;
enum { W_DATA, W_POOL, W_NAME, W_TEXT, W_HOST, W_XBOX, W_LOCAL };

/* The next word of a console's game (build: 0 or 1) from seed state *s, k
 * bytes into a piece of it (world_pieces). In the pool a word points inside
 * a datum only where the game is known to (canon.c, interior_ok), and one
 * that its global's end or a hole cuts is data. Few point at what only one
 * build has, so two games from one seed have pages and chunks in common. */
static Word world_word(uint64_t *s, int part, int i, size_t k, int build)
{
    Word w;
    const int in_pool = part == 1;
    uint32_t a = world_rnd(s), b = world_rnd(s), c = world_rnd(s);
    static const uint64_t plain[8] = {0, 1, 0x3F800000, 0x3F800000BF800000ull, 0xFFFFFFFFFFFFFFFFull, 0x7F,
                                      0x4000000040000000ull, 0xFFFFFFFF00000000ull};

    memset(&w, 0, sizeof w);
    if (a % 100 < 60) {
        w.data = plain[b % 8];
        if (b % 8 == 5)
            w.data = c % 4096;
    } else if (a % 100 < 72) {
        w.kind = W_POOL;
        w.off = c % POOL_BYTES;
    } else if (a % 100 < 88) {
        const WorldSym *y = &world_syms[w.i = (int)(b % (unsigned)WORLD_SYMS)];
        if (y->size[0] != y->size[1] && b >> 27)
            y = &world_syms[w.i = 0];
        w.kind = W_NAME;
        if (y->cls != 'F' && (!in_pool || !strcmp(y->name, "lbl_00BDFBA0")))
            w.off = (c % (y->size[build] / 4 + 1)) * 4; /* its end too, past the end of the other build's shorter one */
    } else if (a % 100 < 90) {
        w.kind = W_TEXT;
        w.i = b >> 27 ? (int)(b % (TEXTS - 1)) : TEXTS - 1;
    } else if (a % 100 < 94) {
        w.kind = W_HOST;
        w.i = (int)(b % WORLD_HOSTS);
        w.off = c % world_host_len[w.i];
    } else if (a % 100 < 97) {
        w.kind = W_XBOX;
        w.off = c % SHADOW_BYTES;
    } else {
        w.kind = W_LOCAL;
        w.off = c % LOCAL_BYTES;
    }
    if (part == 0 && ((world_syms[i].size[0] && k + 8 > world_syms[i].size[0]) ||
                      (world_syms[i].size[1] && k + 8 > world_syms[i].size[1]) ||
                      (!strcmp(world_syms[i].name, "pb_global_attribute") && k % 88 == 728 % 88))) {
        w.kind = W_DATA;
        w.data = c;
    }
    return w;
}

/* The word on console w; *own 1 when a copy leaves the console's own there:
 * a host pointer, or a name its build lacks. (A text it lacks it gets a copy
 * of: world_text_copy.) */
static uint64_t world_value(const Word *x, int w, int *own)
{
    const World *n = &world[w];
    *own = 0;
    switch (x->kind) {
    case W_POOL:
        return (uint64_t)(uintptr_t)n->pool + x->off;
    case W_NAME:
        *own = !n->at[x->i];
        return n->at[x->i] ? (uint64_t)(uintptr_t)n->at[x->i] + x->off : 0;
    case W_TEXT:
        return (uint64_t)(uintptr_t)n->text[x->i];
    case W_HOST:
        return (uint64_t)(uintptr_t)n->host[x->i] + x->off;
    case W_XBOX:
        return (uint64_t)(uintptr_t)n->shadow + x->off;
    case W_LOCAL:
        *own = 1;
        return (uint64_t)(uintptr_t)n->local + x->off;
    default:
        return x->data;
    }
}

/* f for each piece of the game, in one order on both consoles: a piece one
 * lacks has no address there. part: 0 a global, 1 the pool, 2 a host block;
 * n its length on the console that has more of it. */
typedef void (*WorldPiece)(int part, int i, size_t n, void *arg);
static void world_pieces(WorldPiece f, void *arg)
{
    for (int i = 0; i < WORLD_SYMS; i++)
        if (world_syms[i].cls == 'D' || world_syms[i].cls == 'B')
            f(0, i, world_syms[i].size[0] > world_syms[i].size[1] ? world_syms[i].size[0] : world_syms[i].size[1], arg);
    f(1, 0, POOL_BYTES, arg);
    for (int i = 0; i < WORLD_HOSTS; i++)
        f(2, i, world_host_len[i], arg);
}

static unsigned char *world_piece_at(int w, int part, int i, size_t *n)
{
    *n = part == 0 ? world_syms[i].size[w] : part == 1 ? POOL_BYTES : world_host_len[i];
    return part == 0 ? world[w].at[i] : part == 1 ? world[w].pool : world[w].host[i];
}

typedef struct {
    int w;
    uint64_t s;
} Filling;

static void world_fill_piece(int part, int i, size_t n, void *arg)
{
    Filling *f = (Filling *)arg;
    size_t have;
    unsigned char *p = world_piece_at(f->w, part, i, &have);
    for (size_t k = 0; k < n; k += 8) {
        Word x = world_word(&f->s, part, i, k, f->w);
        int own;
        uint64_t v = world_value(&x, f->w, &own);
        if (own && x.kind != W_LOCAL)
            v = 0;
        if (p && k < have)
            memcpy(p + k, &v, have - k < 8 ? have - k : 8);
    }
}

/* Console w's whole game from a seed, its pool split at mem with `used` of
 * the bottom handed out. */
static void world_fill(int w, uint64_t seed, int mem, int used)
{
    Filling f;
    int back = world_now;
    f.w = w;
    f.s = seed * 0x9E3779B97F4A7C15ull | 1;
    world_pieces(world_fill_piece, &f);
    world_use(w);
    lbl_00B89168 = (int *)(void *)world[w].pool;
    MEM_BYTES = mem;
    himem_alloced = (unsigned)(POOL_BYTES - mem);
    lbl_00B891A0 = used;
    if (back >= 0)
        world_use(back);
}

/* Whether a word is this console's own copy of a text its program lacks
 * (canon.c, intern). */
static int world_text_copy(const unsigned char *p, const char *text)
{
    uint64_t v;
    memcpy(&v, p, 8);
    for (int i = 0; i < ninterned; i++)
        if (v == (uint64_t)(uintptr_t)interned[i])
            return !strcmp(interned[i], text);
    return 0;
}

typedef struct {
    int from, to, bad;
    uint64_t a, b;
    size_t used, mem, hi; /* the source's pool */
} Checking;

static void world_check_piece(int part, int i, size_t n, void *arg)
{
    Checking *c = (Checking *)arg;
    size_t have, theirs;
    const unsigned char *p = world_piece_at(c->to, part, i, &have);
    int same = 1;

    world_piece_at(c->from, part, i, &theirs);
    if (part == 0 && have != theirs)
        same = 0; /* one of them lacks it, or has it at another size: left alone */
    for (size_t k = 0; k < n; k += 8) {
        Word x = world_word(&c->a, part, i, k, c->from), y = world_word(&c->b, part, i, k, c->to);
        unsigned char want[8], keep[8];
        int own, own2;
        uint64_t v = world_value(&x, c->to, &own), u = world_value(&y, c->to, &own2);
        size_t m;
        if (!p || k >= have)
            continue;
        if (own2 && y.kind != W_LOCAL)
            u = 0;
        m = have - k < 8 ? have - k : 8;
        if (x.kind == W_NAME && !world[c->from].at[x.i])
            own = 0, v = 0; /* a name the source lacks: it held 0 */
        if (x.kind == W_TEXT && !world[c->from].text[x.i])
            v = 0;
        if (own)
            v = u;
        memcpy(want, &v, 8);
        memcpy(keep, &u, 8);
        if (x.kind == W_TEXT && m == 8 && world_text_copy(p + k, world_text[x.i]))
            memcpy(want, p + k, 8);
        for (size_t j = 0; j < m; j++) {
            size_t at = k + j;
            int mine = !same;
            if (part == 1)
                mine = !(at < c->used || (at >= c->mem && at < c->mem + c->hi)) ||
                       (at >= HOLE_AT && at < HOLE_AT + HOLE_BYTES);
            if (part == 0 && !strcmp(world_syms[i].name, "text"))
                mine = at >= TEXT_SLOT && at < TEXT_SLOT + TEXT_SLOT_BYTES;
            if (part == 0 && !strcmp(world_syms[i].name, "pb_global_attribute"))
                mine = at >= 704 + 28 && at < 704 + 28 + 12 * 88 && (at - 704 - 28) % 88 < 4;
            if (p[at] != (mine ? keep[j] : want[j])) {
                if (!c->bad)
                    printf("copy: part %d piece %d +0x%zX: %02X, not %02X (kind %d over kind %d, %s)\n", part, i, at,
                           p[at], mine ? keep[j] : want[j], x.kind, y.kind, mine ? "its own" : "the copy's");
                c->bad++;
            }
        }
    }
}

/* Console `to`, filled from seed b, after a copy of the other, filled from
 * seed a with its pool split at mem and used: the bytes that aren't what
 * a copy leaves. */
static int world_check_copy(int to, uint64_t a, uint64_t b, int mem, int used)
{
    Checking c;
    int back = world_now;
    memset(&c, 0, sizeof c);
    c.from = !to;
    c.to = to;
    c.a = a * 0x9E3779B97F4A7C15ull | 1;
    c.b = b * 0x9E3779B97F4A7C15ull | 1;
    c.used = (size_t)used;
    c.mem = (size_t)mem;
    c.hi = POOL_BYTES - (size_t)mem;
    world_pieces(world_check_piece, &c);
    world_use(to);
    if (lbl_00B89168 != (int *)(void *)world[to].pool || MEM_BYTES != mem ||
        himem_alloced != (unsigned)(POOL_BYTES - mem) || lbl_00B891A0 != used) {
        printf("copy: the pool's globals: base %s, used %X, MEM_BYTES %X, himem %X\n",
               lbl_00B89168 == (int *)(void *)world[to].pool ? "its own" : "elsewhere", (unsigned)lbl_00B891A0,
               (unsigned)MEM_BYTES, himem_alloced);
        c.bad++;
    }
    if (back >= 0)
        world_use(back);
    return c.bad;
}

/* Everything of console w a restore could write, to compare or put back:
 * its globals, the pool's, the whole pool, the host blocks. */
#define WORLD_BYTES (ARENA_BYTES + POOL_BYTES + 8192 + 64)
static size_t world_save(int w, unsigned char *out)
{
    size_t at = 0, n;
    int back = world_now;
    world_use(w);
    for (int i = 0; i < WORLD_SYMS; i++)
        if (world[w].at[i]) {
            memcpy(out + at, world[w].at[i], world_syms[i].size[w]);
            at += world_syms[i].size[w];
        }
    memcpy(out + at, world[w].pool, POOL_BYTES);
    at += POOL_BYTES;
    for (int i = 0; i < WORLD_HOSTS; i++) {
        n = world_host_len[i];
        memcpy(out + at, world[w].host[i], n);
        at += n;
    }
    memcpy(out + at, &lbl_00B89168, sizeof lbl_00B89168);
    at += sizeof lbl_00B89168;
    memcpy(out + at, &lbl_00B891A0, sizeof lbl_00B891A0);
    at += sizeof lbl_00B891A0;
    memcpy(out + at, &MEM_BYTES, sizeof MEM_BYTES);
    at += sizeof MEM_BYTES;
    memcpy(out + at, &himem_alloced, sizeof himem_alloced);
    at += sizeof himem_alloced;
    if (back >= 0)
        world_use(back);
    return at;
}

static void world_load(int w, const unsigned char *in)
{
    size_t at = 0, n;
    int back = world_now;
    world_use(w);
    for (int i = 0; i < WORLD_SYMS; i++)
        if (world[w].at[i]) {
            memcpy(world[w].at[i], in + at, world_syms[i].size[w]);
            at += world_syms[i].size[w];
        }
    memcpy(world[w].pool, in + at, POOL_BYTES);
    at += POOL_BYTES;
    for (int i = 0; i < WORLD_HOSTS; i++) {
        n = world_host_len[i];
        memcpy(world[w].host[i], in + at, n);
        at += n;
    }
    memcpy(&lbl_00B89168, in + at, sizeof lbl_00B89168);
    at += sizeof lbl_00B89168;
    memcpy(&lbl_00B891A0, in + at, sizeof lbl_00B891A0);
    at += sizeof lbl_00B891A0;
    memcpy(&MEM_BYTES, in + at, sizeof MEM_BYTES);
    at += sizeof MEM_BYTES;
    memcpy(&himem_alloced, in + at, sizeof himem_alloced);
    if (back >= 0)
        world_use(back);
}

#endif
