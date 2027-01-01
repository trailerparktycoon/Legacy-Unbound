/* canon.c, the live copy's images (docs/livecopy.md): a copy between two
 * builds puts in what it should, and an image, a digest or a delta from
 * another console that lies about itself is refused with nothing of the game
 * written ("What a console refuses"). canon_world.h makes the two consoles
 * up; no game files. test_canon <case> runs one case. */
#include "canon_world.h"

static int fails;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                        \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

#define HOST 0
#define JOINER 1
#define SPLIT 0xE000 /* both pools' MEM_BYTES, where a case doesn't say */
#define USED 0x9000

static unsigned char before[WORLD_BYTES], after[WORLD_BYTES];

/* Both consoles a game each, and the host's image. */
static size_t host_image(uint64_t seed, int mem, int used, unsigned char **img)
{
    size_t n;
    world_fill(HOST, seed, mem, used);
    world_fill(JOINER, seed + 1000, SPLIT, USED);
    world_use(HOST);
    n = gdl_canon_image(1, img);
    world_use(JOINER);
    CHECK(n != 0);
    return n;
}

/* The image goes into the joiner: 1 when it was refused with nothing
 * written, 0 when it went in. Either way nothing outside the game is. */
static int refused(const unsigned char *img, size_t n)
{
    size_t k = world_save(JOINER, before);
    int rc;
    world_use(JOINER);
    rc = gdl_canon_restore(img, n);
    world_save(JOINER, after);
    CHECK(world_guards());
    if (rc)
        CHECK(!memcmp(before, after, k));
    return rc != 0;
}

/* After an image went in, the regions a snapshot or the next image reads
 * are the joiner's own memory. */
static void regions_inside(void)
{
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    unsigned char *img = NULL;
    uintptr_t pool = (uintptr_t)world[JOINER].pool;
    int n = gdl_netstate_regions(r, GDL_NET_MAX_REGIONS), ok = 1;
    for (int i = 0; i < n; i++)
        if (r[i].kind == GDL_NET_REGION_POOL || r[i].kind == GDL_NET_REGION_POOL_HI)
            ok &= (uintptr_t)r[i].addr >= pool && (uintptr_t)r[i].addr <= pool + POOL_BYTES &&
                  r[i].len <= pool + POOL_BYTES - (uintptr_t)r[i].addr;
    CHECK(ok);
    if (ok) {
        CHECK(gdl_canon_image(2, &img) != 0);
        free(img);
    }
}

/* Where in the image the global's bytes start, its number in *at. */
static size_t global_at(const unsigned char *img, size_t n, const char *name, uint32_t *at)
{
    View v;
    size_t off = 0;
    const char *key = key_hashed(name);
    if (!view_open(&v, img, n))
        for (uint32_t i = 0; i < v.ng; i++)
            if (v.gkl[i] == strlen(key) && !memcmp(v.gkey[i], key, v.gkl[i])) {
                off = (size_t)(v.h->body_off + v.goff[i]);
                if (at)
                    *at = i;
            }
    CHECK(off != 0);
    view_free(&v);
    return off;
}

/* The word at image offset `at`, tagged or not. */
static void put_word(unsigned char *img, size_t at, uint64_t v, int tagged)
{
    const Header *h = (const Header *)img;
    size_t u = (at - (size_t)h->body_off) / 4;
    unsigned char *b = img + h->bits_off + u / 8;
    memcpy(img + at, &v, 8);
    *b = (unsigned char)(tagged ? *b | 1u << (u % 8) : *b & ~(1u << (u % 8)));
}

static uint64_t get_word(const unsigned char *img, size_t at)
{
    uint64_t v;
    memcpy(&v, img + at, 8);
    return v;
}

/* ---- What a copy puts in ------------------------------------------------ */

