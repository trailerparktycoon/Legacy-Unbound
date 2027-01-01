/* Which game files are taken (gdl_disc_pick.h): an image of the game under
 * any name, an old gdl.iso first, the picked one before both; another game,
 * another region or no Xbox image never. argv[1] is a folder holding none/,
 * any/, old/ and folder/disc/ (CMakeLists.txt); the images are written here,
 * a volume descriptor, a root folder of one name and an XBE's header each. */
#include "gdl_disc_pick.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir(p, 0777)
#endif

#define SECTOR 2048
#define GAME 0x4D57000Eu

static int failures;

static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failures++;
}

static void w32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void header(uint8_t *h, uint32_t title, uint32_t region)
{
    memset(h, 0, SECTOR);
    memcpy(h, "XBEH", 4);
    w32(h + 0x104, 0x10000);
    w32(h + 0x118, 0x10178);
    w32(h + 0x178 + 8, title);
    w32(h + 0x178 + 0xA0, region);
}

static void image(const char *path, uint32_t title, uint32_t region)
{
    static uint8_t d[35 * SECTOR];
    uint8_t *vd = d + 32 * SECTOR, *dir = d + 33 * SECTOR;
    FILE *f = fopen(path, "wb");

    memset(d, 0, sizeof d);
    memcpy(vd, "MICROSOFT*XBOX*MEDIA", 20);
    memcpy(vd + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
    w32(vd + 20, 33);
    w32(vd + 24, SECTOR);
    memset(dir, 0xFF, SECTOR);
    w32(dir, 0);
    w32(dir + 4, 34);
    w32(dir + 8, SECTOR);
    dir[12] = 0;
    dir[13] = 11;
    memcpy(dir + 14, "default.xbe", 11);
    header(d + 34 * SECTOR, title, region);
    if (!f || fwrite(d, 1, sizeof d, f) != sizeof d)
        check(0, path);
    if (f)
        fclose(f);
}

static void raw(const char *path, const void *data, size_t n)
{
    FILE *f = fopen(path, "wb");

    if (!f || fwrite(data, 1, n, f) != n)
        check(0, path);
    if (f)
        fclose(f);
}

/* image()'s, with the last n bytes missing. */
static void cut_image(const char *path, size_t n)
{
    static uint8_t d[35 * SECTOR];
    FILE *f = fopen(path, "rb");
    size_t have = f ? fread(d, 1, sizeof d, f) : 0;

    if (f)
        fclose(f);
    raw(path, d, sizeof d - n);
    if (have < sizeof d - n)
        check(0, path);
}

/* path's parent is want (NULL: it is a top). */
static int parent_is(const char *path, const char *want)
{
    char p[200];

    snprintf(p, sizeof p, "%s", path);
    return want ? gdl_disc_parent(p) && !strcmp(p, want) : !gdl_disc_parent(p);
}

static void test_parent(void)
{
    check(parent_is("/games/My: Games", "/games") && parent_is("/games/a:b/c/", "/games/a:b") &&
              parent_is("/a:b", "/"),
          "up from a folder with a colon in its name");
    check(parent_is("sdmc:/switch/gdl/", "sdmc:/switch") && parent_is("sdmc:/switch", "sdmc:/") &&
              parent_is("C:/Games", "C:/"),
          "up to a drive's or a card's top");
    check(parent_is("sdmc:/", NULL) && parent_is("C:/", NULL) && parent_is("/", NULL), "nothing above a top");
}

/* A folder of 600 folders and 5 images: all of it is listed, and when there
 * is less room than that the images stay. */
static void test_big_folder(const char *top)
{
    GdlDiscEntry *e = (GdlDiscEntry *)malloc(GDL_DISC_LIST_MAX * sizeof *e);
    char dir[1000], p[1200], out[1200];
    int i, n, images = 0;

    if (!e) {
        check(0, "memory for a list");
        return;
    }
    snprintf(dir, sizeof dir, "%s/big", top);
    make_dir(dir);
    for (i = 0; i < 605; i++) {
        /* Images among them, whatever order the disk lists them in. */
        if (i % 121 == 60) {
            snprintf(p, sizeof p, "%s/Disc %d.iso", dir, i / 121);
            image(p, i / 121 == 2 ? GAME : 0x4D570001u, 1);
        } else {
            snprintf(p, sizeof p, "%s/f%03d", dir, i);
            make_dir(p);
        }
        snprintf(p, sizeof p, "%s/notes%03d.txt", dir, i);
        raw(p, "x", 1);
    }
    n = gdl_disc_list(dir, e, GDL_DISC_LIST_MAX);
    check(n == 605 && e[599].is_dir && !e[600].is_dir && !strcmp(e[604].name, "Disc 4.iso"),
          "a folder of 600 folders and 5 images is listed whole, its other files left out");
    check(gdl_disc_image_in(dir, out, sizeof out) && strstr(out, "Disc 2.iso"), "the game's image is found among them");
    n = gdl_disc_list(dir, e, 7);
    for (i = 0; i < n; i++)
        images += !e[i].is_dir;
    check(n == 7 && images == 5, "in a full list the images stay and folders go");
    n = gdl_disc_list(dir, e, 3);
    check(n == 3 && !e[0].is_dir && !e[1].is_dir && !e[2].is_dir, "a list with room for 3 is 3 images");
    free(e);
}

/* Linux only: looking at the real drives can raise a box on Windows (an
 * empty card reader) and a Mac (its privacy question). */
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__SWITCH__)
#define TEST_PLACES 1

