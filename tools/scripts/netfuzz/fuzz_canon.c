/* Fuzzing what a live copy takes from another console (src/game/canon.c,
 * docs/livecopy.md, "What a console refuses") under AddressSanitizer and
 * UBSan. No game files: the two consoles are made up
 * (src/game/tests/canon_world.h, which has canon.c whole).
 *
 * Each input is a scenario byte, a byte for the games the two consoles are
 * in, and then edits, 12 bytes each, of a message that is right for them:
 *
 *   0 the host: a joiner's digest, to gdl_canon_delta (and what comes of it
 *     back to the joiner)
 *   1 a joiner: the host's delta, to gdl_canon_apply and gdl_canon_restore
 *   2 a joiner: an image, to gdl_canon_restore: a host can send a delta
 *     that makes any image, its hash with it
 *
 * Most edits go to a field of the message (its counts, lengths, offsets,
 * names, references), found by reading the right one through (fz_edit).
 * When a delta fails only by its image's hash, the hash is made right and
 * the delta taken again, as its host would have sent it.
 *
 * A refused image must have left the game as it was. One that goes in must
 * leave the pool's regions, which the next snapshot reads, inside the pool,
 * and the next image is made of it. Anything else aborts.
 *
 * Built and run by tools/scripts/netfuzz/canonfuzz.sh: this file's own main,
 * random edits for a given time. */
#define WORLD_FREE_HOOK fz_freed
#include "../../../src/game/tests/canon_world.h"

#include <time.h>

size_t __sanitizer_get_allocated_size(const volatile void *p); /* gcc has no header for it */

#define HOST 0
#define JOINER 1
enum { DIGEST, DELTA, IMAGE, SCENARIOS };
#define BASES 6
#define GROUPS 6
#define EDIT 12
#define ROOM 65536 /* what edits can add to a message */

/* A field of a message. */
typedef struct {
    size_t at;
    unsigned w;
} Mark;

typedef struct {
    unsigned char *p; /* the right message */
    size_t len;
    Mark *mark[GROUPS]; /* its fields: 0 the header's; the rest by scenario (fz_marks) */
    size_t marks[GROUPS];
} Msg;

typedef struct {
    Msg msg[SCENARIOS];
    unsigned char *host, *own; /* each console's image, as long as it is */
    size_t host_len, own_len;
    unsigned char game[WORLD_BYTES]; /* the joiner's */
    size_t game_len;
} Base;
static Base base[BASES];

/* Inputs that got to each stage. */
static unsigned long fz_inputs[SCENARIOS], fz_deltas, fz_back, fz_made, fz_hashed, fz_refused, fz_in, fz_again;

/* ---- The image gdl_canon_apply drops for its hash ------------------------ */

static size_t fz_want;     /* the image's length, 0 not looking */
static uint64_t fz_hash;   /* its hash */
static int fz_seen;

static void fz_freed(void *p)
{
    if (fz_want && p && __sanitizer_get_allocated_size(p) == fz_want + 1 && !memcmp(p, MAGIC, 8)) {
        fz_hash = gdl_canon_hash(p, fz_want);
        fz_seen = 1;
    }
}

/* ---- The right messages and their fields --------------------------------- */

static void mark(Msg *m, int g, size_t at, unsigned w)
{
    if (at + w > m->len)
        return;
    if (m->marks[g] % 1024 == 0) {
        m->mark[g] = (Mark *)realloc(m->mark[g], sizeof(Mark) * (m->marks[g] + 1024));
        if (!m->mark[g])
            exit(2);
    }
    m->mark[g][m->marks[g]].at = at;
    m->mark[g][m->marks[g]++].w = w;
}

static uint32_t get32(const Msg *m, size_t at)
{
    uint32_t v;
    memcpy(&v, m->p + at, 4);
    return v;
}

