/* xiso: the disc image reader on images that aren't as they should be: cut
 * short, with folders or files past the end, with folder trees that loop or
 * hold themselves, names past their table, and each place the partition can
 * be. All of them are made up here (a few sectors; the big ones sparse). */
#include "xdk/xapi.h"

#include "check.h"
#include "testfs.h"

#define SECTOR 2048
#define SECTORS 40

static unsigned char image[SECTORS * SECTOR];
static char path[GDL_PATH_MAX + 32];

static void put32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

/* One directory entry; left and right are byte offsets (multiples of 4). */
static void entry(unsigned char *table, unsigned off, unsigned left, unsigned right, unsigned sector, unsigned size,
                  int dir, const char *name)
{
    unsigned char *e = table + off;
    size_t n = strlen(name);

    e[0] = (unsigned char)(left / 4);
    e[1] = (unsigned char)(left / 4 >> 8);
    e[2] = (unsigned char)(right / 4);
    e[3] = (unsigned char)(right / 4 >> 8);
    put32(e + 4, sector);
    put32(e + 8, size);
    e[12] = dir ? 0x10 : 0x20;
    e[13] = (unsigned char)n;
    memcpy(e + 14, name, n);
}

/* Sector 32: volume descriptor. 33: root (a.txt, Data, empty). 34: Data
 * (b.bin). 35: a.txt. 36-39: b.bin, the image's last 4 sectors. */
static unsigned char *root = image + 33 * SECTOR, *data = image + 34 * SECTOR;