static void copies(void)
{
    static const struct {
        int mem, used;
    } pool[] = {{SPLIT, USED}, {SPLIT, SPLIT}, {SPLIT, 0}, {0xC000, 0xB000}, {0xFF00, 0xF800}, {POOL_BYTES, 0x4000}};
    const int texts = nro;
    for (int t = 0; t < 96; t++) {
        const int from = t & 1, to = !from, mem = pool[t / 2 % 6].mem, used = pool[t / 2 % 6].used;
        unsigned char *theirs = NULL, *mine = NULL, *dg = NULL, *dl = NULL, *made = NULL;
        uint64_t expect = 0, a = (uint64_t)t + 1, b = t % 8 < 6 ? (uint64_t)t + 5000 : a;
        size_t tn, mn, dn, ln, n;
        world_fill(from, a, mem, used);
        world_fill(to, b, SPLIT, USED);
        world_use(from);
        tn = gdl_canon_image(7, &theirs);
        world_use(to);
        mn = gdl_canon_image(7, &mine);
        dn = gdl_canon_digest(mine, mn, &dg);
        ln = gdl_canon_delta(theirs, tn, dg, dn, &dl, &expect);
        n = gdl_canon_apply(mine, mn, dl, ln, &made);
        CHECK(tn && mn && dn && ln && n == tn);
        CHECK(n && gdl_canon_hash(made, n) == expect);
        if (t % 3 == 0)
            nro = 0; /* its program has none of the texts: it keeps copies */
        CHECK(n && gdl_canon_restore(made, n) == 0);
        nro = texts;
        CHECK(world_check_copy(to, a, b, mem, used) == 0);
        /* The host's image as it is, and this console's own: nothing moves. */
        world_fill(to, b, SPLIT, USED);
        CHECK(gdl_canon_restore(theirs, tn) == 0);
        CHECK(world_check_copy(to, a, b, mem, used) == 0);
        world_fill(to, b, SPLIT, USED);
        n = world_save(to, before);
        CHECK(gdl_canon_restore(mine, mn) == 0);
        world_save(to, after);
        CHECK(!memcmp(before, after, n));
        CHECK(world_guards());
        free(theirs);
        free(mine);
        free(dg);
        free(dl);
        free(made);
    }
}

/* A big global whose games differ in one chunk, where the joiner's points
 * at a name nothing in the host's game does: the chunk comes from the host,
 * so the copy doesn't need that name. */
static void other_names(void)
{
    unsigned char *theirs = NULL, *mine = NULL, *dg = NULL, *dl = NULL, *made = NULL;
    const World *jw = &world[JOINER];
    const int big = world_find("big");
    uint64_t v = (uint64_t)(uintptr_t)jw->at[world_find("only_1")], expect = 0;
    size_t tn, mn, dn, ln, n;

    for (int w = 0; w < 2; w++) {
        world_fill(w, 9, SPLIT, USED);
        for (int i = 0; i < WORLD_SYMS; i++) /* the same game, with few names */
            if (world[w].at[i])
                memset(world[w].at[i], 0, world_syms[i].size[w]);
        memset(world[w].pool, 0, POOL_BYTES);
        for (int i = 0; i < WORLD_HOSTS; i++)
            memset(world[w].host[i], 0, world_host_len[i]);
    }
    memcpy(jw->at[big] + PAGE + 64, &v, 8);
    world_use(HOST);
    tn = gdl_canon_image(1, &theirs);
    world_use(JOINER);
    mn = gdl_canon_image(1, &mine);
    dn = gdl_canon_digest(mine, mn, &dg);
    ln = gdl_canon_delta(theirs, tn, dg, dn, &dl, &expect);
    CHECK(ln && ln < 3 * PAGE); /* one chunk */
    n = gdl_canon_apply(mine, mn, dl, ln, &made);
    CHECK(n == tn && gdl_canon_restore(made, n) == 0);
    memcpy(&v, jw->at[big] + PAGE + 64, 8);
    CHECK(v == 0 && world_guards());
    free(theirs);
    free(mine);
    free(dg);
    free(dl);
    free(made);
}

/* ---- What a console refuses --------------------------------------------- */

/* The pool's top part, longer than this console's: a host with another
 * split puts it where its own MEM_BYTES says; one longer than the pool is
 * refused. */
static void pool_top(void)
{
    unsigned char *img;
    size_t n = host_image(1, 0x9000, 0x8000, &img), at;
    int bytes;
    Header *h = (Header *)img;

    CHECK(h->pool_hi_len == POOL_BYTES - 0x9000);
    CHECK(!refused(img, n));
    CHECK(world_check_copy(JOINER, 1, 1001, 0x9000, 0x8000) == 0);
    regions_inside();

    /* Its globals say another split than its header. */
    world_fill(JOINER, 1001, SPLIT, USED);
    at = global_at(img, n, "MEM_BYTES", NULL);
    bytes = SPLIT;
    memcpy(img + at, &bytes, 4);
    at = global_at(img, n, "himem_alloced", NULL);
    bytes = POOL_BYTES - SPLIT;
    memcpy(img + at, &bytes, 4);
    CHECK(refused(img, n));
    free(img);
}