static void mark_header(Msg *m, size_t at)
{
    static const struct {
        size_t at;
        unsigned w;
    } f[] = {{offsetof(Header, version), 4},     {offsetof(Header, nglobals), 4}, {offsetof(Header, keys_off), 8},
             {offsetof(Header, body_off), 8},    {offsetof(Header, pool_off), 8}, {offsetof(Header, pool_len), 8},
             {offsetof(Header, pool_hi_len), 8}, {offsetof(Header, host_off), 8}, {offsetof(Header, nhost), 4},
             {offsetof(Header, nrefs), 4},       {offsetof(Header, refs_off), 8}, {offsetof(Header, bits_off), 8},
             {offsetof(Header, total), 8}};
    for (size_t i = 0; i < sizeof f / sizeof f[0]; i++)
        mark(m, 0, at + f[i].at, f[i].w);
}

/* A list of names that others are found in: class, length, name. */
static void mark_names(Msg *m, int g, size_t at, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        uint16_t kl;
        memcpy(&kl, m->p + at + 1, 2);
        mark(m, g, at, 1);
        mark(m, g, at + 1, 2);
        mark(m, g, at + 3, 8);
        at += 3u + kl;
    }
}

/* The tagged words of n body bytes at `at`, their bits at `bits`. */
static void mark_words(Msg *m, int g, size_t at, size_t n, size_t bits)
{
    for (size_t u = 0; u < n / 4 && bits + u / 8 < m->len; u++)
        if ((m->p[bits + u / 8] >> (u % 8)) & 1) {
            mark(m, g, at + 4 * u, 8);
            mark(m, g, at + 4 * u + 4, 4);
            mark(m, g, bits + u / 8, 1);
        }
}

static void marks_digest(Msg *m)
{
    size_t at = 8;
    uint32_t n = get32(m, 4);
    mark(m, 0, 0, 4);
    mark(m, 0, 4, 4);
    for (uint32_t i = 0; i < n; i++, at += 20) {
        mark(m, 1, at, 8);
        mark(m, 2, at + 8, 4);
        mark(m, 1, at + 12, 8);
    }
    mark(m, 0, at, 4);
    n = get32(m, at);
    at += 4;
    for (uint32_t i = 0; i < n; i++, at += 8)
        mark(m, 3, at, 8);
    for (; at + 8 <= m->len; at += 8)
        mark(m, 4, at, 8);
}

static void marks_image(Msg *m)
{
    const Header *h = (const Header *)m->p;
    static const char *const pool_names[] = {"lbl_00B89168", "lbl_00B891A0", "MEM_BYTES", "himem_alloced"};
    View v;
    size_t at;
    uint64_t l;

    mark_header(m, 0);
    if (view_open(&v, m->p, m->len))
        exit(2);
    at = (size_t)h->keys_off;
    for (uint32_t i = 0; i < v.ng; i++) {
        size_t body = (size_t)(h->body_off + v.goff[i]);
        mark(m, 1, at, 4);
        mark(m, 1, at + 4, 2);
        mark(m, 1, at + 6, 8);
        at += 6u + v.gkl[i];
        for (size_t k = 0; k < 4; k++) {
            const char *key = key_hashed(pool_names[k]);
            if (v.gkl[i] == strlen(key) && !memcmp(v.gkey[i], key, v.gkl[i])) {
                mark(m, 2, body, v.gsz[i]);
                mark(m, 2, (size_t)(h->bits_off + v.goff[i] / 32), 1);
            }
        }
    }
    at = (size_t)h->host_off;
    for (uint32_t i = 0; i < h->nhost; i++) {
        mark(m, 3, at, 8);
        memcpy(&l, m->p + at, 8);
        at += 8 + (size_t)((l + 7) & ~7ull);
    }
    mark_names(m, 4, (size_t)h->refs_off, h->nrefs);
    mark_words(m, 5, (size_t)h->body_off, (size_t)(h->refs_off - h->body_off), (size_t)h->bits_off);
    view_free(&v);
}

