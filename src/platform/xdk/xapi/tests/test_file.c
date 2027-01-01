/* file: path mapping and case folding, read/write/seek in the user
 * folder, and D:\ from an extracted folder ("dir") or from a tiny XDVDFS
 * image the test builds ("image"). */
#include <ctype.h>

#include "gdl_button_words.h"
#include "xdk/xapi.h"

#include "check.h"
#include "testfs.h"

#define SECTOR 2048

static unsigned char image[48 * SECTOR];

static void put32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

/* One directory entry; left and right are byte offsets (multiples of 4). */
static void entry(unsigned char *table, unsigned off, unsigned left, unsigned right, unsigned sector,
                  unsigned size, int dir, const char *name)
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

static const char readme[] = "hello from the disc";
static const char level[] = "LEVEL ONE DATA";
#define BIG 5000

/* Sector 32: volume descriptor. 33: root. 34: Data. 35: readme.txt.
 * 36-38: zeta.bin. 39: Data/Level1.Dat. 40: Data/Music/Track.wav.
 * 41: Data/Music. 47: zz.bin, two sectors of which the image has one. */
static void build_image(const char *path)
{
    static const char magic[] = "MICROSOFT*XBOX*MEDIA";
    unsigned char *vd = image + 32 * SECTOR, *root = image + 33 * SECTOR,
                  *data = image + 34 * SECTOR, *music = image + 41 * SECTOR;

    memset(image, 0, sizeof(image));
    memcpy(vd, magic, 20);
    put32(vd + 20, 33);
    put32(vd + 24, SECTOR);
    memcpy(vd + 0x7EC, magic, 20);

    /* Root, sorted: readme.txt, with Data on its left and zeta.bin on its
     * right. */
    memset(root, 0xFF, SECTOR);
    entry(root, 0, 24, 44, 35, sizeof(readme) - 1, 0, "readme.txt");
    entry(root, 24, 0, 0, 34, SECTOR, 1, "Data");
    entry(root, 44, 0, 68, 36, BIG, 0, "zeta.bin");
    entry(root, 68, 0, 0, 47, 2 * SECTOR, 0, "zz.bin");
    /* Data, deliberately out of order (Music on the left of Level1.Dat),
     * so the binary search misses and the full walk has to find it. */
    memset(data, 0xFF, SECTOR);
    entry(data, 0, 28, 0, 39, sizeof(level) - 1, 0, "Level1.Dat");
    entry(data, 28, 0, 0, 41, SECTOR, 1, "Music");
    memset(music, 0xFF, SECTOR);
    entry(music, 0, 0, 0, 40, 4, 0, "Track.wav");

    memcpy(image + 35 * SECTOR, readme, sizeof(readme) - 1);
    for (int i = 0; i < BIG; i++)
        image[36 * SECTOR + i] = (unsigned char)(i * 7);
    memcpy(image + 39 * SECTOR, level, sizeof(level) - 1);
    memcpy(image + 40 * SECTOR, "RIFF", 4);
    test_write(path, image, sizeof(image));
}

static void build_dir(const char *root)
{
    char p[GDL_PATH_MAX];
    static unsigned char big[BIG];

    snprintf(p, sizeof(p), "%s/Data/Music", root);
    gdl_host_mkdirs(p);
    snprintf(p, sizeof(p), "%s/readme.txt", root);
    test_write(p, readme, sizeof(readme) - 1);
    snprintf(p, sizeof(p), "%s/Data/Level1.Dat", root);
    test_write(p, level, sizeof(level) - 1);
    snprintf(p, sizeof(p), "%s/Data/Music/Track.wav", root);
    test_write(p, "RIFF", 4);
    for (int i = 0; i < BIG; i++)
        big[i] = (unsigned char)(i * 7);
    snprintf(p, sizeof(p), "%s/zeta.bin", root);
    test_write(p, big, BIG);
}

static HANDLE open_read(const char *path)
{
    return CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                       FILE_ATTRIBUTE_NORMAL, NULL);
}