/* A header whose lengths and counts run past the image. */
static void short_image(void)
{
    static const uint64_t much[] = {0x7000, 0xD000, 1ull << 31, 1ull << 40, ~0ull, ~0ull - 6};
    unsigned char *img, *big;
    Header *h, good;
    size_t n = host_image(2, SPLIT, 0x1000, &img), host;
    uint64_t l;

    h = (Header *)img;
    good = *h;
    host = (size_t)h->host_off;
    for (int i = 0; i < 6; i++) {
        h->pool_len = much[i];
        CHECK(refused(img, n));
        *h = good;
        h->pool_hi_len = much[i];
        CHECK(refused(img, n));
        *h = good;
        h->host_off = much[i];
        CHECK(refused(img, n));
        *h = good;
        memcpy(&l, img + host, 8); /* the first block's length */
        memcpy(img + host, &much[i], 8);
        CHECK(refused(img, n));
        memcpy(img + host, &l, 8);
        h->nrefs = (uint32_t)(much[i] >> 4) | 0x8000;
        CHECK(refused(img, n));
        *h = good;
        h->nglobals = (uint32_t)(much[i] >> 4) | 0x8000;
        CHECK(refused(img, n));
        *h = good;
    }
    h->pool_off = h->refs_off; /* parts out of order */
    h->refs_off = good.pool_off;
    CHECK(refused(img, n));
    *h = good;
    h->host_off = h->pool_off - PAGE;
    CHECK(refused(img, n));
    *h = good;
    for (size_t k = 0; k < sizeof(Header); k += 4)
        CHECK(refused(img, k));

    /* No bits at all: no word is a reference, whatever comes after it. */
    big = (unsigned char *)malloc(n + 0x10000);
    memset(big, 0xFF, n + 0x10000);
    memcpy(big, img, (size_t)good.bits_off);
    ((Header *)big)->total = good.bits_off;
    put_word(img, global_at(img, n, "lbl_00B89168", NULL), (uint64_t)(uintptr_t)world[JOINER].pool, 0);
    memcpy(big, img, (size_t)good.bits_off);
    ((Header *)big)->total = good.bits_off;
    world_fill(JOINER, 1002, SPLIT, USED);
    CHECK(!refused(big, (size_t)good.bits_off));
    CHECK(!memcmp(world[JOINER].at[world_find("pointers")], img + global_at(img, n, "pointers", NULL), 512));
    free(big);

    world_fill(JOINER, 1002, SPLIT, USED);
    put_word(img, global_at(img, n, "lbl_00B89168", NULL), TAG(T_POOL, 0, 0), 1);
    CHECK(!refused(img, n)); /* and as it was, it goes in */
    free(img);
}