/* b: whose images the delta is between. */
static void marks_delta(Msg *m, const Base *b)
{
    size_t at = 4 + sizeof(Header) + 8, flags;
    uint32_t n, tn, ng, np;
    Header h;
    View v;

    memcpy(&h, m->p + 4, sizeof h);
    if (view_open(&v, b->host, b->host_len))
        exit(2);
    mark_header(m, 4);
    mark(m, 0, 4 + sizeof(Header), 8);
    mark(m, 0, at, 4);
    tn = get32(m, at);
    at += 4;
    for (uint32_t i = 0; i < (tn + 7) / 8; i++)
        mark(m, 1, at + i, 1);
    at += (tn + 7) / 8;
    mark(m, 0, at, 4); /* of another size */
    n = get32(m, at);
    at += 4;
    for (uint32_t i = 0; i < n; i++, at += 8) {
        mark(m, 2, at, 4);
        mark(m, 2, at + 4, 4);
    }
    mark(m, 0, at, 4); /* only the host's */
    n = get32(m, at);
    at += 4;
    for (uint32_t i = 0; i < n; i++) {
        uint16_t kl;
        memcpy(&kl, m->p + at, 2);
        mark(m, 2, at, 2);
        mark(m, 2, at + 2, 8);
        mark(m, 2, at + 2 + kl, 4);
        at += 6u + kl;
    }
    mark(m, 0, at, 4);
    ng = get32(m, at);
    flags = at += 4;
    for (uint32_t i = 0; i < ng; i++)
        mark(m, 1, at + i, 1);
    at += ng;
    for (uint32_t i = 0; i < ng; i++) {
        size_t len = (size_t)gpad(v.gsz[i]);
        if (m->p[flags + i] == 1) {
            mark_words(m, 5, at, len, at + len);
            at += len + (len / 4 + 7) / 8;
        } else if (m->p[flags + i] == 3) {
            uint32_t nc = nchunks(v.gsz[i]);
            const size_t map = at;
            for (uint32_t c = 0; c < (nc + 7) / 8; c++)
                mark(m, 1, map + c, 1);
            at += (nc + 7) / 8;
            for (uint32_t c = 0; c < nc; c++)
                if ((m->p[map + c / 8] >> (c % 8)) & 1) {
                    len = chunk_len(v.gsz[i], c);
                    mark_words(m, 5, at, len, at + len);
                    at += len + (len / 4 + 7) / 8;
                }
        }
    }
    mark(m, 0, at, 4);
    np = get32(m, at);
    flags = at += 4;
    for (uint32_t k = 0; k < np; k++)
        mark(m, 3, at + 4 * (size_t)k, 4);
    at += 4 * (size_t)np;
    for (uint32_t k = 0; k < np; k++)
        if (get32(m, flags + 4 * (size_t)k) == 0xFFFFFFFFu) {
            mark_words(m, 5, at, PAGE, at + PAGE);
            at += PAGE + PAGE / 32;
        }
    mark(m, 0, at, 4);
    mark_names(m, 4, at + 4, h.nrefs);
    view_free(&v);
}

/* n bytes in a block of just their size, so a read past them is caught. */
static unsigned char *exact(const unsigned char *p, size_t n)
{
    unsigned char *q = (unsigned char *)(malloc)(n ? n : 1);
    if (!q)
        exit(2);
    memcpy(q, p, n);
    return q;
}

static void fz_texts(void)
{
    for (int i = 0; i < ninterned; i++)
        free(interned[i]);
    ninterned = 0;
}