static void build(void)
{
    unsigned char *vd = image + 32 * SECTOR;

    memset(image, 0, sizeof image);
    memcpy(vd, "MICROSOFT*XBOX*MEDIA", 20);
    put32(vd + 20, 33);
    put32(vd + 24, SECTOR);
    memcpy(vd + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    memset(root, 0xFF, 2 * SECTOR);
    entry(root, 0, 0, 20, 35, 5, 0, "a.txt");
    entry(root, 20, 0, 40, 34, SECTOR, 1, "Data");
    entry(root, 40, 0, 0, 0xFFFFFFF0u, 0, 0, "empty"); /* no bytes: its sector means nothing */
    entry(data, 0, 0, 0, 36, 4 * SECTOR, 0, "b.bin");
    memcpy(image + 35 * SECTOR, "hello", 5);
    memset(image + 36 * SECTOR, 'b', 4 * SECTOR);
}

/* The image's sectors 32 on, at the partition base; n bytes of it. */
static void put(uint64_t base, size_t n)
{
    FILE *f = fopen(path, "wb");
    int ok = f && gdl_host_seek(f, (int64_t)base) == 0 && fwrite(image, 1, n, f) == n;

    if (f && fclose(f) != 0)
        ok = 0;
    if (!ok) {
        fprintf(stderr, "can't write %s\n", path);
        exit(1);
    }
}

typedef struct Names {
    int n, a, data, empty;
} Names;

static int count(const char *name, const GdlXisoEntry *e, void *ctx)
{
    Names *s = (Names *)ctx;

    (void)e;
    s->n++;
    s->a += strcmp(name, "a.txt") == 0;
    s->data += strcmp(name, "Data") == 0;
    s->empty += strcmp(name, "empty") == 0;
    return 0;
}

static Names names(GdlXiso *iso, const char *dir)
{
    Names s = {0, 0, 0, 0};
    GdlXisoEntry e;

    if (gdl_xiso_lookup(iso, dir, &e) != 0 || gdl_xiso_list(iso, &e, count, &s) != 0)
        s.n = -1;
    return s;
}

static int whole(void)
{
    GdlXiso iso;
    int r;

    if (gdl_xiso_open(&iso, path) != 0)
        return -1;
    r = gdl_xiso_whole(&iso);
    gdl_xiso_close(&iso);
    return r;
}

/* The image at each place a partition can start. */
static void test_bases(void)
{
    static const uint64_t bases[] = {0, 0x02080000u, 0x0FD90000u, 0x18300000u};
    size_t i, n = sizeof bases / sizeof bases[0];
    char buf[8];

#ifdef _WIN32
    n = 2; /* not sparse there: a file of 387 MB to write */
#endif
    build();
    for (i = 0; i < n; i++) {
        GdlXisoEntry e;
        GdlXiso iso;

        put(bases[i], sizeof image);
        CHECK_EQ(gdl_xiso_open(&iso, path), 0);
        if (!iso.fp)
            continue;
        CHECK(iso.base == bases[i]);
        CHECK(gdl_xiso_lookup(&iso, "A.TXT", &e) == 0 && gdl_xiso_read(&iso, &e, 0, buf, 5) == 0 &&
              memcmp(buf, "hello", 5) == 0);
        CHECK(gdl_xiso_lookup(&iso, "data\\B.BIN", &e) == 0 && gdl_xiso_read(&iso, &e, 4 * SECTOR - 1, buf, 1) == 0 &&
              buf[0] == 'b');
        CHECK_EQ(gdl_xiso_whole(&iso), GDL_XISO_WHOLE);
        gdl_xiso_close(&iso);
    }
}

/* A copy or a download that stopped early. */
static void test_cut(void)
{
    GdlXisoEntry e;
    GdlXiso iso;
    char buf[16];

    build();
    put(0, sizeof image - 1); /* one byte short */
    CHECK_EQ(whole(), GDL_XISO_CUT);
    put(0, 36 * SECTOR); /* all of b.bin gone */
    CHECK_EQ(whole(), GDL_XISO_CUT);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK(gdl_xiso_lookup(&iso, "a.txt", &e) == 0 && gdl_xiso_read(&iso, &e, 0, buf, 5) == 0);
    CHECK_EQ(gdl_xiso_lookup(&iso, "Data\\b.bin", &e), 0);
    CHECK(gdl_xiso_read(&iso, &e, 0, buf, 1) != 0);
    gdl_xiso_close(&iso);
    put(0, 34 * SECTOR); /* a folder gone */
    CHECK_EQ(whole(), GDL_XISO_CUT);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK(gdl_xiso_lookup(&iso, "Data\\b.bin", &e) != 0);
    CHECK_EQ(names(&iso, "Data").n, -1);
    gdl_xiso_close(&iso);
    put(0, 33 * SECTOR); /* the root gone */
    CHECK_EQ(whole(), GDL_XISO_CUT);
    put(0, 33 * SECTOR - 1); /* the volume descriptor's end gone */
    CHECK_EQ(whole(), -1);
    put(0, 0);
    CHECK_EQ(whole(), -1);

#ifndef _WIN32
    /* Its drive goes, or the file is cut, while the game has it open. */
    put(0, sizeof image);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK_EQ(gdl_xiso_lookup(&iso, "Data\\b.bin", &e), 0);
    CHECK_EQ(truncate(path, 36 * SECTOR + 100), 0);
    CHECK(gdl_xiso_read(&iso, &e, 0, image, 4 * SECTOR) != 0);
    CHECK(gdl_xiso_lookup(&iso, "Data\\b.bin", &e) == 0); /* the folders are still there */
    gdl_xiso_close(&iso);
#endif
}

/* Folder tables that no disc has. */
static void test_tables(void)
{
    GdlXisoEntry e;
    GdlXiso iso;
    Names s;

    /* Entries that point back at each other: each is given once. */
    build();
    entry(root, 0, 20, 40, 35, 5, 0, "a.txt");
    entry(root, 20, 40, 20, 34, SECTOR, 1, "Data");
    entry(root, 40, 20, 40, 0, 0, 0, "empty");
    put(0, sizeof image);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    s = names(&iso, "");
    CHECK_EQ(s.n, 3);
    CHECK(s.a == 1 && s.data == 1 && s.empty == 1);
    CHECK(gdl_xiso_lookup(&iso, "zzz", &e) != 0); /* and it ends */
    CHECK(gdl_xiso_lookup(&iso, "empty", &e) == 0);
    CHECK_EQ(gdl_xiso_whole(&iso), GDL_XISO_WHOLE);
    gdl_xiso_close(&iso);

    /* A folder that holds itself, twice, and the root. */
    build();
    entry(data, 0, 0, 20, 34, SECTOR, 1, "Data");
    entry(data, 20, 0, 40, 34, SECTOR, 1, "Again");
    entry(data, 40, 0, 0, 33, SECTOR, 1, "Up");
    put(0, sizeof image);
    CHECK_EQ(whole(), GDL_XISO_WHOLE);

    /* The root's place and size: past the image, past 4 GB, over the cap. */
    build();
    put32(image + 32 * SECTOR + 20, 0xFFFFFFFFu);
    put(0, sizeof image);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK(gdl_xiso_lookup(&iso, "a.txt", &e) != 0);
    CHECK_EQ(names(&iso, "").n, -1);
    CHECK_EQ(gdl_xiso_whole(&iso), GDL_XISO_CUT);
    gdl_xiso_close(&iso);
    build();
    put32(image + 32 * SECTOR + 20, 0x200000u + 33); /* 33 in 32 bits */
    put(0, sizeof image);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK(gdl_xiso_lookup(&iso, "a.txt", &e) != 0);
    gdl_xiso_close(&iso);
    build();
    put32(image + 32 * SECTOR + 24, 0xFFFFFFFFu);
    put(0, sizeof image);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK(gdl_xiso_lookup(&iso, "a.txt", &e) != 0);
    CHECK_EQ(names(&iso, "").n, -1);
    gdl_xiso_close(&iso);

    /* Names and subtrees that run past their table. */
    build();
    entry(root, 0, 0, SECTOR - 16, 35, 5, 0, "a.txt");
    memset(root + SECTOR - 16, 0, 16);
    root[SECTOR - 16 + 13] = 200; /* a name of 200 with 2 bytes left */
    put(0, sizeof image);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK_EQ(names(&iso, "").n, 1);
    gdl_xiso_close(&iso);
    build();
    entry(root, 0, 0xFFFF * 4u, 0xFFFE * 4u, 35, 5, 0, "a.txt");
    put(0, sizeof image);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK_EQ(names(&iso, "").n, 1);
    CHECK(gdl_xiso_lookup(&iso, "zzz", &e) != 0 && gdl_xiso_lookup(&iso, "0", &e) != 0);
    gdl_xiso_close(&iso);

    /* An empty folder, and one half of the magic. */
    build();
    entry(root, 20, 0, 40, 34, 0, 1, "Data");
    put(0, sizeof image);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK_EQ(names(&iso, "Data").n, 0);
    CHECK(gdl_xiso_lookup(&iso, "Data\\b.bin", &e) != 0);
    CHECK_EQ(gdl_xiso_whole(&iso), GDL_XISO_WHOLE);
    gdl_xiso_close(&iso);
    build();
    image[32 * SECTOR + 0x7EC] ^= 1;
    put(0, sizeof image);
    CHECK_EQ(whole(), -1);
}

#ifndef _WIN32
/* A file past 4 GB (sparse; a folder that can't hold one skips this). */
static void test_big(void)
{
    const unsigned far = 0x200000u + 35; /* a.txt's own sector in 32 bits */
    GdlXisoEntry e;
    GdlXiso iso;
    char buf[8] = "";
    FILE *f;

    build();
    entry(root, 0, 0, 20, far, 5, 0, "a.txt");
    put(0, sizeof image);
    CHECK_EQ(whole(), GDL_XISO_CUT);
    f = fopen(path, "r+b");
    if (!f || gdl_host_seek(f, (int64_t)far * SECTOR) != 0 || fwrite("a far", 1, 5, f) != 5 || fflush(f) != 0) {
        printf("xapi_xiso: no file past 4 GB here, not tested\n");
        if (f)
            fclose(f);
        return;
    }
    fclose(f);
    CHECK_EQ(gdl_xiso_open(&iso, path), 0);
    CHECK_EQ(gdl_xiso_lookup(&iso, "a.txt", &e), 0);
    CHECK(gdl_xiso_read(&iso, &e, 0, buf, 5) == 0 && memcmp(buf, "a far", 5) == 0);
    CHECK_EQ(gdl_xiso_whole(&iso), GDL_XISO_WHOLE);
    gdl_xiso_close(&iso);
}
#endif

int main(void)
{
    int r;

    test_make_root("xapi-xiso");
    snprintf(path, sizeof path, "%s/disc.xiso", test_root);
    test_bases();
    test_cut();
    test_tables();
#ifndef _WIN32
    test_big();
#endif
    r = check_result("xapi_xiso");
    if (gdl_host_remove_tree(test_root) != 0)
        fprintf(stderr, "couldn't remove %s\n", test_root);
    return r;
}