static void test_user_folder(void)
{
    GdlPath gp;
    char want[GDL_PATH_MAX], buf[64];
    unsigned char data[32];
    DWORD n;
    HANDLE h;
    LONG high;

    /* Mapping: T:\, U:\ and Z:\ are folders in the user folder. */
    CHECK_EQ(gdl_xapi_resolve("T:\\GameOptions.opt", &gp), 0);
    snprintf(want, sizeof(want), "%s/user/T/GameOptions.opt", test_root);
    CHECK(strcmp(gp.host_path, want) == 0);
    CHECK(!gp.disc && gp.drive == 'T' && gp.kind == GDL_PATH_HOST);
    CHECK_EQ(gdl_xapi_resolve("u:/a/./b/..\\c", &gp), 0);
    snprintf(want, sizeof(want), "%s/user/U/a/c", test_root);
    CHECK(strcmp(gp.host_path, want) == 0);
    CHECK_EQ(gdl_xapi_resolve("Z:\\", &gp), 0);
    snprintf(want, sizeof(want), "%s/user/Z", test_root);
    CHECK(strcmp(gp.host_path, want) == 0);
    CHECK(gdl_host_is_dir(want));

    /* Missing, then made by OPEN_ALWAYS, as the game opens its options. */
    h = CreateFileA("T:\\GameOptions.opt", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING,
                    0x10000080, NULL);
    CHECK(h == INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_FILE_NOT_FOUND);
    h = CreateFileA("T:\\GameOptions.opt", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS,
                    0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_SUCCESS);
    for (int i = 0; i < 32; i++)
        data[i] = (unsigned char)(0xA0 + i);
    CHECK(WriteFile(h, data, 32, &n, NULL) && n == 32);
    CHECK_EQ(GetFileSize(h, NULL), 32);
    CHECK_EQ(SetFilePointer(h, 4, NULL, FILE_BEGIN), 4);
    CHECK(ReadFile(h, buf, 4, &n, NULL) && n == 4);
    CHECK(memcmp(buf, data + 4, 4) == 0);
    CHECK_EQ(SetFilePointer(h, -2, NULL, FILE_END), 30);
    CHECK(ReadFile(h, buf, 10, &n, NULL) && n == 2); /* short read at the end */
    CHECK(ReadFile(h, buf, 10, &n, NULL) && n == 0); /* end of file is success */
    CHECK_EQ(SetFilePointer(h, -40, NULL, FILE_CURRENT), INVALID_SET_FILE_POINTER);
    CHECK_EQ(GetLastError(), ERROR_NEGATIVE_SEEK);
    high = 0;
    CHECK_EQ(SetFilePointer(h, 36, &high, FILE_BEGIN), 36);
    CHECK(WriteFile(h, "Z", 1, &n, NULL) && n == 1); /* past the end: zeros fill */
    CHECK_EQ(GetFileSize(h, NULL), 37);
    CHECK(CloseHandle(h));
    CHECK(!CloseHandle(h));
    CHECK_EQ(GetLastError(), ERROR_INVALID_HANDLE);

    /* Case-insensitive names; OPEN_ALWAYS doesn't truncate. */
    h = CreateFileA("t:\\GAMEOPTIONS.OPT", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS,
                    0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_ALREADY_EXISTS);
    CHECK(WriteFile(h, "abc", 3, &n, NULL));
    CHECK_EQ(GetFileSize(h, NULL), 37);
    SetFilePointer(h, 32, NULL, FILE_BEGIN);
    CHECK(ReadFile(h, buf, 5, &n, NULL) && n == 5);
    CHECK(memcmp(buf, "\0\0\0\0Z", 5) == 0);
    CloseHandle(h);
    h = open_read("T:\\gameoptions.opt");
    CHECK(ReadFile(h, buf, 4, &n, NULL) && n == 4 && memcmp(buf, "abc\xA3", 4) == 0);
    CHECK(!WriteFile(h, "x", 1, &n, NULL)); /* opened read-only */
    CloseHandle(h);

    /* Crash-safe saves: writes go to a copy until the close, which keeps
     * the version before as .bak; a save lost between the renames comes
     * back from it. */
    snprintf(want, sizeof(want), "%s/user/T/GameOptions.opt", test_root);
    {
        char bak[GDL_PATH_MAX + 8], tmp[GDL_PATH_MAX + 8];
        HANDLE r;
        snprintf(bak, sizeof(bak), "%s.bak", want);
        snprintf(tmp, sizeof(tmp), "%s.tmp", want);
        h = CreateFileA("T:\\GameOptions.opt", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS,
                        0x10000080, NULL);
        CHECK(h != INVALID_HANDLE_VALUE);
        CHECK(WriteFile(h, "new", 3, &n, NULL));
        CHECK(gdl_host_is_file(tmp)); /* the working copy */
        r = open_read("T:\\GameOptions.opt"); /* the file itself: not yet */
        CHECK(ReadFile(r, buf, 3, &n, NULL) && n == 3 && memcmp(buf, "abc", 3) == 0);
        CloseHandle(r);
        CHECK(CloseHandle(h));
        CHECK(!gdl_host_is_file(tmp));
        CHECK(gdl_host_is_file(bak));
        h = open_read("T:\\GameOptions.opt");
        CHECK(ReadFile(h, buf, 4, &n, NULL) && n == 4 && memcmp(buf, "new\xA3", 4) == 0);
        CHECK_EQ(GetFileSize(h, NULL), 37);
        CloseHandle(h);
        /* Lost mid-commit: the backup (the "abc" version) comes back. The
         * next run would find it so; this one has the file's bytes kept
         * from the read above until a save changes (file.c, save_cache). */
        remove(want);
        gdl_xapi_saves_changed();
        h = open_read("T:\\GameOptions.opt");
        CHECK(h != INVALID_HANDLE_VALUE);
        CHECK(ReadFile(h, buf, 3, &n, NULL) && n == 3 && memcmp(buf, "abc", 3) == 0);
        CloseHandle(h);
    }

    /* A folder made with one case is found with another. */
    CHECK_EQ(gdl_xapi_resolve("U:\\Save0", &gp), 0);
    gdl_host_mkdir(gp.host_path);
    h = CreateFileA("U:\\SAVE0\\Game.xsv", GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CloseHandle(h);
    snprintf(want, sizeof(want), "%s/user/U/Save0/Game.xsv", test_root);
    CHECK(gdl_host_is_file(want));
    CHECK(CreateFileA("u:\\save0\\game.XSV", GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL) ==
          INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_FILE_EXISTS);
    h = CreateFileA("u:\\save0\\game.XSV", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    CHECK_EQ(GetLastError(), ERROR_ALREADY_EXISTS);
    CloseHandle(h);

    /* No folder on the way: path not found. fopen maps the same way. */
    CHECK(CreateFileA("U:\\nowhere\\x", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL) ==
          INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_PATH_NOT_FOUND);
    {
        FILE *f = gdl_fopen("Z:\\cache.tmp", "wb");
        CHECK(f != NULL);
        if (f)
            fclose(f);
        snprintf(want, sizeof(want), "%s/user/Z/cache.tmp", test_root);
        CHECK(gdl_host_is_file(want));
    }
}

/* gdl_xiso_list's names into a "|a|b/|" string, folders with a '/'. */
static int list_names(const char *name, const GdlXisoEntry *e, void *ctx)
{
    char *seen = (char *)ctx;
    size_t n = strlen(seen);
    if (!*seen)
        seen[n++] = '|';
    snprintf(seen + n, 256 - n, "%s%s|", name, (e->attributes & GDL_XISO_ATTR_DIRECTORY) ? "/" : "");
    return 0;
}

static void test_disc(int from_image)
{
    char buf[BIG + 16];
    DWORD n;
    HANDLE h;

    h = open_read("D:\\README.TXT");
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK_EQ(GetFileSize(h, NULL), sizeof(readme) - 1);
    CHECK(ReadFile(h, buf, sizeof(buf), &n, NULL) && n == sizeof(readme) - 1);
    CHECK(memcmp(buf, readme, n) == 0);
    CloseHandle(h);

    /* Relative paths are D:\; any case; the out-of-order folder. */
    h = open_read("data\\level1.DAT");
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(ReadFile(h, buf, sizeof(buf), &n, NULL) && n == sizeof(level) - 1);
    CHECK(memcmp(buf, level, n) == 0);
    CloseHandle(h);
    h = open_read("d:/DATA/music/TRACK.WAV");
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(ReadFile(h, buf, 8, &n, NULL) && n == 4 && memcmp(buf, "RIFF", 4) == 0);
    CloseHandle(h);

    /* Across sectors, with seeks. */
    h = open_read("D:\\zeta.bin");
    CHECK_EQ(GetFileSize(h, NULL), BIG);
    CHECK_EQ(SetFilePointer(h, 2047, NULL, FILE_BEGIN), 2047);
    CHECK(ReadFile(h, buf, 3, &n, NULL) && n == 3);
    CHECK_EQ((unsigned char)buf[0], (unsigned char)(2047 * 7));
    CHECK_EQ((unsigned char)buf[2], (unsigned char)(2049 * 7));
    SetFilePointer(h, -1, NULL, FILE_END);
    CHECK(ReadFile(h, buf, 3, &n, NULL) && n == 1);
    CHECK_EQ((unsigned char)buf[0], (unsigned char)((BIG - 1) * 7));
    CloseHandle(h);

    /* Read-only, and nothing new can be made. */
    CHECK(CreateFileA("D:\\readme.txt", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0,
                      NULL) == INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_ACCESS_DENIED);
    CHECK(CreateFileA("D:\\new.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL) ==
          INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_ACCESS_DENIED);
    CHECK(open_read("D:\\missing.txt") == INVALID_HANDLE_VALUE);
    CHECK_EQ(GetLastError(), ERROR_FILE_NOT_FOUND);
    CHECK(open_read("D:\\Data") == INVALID_HANDLE_VALUE); /* a folder */
    CHECK(gdl_fopen("D:\\readme.txt", "wb") == NULL);

    /* fopen for fakeps2: the real file, or a copy out of the image. */
    {
        FILE *f = gdl_fopen("D:\\Data\\Level1.Dat", "rb");
        CHECK(f != NULL);
        if (f) {
            CHECK_EQ(fread(buf, 1, sizeof(buf), f), sizeof(level) - 1);
            CHECK(memcmp(buf, level, sizeof(level) - 1) == 0);
            fclose(f);
        }
        /* All of a longer one, its length and its last byte, as xbe.c reads
         * default.xbe. */
        f = gdl_fopen("D:\\zeta.bin", "rb");
        CHECK(f != NULL);
        if (f) {
            static unsigned char all[BIG + 1];
            int same = 1;
            CHECK_EQ(fseek(f, 0, SEEK_END), 0);
            CHECK_EQ(ftell(f), BIG);
            CHECK_EQ(fseek(f, 0, SEEK_SET), 0);
            CHECK_EQ(fread(all, 1, sizeof(all), f), BIG);
            CHECK(feof(f));
            for (int i = 0; i < BIG; i++)
                same &= all[i] == (unsigned char)(i * 7);
            CHECK(same);
            CHECK_EQ(fseek(f, -1, SEEK_END), 0);
            CHECK_EQ(fgetc(f), (unsigned char)((BIG - 1) * 7));
            fclose(f);
        }
    }

    if (from_image) {
        GdlXiso *iso = gdl_xapi_disc_image();
        GdlXisoEntry e;

        CHECK(iso != NULL);
        if (iso) {
            CHECK_EQ(iso->base, 0);
            CHECK_EQ(gdl_xiso_lookup(iso, "", &e), 0);
            CHECK(e.attributes & GDL_XISO_ATTR_DIRECTORY);
            CHECK_EQ(gdl_xiso_lookup(iso, "DATA", &e), 0);
            CHECK_EQ(e.sector, 34);
            CHECK(e.attributes & GDL_XISO_ATTR_DIRECTORY);
            CHECK_EQ(gdl_xiso_lookup(iso, "Data\\Music\\track.wav", &e), 0);
            CHECK_EQ(e.size, 4);
            CHECK(gdl_xiso_lookup(iso, "readme.txt\\x", &e) != 0); /* not a folder */
            CHECK(gdl_xiso_lookup(iso, "Dat", &e) != 0);
            CHECK(gdl_xiso_lookup(iso, "Datas", &e) != 0);

            /* Listing a folder and reading a file (the HD textures' walk). */
            CHECK_EQ(gdl_xiso_lookup(iso, "Data", &e), 0);
            {
                char seen[256] = "";
                CHECK_EQ(gdl_xiso_list(iso, &e, list_names, seen), 0);
                CHECK(strstr(seen, "|Level1.Dat|") != NULL);
                CHECK(strstr(seen, "|Music/|") != NULL);
            }
            CHECK_EQ(gdl_xiso_lookup(iso, "Data\\Level1.Dat", &e), 0);
            CHECK(gdl_xiso_list(iso, &e, list_names, NULL) != 0); /* not a folder */
            CHECK_EQ(gdl_xiso_read(iso, &e, 0, buf, sizeof(level) - 1), 0);
            CHECK(memcmp(buf, level, sizeof(level) - 1) == 0);
            CHECK_EQ(gdl_xiso_read(iso, &e, 1, buf, sizeof(level) - 2), 0);
            CHECK(memcmp(buf, level + 1, sizeof(level) - 2) == 0);
            CHECK(gdl_xiso_read(iso, &e, 1, buf, sizeof(level) - 1) != 0); /* past the end */
        }

        /* A file the image has only the start of isn't opened: the game
         * takes what it reads for all of it. */
        CHECK(gdl_fopen("D:\\zz.bin", "rb") == NULL);
    }
}

/* START as the Switch's + (PLUS) in the game's text (gdl_button_words.h). */
static uint8_t fake_xbe[0x100];

static uint8_t *fake_at(void *ctx, uint32_t va, uint32_t n)
{
    (void)ctx;
    if (va < 0x00117400 || va - 0x00117400 + n > sizeof(fake_xbe))
        return NULL;
    return fake_xbe + (va - 0x00117400);
}

static uint8_t fake_save[0x40];

static uint8_t *save_at(void *ctx, uint32_t va, uint32_t n)
{
    (void)ctx;
    if (va < 0x00126190 || va - 0x00126190 + n > sizeof(fake_save))
        return NULL;
    return fake_save + (va - 0x00126190);
}

static void test_platform_words(void)
{
    memset(fake_save, 0, sizeof(fake_save));
    memcpy(fake_save + 0x0C, "Xbox", 5);      /* 0x0012619C, 8 bytes of room */
    memcpy(fake_save + 0x14, "HardDisk", 9);  /* 0x001261A4 */
#ifdef __SWITCH__
    CHECK_EQ(gdl_platform_words_xbe(save_at, NULL), 2);
    CHECK(memcmp(fake_save + 0x0C, "Switch\0\0", 8) == 0);
    CHECK(memcmp(fake_save + 0x14, "SD Card\0", 8) == 0);
#elif defined(__ANDROID__)
    /* "The device storage will now be accessed", not the PC's HardDisk. */
    CHECK_EQ(gdl_platform_words_xbe(save_at, NULL), 2);
    CHECK(memcmp(fake_save + 0x0C, "device\0\0", 8) == 0);
    CHECK(memcmp(fake_save + 0x14, "storage\0", 8) == 0);
#else
    CHECK_EQ(gdl_platform_words_xbe(save_at, NULL), 1);
#ifdef __APPLE__
    CHECK(memcmp(fake_save + 0x0C, "Mac\0\0\0\0\0", 8) == 0);
#else
    CHECK(memcmp(fake_save + 0x0C, "PC\0\0\0\0\0\0", 8) == 0);
#endif
    CHECK(memcmp(fake_save + 0x14, "HardDisk", 9) == 0);
#endif
    CHECK_EQ(gdl_platform_words_xbe(save_at, NULL), 0);

    /* A string where the padding should be: left alone. */
    memset(fake_save, 0, sizeof(fake_save));
    memcpy(fake_save + 0x0C, "Xbox\0ab", 8);
    CHECK_EQ(gdl_platform_words_xbe(save_at, NULL), 0);
    CHECK(memcmp(fake_save + 0x0C, "Xbox\0ab", 8) == 0);
}

static void test_words(int from_image)
{
    static const char text[] = "PRESS THE START BUTTON\0START/PAUSE MENU   \0START\0ATTSTART x\0START_FX y";
    static const char want[] = "PRESS THE PLUS BUTTON\0\0PLUS/PAUSE MENU   \0\0START\0ATTSTART x\0START_FX y";
    char buf[sizeof(text)];

    memcpy(buf, text, sizeof(text));
    /* Whole words in strings with a space; a bare name (no space) stays. */
    CHECK_EQ(gdl_button_words_text(buf, sizeof(buf)), 2);
    CHECK(memcmp(buf, want, sizeof(want)) == 0);
    CHECK(gdl_button_words_is_text_file("D:\\text\\english.rom"));
    CHECK(gdl_button_words_is_text_file("SCROLL_E.ROM"));
    CHECK(!gdl_button_words_is_text_file("D:\\readme.txt"));

    /* The XBE's strings only where they hold the words expected. */
    memset(fake_xbe, 0, sizeof(fake_xbe));
    memcpy(fake_xbe + 0x68, "Press START", 12);
    CHECK_EQ(gdl_button_words_xbe(fake_at, NULL), 1);
    CHECK(memcmp(fake_xbe + 0x68, "Press PLUS\0", 12) == 0);
    CHECK_EQ(gdl_button_words_xbe(fake_at, NULL), 0);

    /* gdl_fopen hands a .ROM over rewritten, only with the Switch words on. */
    if (!from_image) {
        char p[GDL_PATH_MAX], got[64];
        FILE *f;
        snprintf(p, sizeof(p), "%s/disc/text.rom", test_root);
        /* The name as the game asks for it (TEXT.ROM): the disc folder was
         * listed and cached earlier in this test, so a lower-case file
         * written now is found only where the file system ignores case. */
        for (char *c = strrchr(p, '/') + 1; *c; c++)
            *c = (char)toupper((unsigned char)*c);
        test_write(p, "Press START\0x", 13);
        gdl_button_words_set(0);
        f = gdl_fopen("D:\\TEXT.ROM", "rb");
        CHECK(f && fread(got, 1, sizeof(got), f) == 13 && memcmp(got, "Press START\0x", 13) == 0);
        if (f)
            fclose(f);
        gdl_button_words_set(1);
        f = gdl_fopen("D:\\TEXT.ROM", "rb");
        CHECK(f && fread(got, 1, sizeof(got), f) == 13 && memcmp(got, "Press PLUS\0\0x", 13) == 0);
        if (f)
            fclose(f);
        f = gdl_fopen("D:\\readme.txt", "rb");
        CHECK(f && fread(got, 1, sizeof(got), f) == sizeof(readme) - 1);
        if (f)
            fclose(f);
        gdl_button_words_set(0);
    }
}

int main(int argc, char **argv)
{
    char p[GDL_PATH_MAX];
    int from_image = argc > 1 && strcmp(argv[1], "image") == 0;
    int r;

    test_make_root(from_image ? "xapi-file-image" : "xapi-file-dir");
    snprintf(p, sizeof(p), "%s/user", test_root);
    test_setenv("GDL_USER_DIR", p);
    if (from_image) {
        snprintf(p, sizeof(p), "%s/disc.xiso", test_root);
        build_image(p);
        test_setenv("GDL_DISC_IMAGE", p);
        test_setenv("GDL_DISC_DIR", "");
    } else {
        snprintf(p, sizeof(p), "%s/disc", test_root);
        build_dir(p);
        test_setenv("GDL_DISC_DIR", p);
        test_setenv("GDL_DISC_IMAGE", "");
    }
    test_user_folder();
    test_disc(from_image);
    test_words(from_image);
    test_platform_words();
    r = check_result(from_image ? "xapi_file_image" : "xapi_file_dir");
    {
        /* Close the shared image before removing it (Windows). */
        GdlXiso *iso = gdl_xapi_disc_image();
        if (iso)
            gdl_xiso_close(iso);
    }
    if (gdl_host_remove_tree(test_root) != 0)
        fprintf(stderr, "couldn't remove %s\n", test_root);
    return r;
}