static void fz_setup(void)
{
    static int once;
    /* The host's pool and the joiner's, and whether they are in the same game. */
    static const struct {
        int mem, used, jmem, jused, same;
    } t[BASES] = {{0xE000, 0x9000, 0xE000, 0x9000, 0}, {0xE000, 0x9000, 0xE000, 0x9000, 1},
                  {0xA000, 0x7000, 0xE000, 0x3000, 1}, {0xF000, 0xF000, 0xC000, 0xB000, 0},
                  {0x10000, 0x5000, 0xE000, 0x9000, 1}, {0xD000, 0x100, 0x10000, 0xFFF0, 1}};
    if (once)
        return;
    once = 1;
    if (!freopen("/dev/null", "w", stdout)) /* canon.c's log */
        exit(2);
    world_start(HOST);
    world_start(JOINER);
    for (int i = 0; i < BASES; i++) {
        Base *b = &base[i];
        unsigned char *host = NULL, *own = NULL, *dg = NULL, *dl = NULL;
        uint64_t expect;
        size_t dn, ln;

        world_fill(HOST, (uint64_t)i + 1, t[i].mem, t[i].used);
        world_fill(JOINER, (uint64_t)i + (t[i].same ? 1 : 100), t[i].jmem, t[i].jused);
        if (t[i].same) /* but for a chunk, a page and a few globals */
            for (int k = 0; k < 64; k++) {
                world[JOINER].at[world_find("big")][5000 + 8 * k] ^= 0x55;
                world[JOINER].pool[0x2000 + 8 * k] ^= 0x55;
                world[JOINER].at[world_find("last")][k % 24] ^= 0x55;
            }
        world_use(HOST);
        b->host_len = gdl_canon_image(3, &host);
        world_use(JOINER);
        b->own_len = gdl_canon_image(3, &own);
        b->host = exact(host, b->host_len);
        b->own = exact(own, b->own_len);
        b->game_len = world_save(JOINER, b->game);
        dn = gdl_canon_digest(b->own, b->own_len, &dg);
        ln = gdl_canon_delta(b->host, b->host_len, dg, dn, &dl, &expect);
        if (!b->host_len || !b->own_len || !dn || !ln)
            exit(2);
        b->msg[DIGEST].p = exact(dg, b->msg[DIGEST].len = dn);
        b->msg[DELTA].p = exact(dl, b->msg[DELTA].len = ln);
        b->msg[IMAGE].p = exact(host, b->msg[IMAGE].len = b->host_len);
        marks_digest(&b->msg[DIGEST]);
        marks_delta(&b->msg[DELTA], b);
        marks_image(&b->msg[IMAGE]);
        free(host);
        free(own);
        free(dg);
        free(dl);
    }
}

/* ---- One input ------------------------------------------------------------ */

static uint64_t fz_value(const uint8_t *e, uint64_t was, const unsigned char *m, size_t n)
{
    static const uint64_t odd[] = {0, 1, 2, 7, 8, 0x7F, 0xFF, 0x100, 0xFFF, 0x1000, 0x1001, 0x7FFF, 0xFFFF, 0x10000,
                                   0x7FFFFFFF, 0x80000000, 0xFFFFFFF8, 0xFFFFFFFF, 0x100000000ull, 0xFFFFFFFFull * 8,
                                   1ull << 40, 1ull << 60, 0x7FFFFFFFFFFFFFFFull, 0xFFFFFFFFFFFFF000ull,
                                   0xFFFFFFFFFFFFFFF9ull, ~0ull};
    uint64_t v;
    memcpy(&v, e + 4, 8);
    switch (e[1] >> 4) {
    case 0:
    case 1:
        return v;
    case 2:
    case 3:
    case 4:
        return odd[v % (sizeof odd / sizeof odd[0])];
    case 5:
    case 6:
        return was + (uint64_t)(int64_t)(int8_t)v;
    case 7:
        return was + (uint64_t)(int64_t)(int16_t)v * 8;
    case 8:
        return was + (uint64_t)(int64_t)(int8_t)v * PAGE;
    case 9:
        return was ^ 1ull << (v % 64);
    case 10:
        return v % 0x20000;
    case 11: /* a tag, a place of any size */
        return v & 0x7000000F0000FFFFull;
    case 12: /* the reference as it was, another place */
        return (was & 0xFFFFFFFF00000000ull) | (uint32_t)v;
    case 13: /* another reference, the same place */
        return (was & 0xF0000000FFFFFFFFull) | (v % 64) << 32;
    case 14: /* another of its words */
        if (n >= 8)
            memcpy(&was, m + v % (n - 7), 8);
        return was;
    default:
        return was << (v % 32);
    }
}