/* References to a place outside what they point into: the word stays. */
static void offsets(void)
{
    enum { POOL, BIG, FUNC, TABLE, BLOCK, SHADOW, LIGHTS, WORDS };
    unsigned char *img, *own = world[JOINER].at[world_find("pointers")], *at[WORDS];
    const World *hw = &world[HOST], *jw = &world[JOINER];
    const int big = world_find("big"), func = world_find("function_a"), table = world_find("table"),
              lights = world_find("pb_global_attribute");
    uint64_t v[WORDS], c[WORDS], keep, now;
    size_t n, p;

    /* One of each at the start of "pointers", and a game that holds them. */
    world_fill(HOST, 3, SPLIT, USED);
    at[POOL] = hw->pool + 0x100;
    at[BIG] = hw->at[big] + 16;
    at[FUNC] = hw->at[func];
    at[TABLE] = hw->at[table] + 4;
    at[BLOCK] = hw->host[1] + 32;
    at[SHADOW] = hw->shadow + 64;
    at[LIGHTS] = hw->at[lights];
    for (int i = 0; i < WORDS; i++) {
        v[i] = (uint64_t)(uintptr_t)at[i];
        memcpy(hw->at[world_find("pointers")] + 8 * i, &v[i], 8);
    }
    world_use(HOST);
    n = gdl_canon_image(1, &img);
    p = global_at(img, n, "pointers", NULL);
    for (int i = 0; i < WORDS; i++)
        c[i] = get_word(img, p + 8 * (size_t)i);
    CHECK((c[POOL] >> 60) == T_POOL && (c[BIG] >> 60) == T_REF && (c[FUNC] >> 60) == T_REF &&
          (c[TABLE] >> 60) == T_REF && (c[BLOCK] >> 60) == T_HOST && (c[SHADOW] >> 60) == T_XBOX);
    world_use(JOINER);

    {
        struct {
            int i;
            uint64_t more;      /* added to the tagged word */
            const void *place;  /* where it then points, NULL when it has no place */
        } t[] = {
            {POOL, 0, jw->pool + 0x100},
            {POOL, POOL_BYTES - 0x101, jw->pool + POOL_BYTES - 1},
            {POOL, POOL_BYTES - 0x100, NULL},
            {POOL, 1ull << 40, NULL},
            {BIG, 0, jw->at[big] + 16},
            {BIG, 10000 - 16, jw->at[big] + 10000}, /* its end */
            {BIG, 10000 - 8, jw->at[big] + 10008},  /* past it, with more data after: another build's could be longer */
            {BIG, 0x10000000, NULL},
            {FUNC, 0, jw->at[func]},
            {FUNC, 1, NULL},
            {FUNC, 16, NULL},
            {FUNC, 0xFFFFFFF0u, NULL},
            {TABLE, 252, jw->at[table] + 256},
            {TABLE, 0xFFFFFF00u, NULL},
            {BLOCK, 4104 - 33, jw->host[1] + 4103},
            {BLOCK, 4104 - 32, NULL},
            {BLOCK, 7ull << 32, NULL}, /* no such block */
            {SHADOW, SHADOW_BYTES - 65, jw->shadow + SHADOW_BYTES - 1},
            {SHADOW, SHADOW_BYTES - 64, NULL},
            {SHADOW, 1ull << 50, NULL},
            {LIGHTS, 0, jw->at[lights]},
        };
        for (size_t k = 0; k < sizeof t / sizeof t[0]; k++) {
            const size_t w = 8 * (size_t)t[k].i;
            world_fill(JOINER, 1003, SPLIT, USED);
            memcpy(&keep, own + w, 8);
            put_word(img, p + w, c[t[k].i] + t[k].more, 1);
            CHECK(!refused(img, n));
            memcpy(&now, own + w, 8);
            if (now != (t[k].place ? (uint64_t)(uintptr_t)t[k].place : keep)) {
                printf("FAIL offsets: case %d: %016llx, before the copy %016llx\n", (int)k, (unsigned long long)now,
                       (unsigned long long)keep);
                fails++;
            }
            put_word(img, p + w, c[t[k].i], 1);
        }
    }
    /* From a datum into the code after it: the host's build has the lights'
     * global right before function_a, the joiner's after "last". */
    world_use(HOST);
    world_fill(HOST, 3, SPLIT, USED);
    memcpy(hw->at[world_find("pointers")] + 8 * LIGHTS, &v[LIGHTS], 8);
    memcpy(&keep, hw->at[world_find("pointers")] + 8 * LIGHTS, 8);
    put_word(img, p + 8 * LIGHTS,
             c[LIGHTS] + (uint64_t)(hw->at[func] - hw->at[lights]) + 4, 1);
    CHECK(gdl_canon_restore(img, n) == 0);
    memcpy(&now, hw->at[world_find("pointers")] + 8 * LIGHTS, 8);
    CHECK(now == keep);
    CHECK(world_guards());
    free(img);
}