/* Which place has path (tree before it): its index, or -1. */
static int place_at(const GdlDiscPlace *pl, int n, const char *tree, const char *path)
{
    char p[1200];
    int i;

    snprintf(p, sizeof p, "%s%s", tree, path);
    for (i = 0; i < n && strcmp(pl[i].path, p) != 0; i++)
        ;
    return i < n ? i : -1;
}

/* The places the picker starts from: the mounted cards, from a made-up table. */
static void test_places(const char *top)
{
    static GdlDiscPlace pl[24];
    int n;
    /* The ways SteamOS and the desktops mount a card or a drive. */
    static const char *const dirs[] = {
        "",           "/run",
        "/run/media", "/run/media/mmcblk0p1",
        "/run/media/mmcblk0p1/Emulation", "/run/media/mmcblk0p1/steamapps",
        "/run/media/deck", "/run/media/deck/My card",
        "/media",     "/media/user",
        "/media/user/USB", "/media/usb0",
        "/mnt",       "/mnt/games",
        "/mnt/nas",   "/mnt/plain",
        "/var",
    };
    char tree[1000], table[1100], p[1200];
    FILE *f;
    size_t i;

    snprintf(tree, sizeof tree, "%s/mounts", top);
    for (i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
        snprintf(p, sizeof p, "%s%s", tree, dirs[i]);
        make_dir(p);
    }
    snprintf(table, sizeof table, "%s/table", tree);
    if (!(f = fopen(table, "w"))) {
        check(0, table);
        return;
    }
    fprintf(f, "proc /proc proc rw 0 0\n/dev/sdf1 %s/var ext4 rw 0 0\n", tree);
    fprintf(f, "/dev/mmcblk0p1 %s/run/media/mmcblk0p1 ext4 rw,nosuid 0 0\n", tree);
    fprintf(f, "/dev/sda1 %s/run/media/deck/My\\040card exfat rw 0 0\n", tree);
    fprintf(f, "/dev/sdb1 %s/media/user/USB vfat rw 0 0\n/dev/sdc1 %s/media/usb0 fuseblk rw 0 0\n", tree, tree);
    fprintf(f, "/dev/sdd1 %s/mnt/games btrfs rw 0 0\n//nas/games %s/mnt/nas cifs rw 0 0\n", tree, tree);
    fprintf(f, "/dev/sde1 %s/mnt/gone ext4 rw 0 0\ncut off", tree);
    fclose(f);

    n = gdl_disc_mounts(table, tree, pl, 0, 24);
    check(place_at(pl, n, tree, "/run/media/mmcblk0p1") >= 0 && place_at(pl, n, tree, "/run/media/deck/My card") >= 0,
          "a Deck's card is offered, mounted either way");
    check(n > 1 && !strcmp(pl[0].label, "mmcblk0p1") && !strcmp(pl[1].label, "My card"), "a card has its own name");
    check(place_at(pl, n, tree, "/media/user/USB") >= 0 && place_at(pl, n, tree, "/media/usb0") >= 0 &&
              place_at(pl, n, tree, "/mnt/games") >= 0,
          "drives in /media and /mnt are offered");
    check(n == 5, "a card's own folders, a network share and what isn't mounted are not");
    check(gdl_disc_mounts(table, tree, pl, 0, 3) == 3, "never more places than there is room for");
    check(gdl_disc_mounts("/nonexistent/table", "", pl, 2, 24) == 2, "no table: no more places");

    /* The last place, which leads to every folder, whatever is mounted on
     * the machine the test runs on. */
    setenv("HOME", "/nonexistent", 1);
    n = gdl_disc_places(top, pl, 2);
    check(n == 2 && !strcmp(pl[0].path, top) && !strcmp(pl[1].path, "/"),
          "the game's folder is the first place, This computer never crowded out");
}
#endif