/* One edit of the n bytes at m, which has room for ROOM more. A kind and a
 * group, how the value is made, the field's number, the value. */
static size_t fz_edit(const Msg *msg, unsigned char *m, size_t n, const uint8_t *e)
{
    uint64_t v, was = 0;
    uint32_t place;
    unsigned idx = e[2] | (unsigned)e[3] << 8, g = (e[1] & 15) % GROUPS;

    memcpy(&v, e + 4, 8);
    memcpy(&place, e + 8, 4);
    switch (e[0] % 16) {
    default: { /* a field */
        const Mark *k;
        if (!msg->marks[g])
            g = 0;
        k = &msg->mark[g][(idx + (size_t)(e[0] / 16) * 4099) % msg->marks[g]];
        if (k->at + k->w > n)
            break;
        memcpy(&was, m + k->at, k->w > 8 ? 8 : k->w);
        v = fz_value(e, was, m, n);
        memcpy(m + k->at, &v, k->w > 8 ? 8 : k->w);
        break;
    }
    case 11: /* any bytes */
        if (n >= 8)
            memcpy(m + place % (n - 7), e + 4, 1 + idx % 4);
        break;
    case 12: /* cut */
        n = idx % 4 ? n - (n ? v % 64 % n : 0) : v % (n + 1);
        break;
    case 13: { /* longer: zeros, or what comes after again */
        size_t at = place % (n + 1), more = idx % 3 ? 1 + idx % 512 : (1 + idx % 8) * PAGE;
        if (n + more > msg->len + ROOM)
            break;
        memmove(m + at + more, m + at, n - at);
        if (e[1] & 1)
            memset(m + at, e[4], more);
        n += more;
        break;
    }
    case 14: { /* shorter in the middle */
        size_t at = place % (n + 1), less = idx % 3 ? 1 + idx % 512 : (1 + idx % 8) * PAGE;
        if (less > n - at)
            less = n - at;
        memmove(m + at, m + at + less, n - at - less);
        n -= less;
        break;
    }
    case 15: { /* a part over another */
        size_t from = n ? (uint32_t)v % n : 0, to = n ? place % n : 0, len = 1 + idx;
        if (len > n - from)
            len = n - from;
        if (len > n - to)
            len = n - to;
        memmove(m + to, m + from, len);
        break;
    }
    }
    return n;
}

static void fz_wrong(const char *what)
{
    fprintf(stderr, "canonfuzz: %s\n", what);
    abort();
}

/* The image into the joiner, and its game back. */
static void fz_restore(const Base *b, const unsigned char *img, size_t n)
{
    static unsigned char after[WORLD_BYTES];

    if (gdl_canon_restore(img, n)) {
        fz_refused++;
        world_save(JOINER, after);
        if (memcmp(after, b->game, b->game_len))
            fz_wrong("a refused image changed the game");
    } else {
        GdlNetRegion r[GDL_NET_MAX_REGIONS];
        const uintptr_t pool = (uintptr_t)world[JOINER].pool;
        unsigned char *again = NULL;
        int k = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS);
        fz_in++;
        for (int i = 0; i < k; i++)
            if ((r[i].kind == GDL_NET_REGION_POOL || r[i].kind == GDL_NET_REGION_POOL_HI) &&
                ((uintptr_t)r[i].addr < pool || (uintptr_t)r[i].addr > pool + POOL_BYTES ||
                 r[i].len > pool + POOL_BYTES - (uintptr_t)r[i].addr))
                fz_wrong("the pool is outside the pool");
        fz_again += gdl_canon_image(4, &again) != 0;
        free(again);
    }
    world_load(JOINER, b->game);
    fz_texts(); /* nothing points at them now */
}