/* The game's own numbers for its pool, which the next snapshot reads. */
static void pool_numbers(void)
{
    static const struct {
        int mem;
        unsigned hi;
        int used, ok;
    } t[] = {
        {SPLIT, POOL_BYTES - SPLIT, USED, 1},
        {0x7FFFF000, POOL_BYTES - SPLIT, USED, 0},
        {-0x1000, POOL_BYTES - SPLIT, USED, 0},
        {-0x1000, 0x1000, USED, 0},
        {SPLIT, 0xF0000000u, USED, 0},
        {SPLIT, POOL_BYTES - SPLIT + 16, USED, 0},
        {POOL_BYTES + 16, 0, USED, 0},
        {SPLIT, POOL_BYTES - SPLIT, -16, 0},
        {SPLIT, POOL_BYTES - SPLIT, 0x7FFFFFFF, 0},
        {0xA000, POOL_BYTES - SPLIT, USED, 1}, /* a console with a smaller pool */
    };
    unsigned char *img;
    size_t n = host_image(4, SPLIT, USED, &img), mem, hi, used, base;
    uint32_t bi = 0, wi = 0;

    mem = global_at(img, n, "MEM_BYTES", NULL);
    hi = global_at(img, n, "himem_alloced", NULL);
    used = global_at(img, n, "lbl_00B891A0", NULL);
    base = global_at(img, n, "lbl_00B89168", &bi);
    for (size_t k = 0; k < sizeof t / sizeof t[0]; k++) {
        int r;
        world_fill(JOINER, 1004, SPLIT, USED);
        memcpy(img + mem, &t[k].mem, 4);
        memcpy(img + hi, &t[k].hi, 4);
        memcpy(img + used, &t[k].used, 4);
        r = refused(img, n);
        if (r == t[k].ok) {
            printf("FAIL pool_numbers: case %d was %s\n", (int)k, r ? "refused" : "put in");
            fails++;
        }
        if (!r)
            regions_inside();
    }
    memcpy(img + hi, &t[0].hi, 4);
    memcpy(img + used, &t[0].used, 4);

    /* One the console keeps, whatever the image has for it. */
    world_fill(JOINER, 1004, SPLIT, USED);
    memcpy(img + mem, &t[1].mem, 4);
    world_hole = &MEM_BYTES;
    CHECK(!refused(img, n) && MEM_BYTES == SPLIT);
    regions_inside();
    world_hole = NULL;
    memcpy(img + mem, &t[0].mem, 4);

    /* The base: inside the pool but not its start, anywhere, another
     * global. */
    world_fill(JOINER, 1004, SPLIT, USED);
    CHECK(get_word(img, base) == TAG(T_POOL, 0, 0));
    put_word(img, base, TAG(T_POOL, 0, 0x100), 1);
    CHECK(refused(img, n));
    put_word(img, base, 0x4141414141414000ull, 0);
    CHECK(refused(img, n));
    put_word(img, base, TAG(T_REF, 0, 0), 1);
    CHECK(refused(img, n));
    put_word(img, base, TAG(T_LOCAL, 0, 0), 1); /* its own: as good */
    CHECK(!refused(img, n));
    regions_inside();

    /* One global twice: the first says anywhere, the second leaves what is
     * there by then, which is not this console's own. */
    {
        size_t word = global_at(img, n, "word", &wi), keys = (size_t)((Header *)img)->keys_off;
        const size_t first = bi < wi ? base : word, second = bi < wi ? word : base;
        /* Every key is 16 digits, so a global's entry is 22 bytes. */
        memcpy(img + keys + 22 * (size_t)wi, img + keys + 22 * (size_t)bi, 22);
        put_word(img, first, 0x4141414141414000ull, 0);
        put_word(img, second, TAG(T_LOCAL, 0, 0), 1);
        world_fill(JOINER, 1004, SPLIT, USED);
        CHECK(refused(img, n));
        put_word(img, second, TAG(T_POOL, 0, 0), 1);
        CHECK(!refused(img, n)); /* the last one counts */
        regions_inside();
    }
    free(img);
}

/* A digest whose sizes claim more chunk hashes than came with it, and more
 * than 32 bits count. */
static void digest_counts(void)
{
    unsigned char *img, *out = NULL, *good = NULL;
    size_t n = host_image(5, SPLIT, USED, &img), dn;
    uint64_t expect = 0, name = 0;
    Buf d = {0};

    dn = gdl_canon_digest(img, n, &good);
    CHECK(dn && gdl_canon_delta(img, n, good, dn, &out, &expect) != 0);
    free(out);
    free(good);
    put32(&d, DIGEST_MAGIC);
    put32(&d, 4097);
    for (int i = 0; i < 4097; i++) {
        if (i == 2048) {
            const char *key = key_hashed("big");
            name = gdl_canon_hash(key, strlen(key));
        }
        put64(&d, i == 2048 ? name : (uint64_t)i);
        put32(&d, i == 2048 ? 10000 : 0xFFFFFFF8u); /* 2^20 chunks each */
        put64(&d, 1); /* no global's hash */
    }
    put32(&d, 0);
    put64(&d, 1); /* big's 3 chunks, and no more */
    put64(&d, 2);
    put64(&d, 3);
    CHECK(gdl_canon_delta(img, n, d.p, d.len, &out, &expect) == 0);
    CHECK(!out && world_guards());

    /* No globals, and as many pages as the longest image has; one more. */
    for (uint32_t np = (uint32_t)(IMAGE_MAX / PAGE); np <= IMAGE_MAX / PAGE + 1; np++) {
        d.len = 0;
        put32(&d, DIGEST_MAGIC);
        put32(&d, 0);
        put32(&d, np);
        put(&d, NULL, 8 * (size_t)np);
        CHECK((gdl_canon_delta(img, n, d.p, d.len, &out, &expect) != 0) == (np <= IMAGE_MAX / PAGE));
        free(out);
        out = NULL;
    }
    free(d.p);
    free(img);
}