int main(int argc, char **argv)
{
    char p[1200], out[1200], any[1200], old[1200], none[1200], folder[1200], pick[1200], other[1200];
    uint8_t h[SECTOR];

    if (argc < 2) {
        fprintf(stderr, "usage: platform_disc_pick <folder>\n");
        return 2;
    }
    snprintf(none, sizeof none, "%s/none/", argv[1]);
    snprintf(any, sizeof any, "%s/any/", argv[1]);
    snprintf(old, sizeof old, "%s/old/", argv[1]);
    snprintf(folder, sizeof folder, "%s/folder/", argv[1]);

    /* What each kind of file is. */
    snprintf(other, sizeof other, "%s/none/Another game.iso", argv[1]);
    image(other, 0x4D570001u, 7);
    check(gdl_disc_check(other) == GDL_DISC_OTHER_GAME, "another game's image is refused");
    snprintf(p, sizeof p, "%s/none/pal.iso", argv[1]);
    image(p, GAME, 4);
    check(gdl_disc_check(p) == GDL_DISC_NOT_US, "a release for another region is refused");
    snprintf(p, sizeof p, "%s/none/cut.iso", argv[1]);
    image(p, GAME, 1);
    check(gdl_disc_check(p) == GDL_DISC_OK, "an image that ends with its last file is whole");
    cut_image(p, 1);
    check(gdl_disc_check(p) == GDL_DISC_CUT, "a byte less, and it is cut short, though it was whole a moment ago");
    cut_image(p, SECTOR);
    check(gdl_disc_check(p) == GDL_DISC_CUT, "cut before default.xbe is cut short too");
    check(strstr(gdl_disc_check_text(GDL_DISC_CUT), "Copy it again") != NULL, "and it says what to do");
    snprintf(p, sizeof p, "%s/none/text.iso", argv[1]);
    raw(p, "not an Xbox disc image\n", 23);
    check(gdl_disc_check(p) == GDL_DISC_NOT_XBOX, "a file that is no Xbox image is refused");
    snprintf(p, sizeof p, "%s/none/missing.iso", argv[1]);
    check(gdl_disc_check(p) == GDL_DISC_GONE, "an image that is gone is said to be");
    check(gdl_disc_check(none) == GDL_DISC_NOT_XBOX, "a folder without default.xbe is refused");
    check(gdl_disc_locate(none, "", out, sizeof out) == 0, "none of those is taken from the game's folder");

    /* Any name, with a space, next to other images. */
    snprintf(p, sizeof p, "%s/any/A another.iso", argv[1]);
    image(p, 0x4D570001u, 7);
    snprintf(p, sizeof p, "%s/any/My Disc (USA).ISO", argv[1]);
    image(p, GAME, 1);
    check(gdl_disc_check(p) == GDL_DISC_OK, "the game's image is taken");
    check(gdl_disc_locate(any, "", out, sizeof out) == 2 && strstr(out, "My Disc (USA).ISO"),
          "an image of any name next to the game is found, past another game's");

    /* An install that has gdl.iso already. */
    snprintf(p, sizeof p, "%s/old/a copy.iso", argv[1]);
    image(p, GAME, 1);
    snprintf(p, sizeof p, "%s/old/gdl.iso", argv[1]);
    image(p, GAME, 1);
    check(gdl_disc_locate(old, NULL, out, sizeof out) == 2 && strstr(out, "gdl.iso"), "gdl.iso still found, and first");

    /* The pick. */
    snprintf(pick, sizeof pick, "%s/any/My Disc (USA).ISO", argv[1]);
    check(gdl_disc_locate(old, pick, out, sizeof out) == 2 && !strcmp(out, pick), "the picked image wins over gdl.iso");
    check(gdl_disc_locate(old, other, out, sizeof out) == 2 && strstr(out, "gdl.iso"),
          "a pick that became another game's falls back");
    snprintf(p, sizeof p, "%s/none/missing.iso", argv[1]);
    check(gdl_disc_locate(old, p, out, sizeof out) == 2 && strstr(out, "gdl.iso"), "a pick that is gone falls back");
    check(gdl_disc_locate(none, p, out, sizeof out) == 0, "a pick that is gone with nothing else: none");

    /* The extracted files. */
    header(h, GAME, 1);
    snprintf(p, sizeof p, "%s/folder/disc/Default.xbe", argv[1]);
    raw(p, h, sizeof h);
    snprintf(p, sizeof p, "%s/folder/x.iso", argv[1]);
    image(p, GAME, 1);
    check(gdl_disc_locate(folder, "", out, sizeof out) == 1, "disc/ next to the game, before an image there");
    snprintf(p, sizeof p, "%s/folder/disc", argv[1]);
    check(gdl_disc_locate(old, p, out, sizeof out) == 1 && !strcmp(out, p), "a picked folder of the files is taken");

    check(gdl_disc_image_name("a.iso") && gdl_disc_image_name("a.XISO") && !gdl_disc_image_name("a.iso.txt") &&
              !gdl_disc_image_name(".iso"),
          "image names");
    check(!strcmp(gdl_disc_name("/a/b/My Disc.iso", out, sizeof out), "My Disc.iso") &&
              !strcmp(gdl_disc_name("/a/b/", out, sizeof out), "b/"),
          "a message has the file's name, not its path");
    memset(p, 'x', 47);
    memcpy(p + 47, "\xC3\xA9\xC3\xA9.iso", 9);
    check(strlen(gdl_disc_name(p, out, sizeof out)) == 50 && !strcmp(out + 47, "..."),
          "a long name is cut, not inside a letter");
    test_parent();
#ifdef TEST_PLACES
    test_places(argv[1]);
#endif
    test_big_folder(argv[1]);
    printf("%s\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