static int fz_input(const uint8_t *data, size_t size)
{
    static unsigned char *work;
    static size_t room;
    unsigned char *m, *out = NULL;
    const Base *b;
    const Msg *msg;
    uint64_t expect = 0;
    size_t n, k;
    int scen;

    fz_setup();
    if (size < 2)
        return 0;
    scen = data[0] % SCENARIOS;
    b = &base[data[1] % BASES];
    msg = &b->msg[scen];
    fz_inputs[scen]++;
    if (room < msg->len + ROOM + 8) {
        room = 2 * (msg->len + ROOM + 8);
        (free)(work);
        work = (unsigned char *)(malloc)(room);
        if (!work)
            exit(2);
    }
    n = msg->len;
    memcpy(work, msg->p, n);
    for (size_t at = 2; at + EDIT <= size; at += EDIT)
        n = fz_edit(msg, work, n, data + at);
    m = exact(work, n);
    world_load(JOINER, b->game);
    world_use(JOINER);
    if (scen == DIGEST) {
        k = gdl_canon_delta(b->host, b->host_len, m, n, &out, &expect);
        if (k) {
            unsigned char *img = NULL;
            fz_deltas++;
            k = gdl_canon_apply(b->own, b->own_len, out, k, &img);
            fz_back += k != 0;
            if (k)
                fz_restore(b, img, k);
            free(img);
        }
    } else if (scen == DELTA) {
        Header h;
        fz_want = 0;
        if (n >= 4 + sizeof h) {
            memcpy(&h, m + 4, sizeof h);
            fz_want = (size_t)h.total;
        }
        fz_seen = 0;
        k = gdl_canon_apply(b->own, b->own_len, m, n, &out);
        fz_made += k != 0;
        if (!k && fz_seen && n >= 4 + sizeof h + 8) {
            fz_want = 0;
            memcpy(m + 4 + sizeof h, &fz_hash, 8);
            k = gdl_canon_apply(b->own, b->own_len, m, n, &out);
            fz_hashed += k != 0;
        }
        fz_want = 0;
        if (k)
            fz_restore(b, out, k);
    } else {
        fz_restore(b, m, n);
    }
    free(out);
    (free)(m);
    return 0;
}

static void fz_report(void)
{
    fprintf(stderr,
            "canonfuzz: %lu digests: %lu answered with a delta, %lu of those made an image at the joiner\n"
            "canonfuzz: %lu deltas: %lu made the host's image, %lu more with the hash made right\n"
            "canonfuzz: %lu images as they are; of all images put in, %lu refused with the game as it was, %lu taken, "
            "%lu of those games made into an image again\n",
            fz_inputs[DIGEST], fz_deltas, fz_back, fz_inputs[DELTA], fz_made, fz_hashed, fz_inputs[IMAGE], fz_refused,
            fz_in, fz_again);
}

/* A few random edits at a time, for the seconds given. */
int main(int argc, char **argv)
{
    const unsigned secs = argc > 1 ? (unsigned)atoi(argv[1]) : 60;
    const time_t until = time(NULL) + secs;
    uint64_t s = argc > 2 ? strtoull(argv[2], NULL, 0) | 1 : 0x9E3779B97F4A7C15ull;
    unsigned long runs = 0;
    uint8_t in[2 + EDIT * 8];

    while (time(NULL) < until) {
        const size_t n = 2 + EDIT * (world_rnd(&s) % 4 + (world_rnd(&s) % 8 == 0 ? 4 : 0));
        for (size_t i = 0; i < n; i++)
            in[i] = (uint8_t)world_rnd(&s);
        fz_input(in, n);
        runs++;
    }
    fprintf(stderr, "canonfuzz: %lu inputs in %u s, no sanitizer report\n", runs, secs);
    fz_report();
    return 0;
}