/* Counts and lengths far over what came with them: nothing is allocated for
 * the claim. */
static void claims(void)
{
    unsigned char *img, *mine = NULL, *dg = NULL, *dl = NULL, *out = NULL;
    size_t n = host_image(6, SPLIT, USED, &img), mn, dn, ln;
    uint64_t expect = 0;
    uint32_t much = 99999999;
    Header h;
    Buf d = {0};

    put32(&d, DIGEST_MAGIC);
    put32(&d, 0);
    put32(&d, much); /* pages */
    world_biggest = 0;
    CHECK(gdl_canon_delta(img, n, d.p, d.len, &out, &expect) == 0);
    CHECK(world_biggest < 1u << 20);
    much = 1000000; /* globals */
    memcpy(d.p + 4, &much, 4);
    world_biggest = 0;
    CHECK(gdl_canon_delta(img, n, d.p, d.len, &out, &expect) == 0);
    CHECK(world_biggest < 1u << 20);
    free(d.p);

    mn = gdl_canon_image(1, &mine);
    dn = gdl_canon_digest(mine, mn, &dg);
    ln = gdl_canon_delta(img, n, dg, dn, &dl, &expect);
    memcpy(&h, dl + 4, sizeof h);
    h.total = 1ull << 31;
    memcpy(dl + 4, &h, sizeof h);
    world_biggest = 0;
    CHECK(gdl_canon_apply(mine, mn, dl, ln, &out) == 0);
    CHECK(!out && world_biggest < 1u << 20);
    free(mine);
    free(dg);
    free(dl);
    free(img);
}

/* An image that names n texts more than its game does. */
static void texts(void)
{
    static const struct {
        uint32_t n;
        int refused;
    } t[] = {{100, 0}, {5000, 0}, {30000, 1}};
    unsigned char *img;
    size_t n = host_image(10, SPLIT, USED, &img), end = 0;
    const Header h = *(const Header *)img;
    const int regions = nro;
    int named = 0;
    View v;

    CHECK(!view_open(&v, img, n) && v.nr);
    end = (size_t)(v.rkey[v.nr - 1] + v.rkl[v.nr - 1] - img);
    for (uint32_t i = 0; i < v.nr; i++)
        named += v.rkey[i][-3] == 'S';
    view_free(&v);
    CHECK(named);
    for (size_t k = 0; k < sizeof t / sizeof t[0]; k++) {
        Buf b = {0};
        Header *bh;
        put(&b, img, end);
        for (uint32_t i = 0; i < t[k].n; i++) {
            char text[16];
            uint16_t l = (uint16_t)snprintf(text, sizeof text, "%x", (unsigned)i);
            put(&b, "S", 1);
            put(&b, &l, 2);
            put(&b, text, l);
        }
        pad8(&b);
        bh = (Header *)b.p;
        bh->bits_off = b.len;
        bh->nrefs += t[k].n;
        put(&b, img + h.bits_off, (size_t)(h.total - h.bits_off));
        bh = (Header *)b.p;
        bh->total = b.len;
        world_fill(JOINER, 1010, SPLIT, USED);
        CHECK(refused(b.p, b.len) == t[k].refused);
        if (!t[k].refused)
            CHECK(world_check_copy(JOINER, 10, 1010, SPLIT, USED) == 0);
        free(b.p);
    }

    /* As many copies kept as there can be, from images before: no more of
     * them for a program without its texts, and the image still goes in. */
    {
        char **kept = interned, **full = (char **)malloc(sizeof(char *) * TEXTS_MAX), other[] = "";
        const int had = ninterned, cap = cap_interned;
        CHECK(full != NULL);
        for (int i = 0; full && i < TEXTS_MAX; i++)
            full[i] = other;
        interned = full;
        ninterned = cap_interned = full ? TEXTS_MAX : 0;
        world_fill(JOINER, 1010, SPLIT, USED);
        nro = 0;
        CHECK(!refused(img, n));
        nro = regions;
        CHECK(ninterned == TEXTS_MAX);
        free(interned);
        interned = kept;
        ninterned = had;
        cap_interned = cap;
    }
    free(img);
}

/* A delta whose header gives the list of names the header's own place, with
 * another header as the list. */
static void delta_header(void)
{
    unsigned char *mine = NULL, *out = NULL, all[64];
    size_t mn, names = 0;
    Header h, h2;
    View v;
    Buf d = {0}, refs = {0};

    world_fill(JOINER, 7, SPLIT, USED);
    world_use(JOINER);
    mn = gdl_canon_image(1, &mine);
    CHECK(mn && !view_open(&v, mine, mn) && v.ng / 8 < sizeof all);
    for (uint32_t i = 0; i < v.ng; i++)
        names += 6 + v.gkl[i];

    h2 = *v.h;
    h2.keys_off = sizeof h2;
    h2.body_off = sizeof h2 + 7 * (uint64_t)v.ng;
    h2.pool_off = h2.host_off = h2.refs_off = h2.bits_off = h2.total = 0xF000;
    h2.pool_len = h2.pool_hi_len = 0;
    h2.nhost = h2.nrefs = 0;
    put(&refs, &h2, sizeof h2);
    for (uint32_t i = 0; i < v.ng; i++) {
        uint16_t one = 1;
        put32(&refs, i ? 8 : 0xB000); /* the rest start 0xB000 in */
        put(&refs, &one, 2);
        put(&refs, "k", 1);
    }

    h = *v.h;
    h.keys_off = sizeof h;
    h.body_off = 0xF000;
    h.pool_off = h.host_off = h.refs_off = 0;
    h.bits_off = refs.len;
    h.total = 0x10000;
    CHECK(sizeof h + names <= h.body_off);
    put32(&d, DELTA_MAGIC);
    put(&d, &h, sizeof h);
    put64(&d, 0);
    put32(&d, v.ng);
    memset(all, 0xFF, sizeof all);
    put(&d, all, (v.ng + 7) / 8); /* it has every global, */
    put32(&d, 0);                 /* at its size, */
    put32(&d, 0);                 /* and no others */
    put32(&d, v.ng);
    put(&d, NULL, v.ng); /* all of them the same here */
    put32(&d, 0);        /* no pages */
    put32(&d, (uint32_t)refs.len);
    put(&d, refs.p, refs.len);
    CHECK(gdl_canon_apply(mine, mn, d.p, d.len, &out) == 0);
    CHECK(!out && world_guards());
    view_free(&v);
    free(refs.p);
    free(d.p);
    free(mine);
}

/* Every block a restore allocates, none to be had for one after the other:
 * the image is refused, or goes in without a text's copy. */
static void no_memory(void)
{
    unsigned char *img;
    size_t n = host_image(8, SPLIT, USED, &img);
    int in = 0, out = 0;

    for (unsigned long k = 1; k < 1000; k++) {
        int r;
        world_nth = 0;
        world_fail = k;
        r = refused(img, n);
        world_fail = 0;
        world_load(JOINER, before);
        in += !r;
        out += r;
        if (world_nth < k)
            break; /* it needed no more */
    }
    CHECK(in >= 1 && out >= 8);
    free(img);
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        void (*run)(void);
    } t[] = {{"copies", copies},           {"other_names", other_names},     {"pool_top", pool_top},
             {"short_image", short_image}, {"offsets", offsets},             {"pool_numbers", pool_numbers},
             {"claims", claims},           {"texts", texts},                 {"digest_counts", digest_counts},
             {"delta_header", delta_header}, {"no_memory", no_memory}};
    int ran = 0;

    world_start(HOST);
    world_start(JOINER);
    world_use(HOST);
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (argc < 2 || !strcmp(argv[1], t[i].name)) {
            int was = fails;
            t[i].run();
            world_damaged = 0;
            fprintf(stderr, "canon: %s: %s\n", t[i].name, fails == was ? "ok" : "FAIL");
            ran++;
        }
    if (fails || !ran)
        return 1;
    fprintf(stderr, "canon: PASS\n");
    return 0;
}
