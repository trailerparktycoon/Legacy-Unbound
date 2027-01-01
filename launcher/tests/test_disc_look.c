/* The launcher's look for the game files (launcher_core.h): when it is done
 * again, a pick kept as a whole path, and what is said of one that can't be
 * opened. argv[1] is a folder with sub/ in it (CMakeLists.txt); the image is
 * written here, a stand-in as in test_disc_pick.c. GDL_CONFIG names the
 * test's own gdl.ini. */
#include "gdl_disc_pick.h"
#include "gdl_platform.h"
#include "launcher_core.h"

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif

#define SECTOR 2048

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

/* A volume descriptor, a root folder of one name and the header of an XBE
 * of the game, US release; or just that header. */
static void stand_in(const char *path, int image)
{
    static uint8_t d[35 * SECTOR];
    uint8_t *vd = d + 32 * SECTOR, *dir = d + 33 * SECTOR, *h = d + 34 * SECTOR;
    size_t n = image ? sizeof d : SECTOR;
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
    memcpy(h, "XBEH", 4);
    w32(h + 0x104, 0x10000);
    w32(h + 0x118, 0x10178);
    w32(h + 0x178 + 8, 0x4D57000Eu);
    w32(h + 0x178 + 0xA0, 1);
    if (!f || fwrite(image ? d : h, 1, n, f) != n)
        check(0, path);
    if (f)
        fclose(f);
}

static int whole(const char *p)
{
    return p[0] == '/' || (p[0] && p[1] == ':' && p[2] == '\\') || (p[0] == '\\' && p[1] == '\\');
}

int main(int argc, char **argv)
{
    char pick[2048];
    int why = -1;

    if (argc < 2 || chdir(argv[1]) != 0) {
        fprintf(stderr, "usage: test_disc_look <folder>\n");
        return 2;
    }
    check(!lc_disc_due(1, 0, 999), "no second look within a second");
    check(lc_disc_due(0, 20, 1000), "a quick look is done again when the window is back");
    check(!lc_disc_due(0, 42000, 1000) && !lc_disc_due(0, 42000, 839999), "a look that took 42 s isn't, for 14 minutes");
    check(lc_disc_due(0, 42000, 840000), "then it is");
    check(lc_disc_due(1, 42000, 1000), "Play looks, however long the last one took");

    remove("gdl.ini");
    stand_in("My disc.iso", 1);
    gdl_config_load();
    check(!lc_disc_known(), "nothing looked for before the first question");
    check(!lc_disc_lost(&why)[0] && why == 0, "with nothing picked, no pick is missing");
    check(lc_disc_known(), "the first question looks");

    check(lc_disc_set("./My disc.iso") == GDL_DISC_OK, "an image in the current folder is taken");
    snprintf(pick, sizeof pick, "%s", gdl_setting("GDL_DISC_PATH"));
    check(whole(pick) && strstr(pick, "My disc.iso"), "and kept as a whole path");
    check(chdir("sub") == 0 && gdl_disc_check(pick) == GDL_DISC_OK, "that opens from another folder too");
    check(lc_has_disc() && !strcmp(lc_disc_where(), pick), "it is what Play uses");
    check(lc_disc_set("missing.iso") == GDL_DISC_GONE && !strcmp(gdl_setting("GDL_DISC_PATH"), pick),
          "a file that isn't there is refused, and the pick stays");

    remove("../My disc.iso");
    check(lc_has_disc(), "the window's questions don't read the files again");
    SDL_Delay(1100);
    lc_disc_again(0);
    check(!strcmp(lc_disc_lost(&why), "My disc.iso") && why == GDL_DISC_GONE, "a pick that is gone is named");
    check(!strcmp(lc_disc_help(), "My disc.iso: It can't be opened. Was it moved, or is its drive or card out?"),
          "with why, in the start screen's words");
    check(!strcmp(gdl_setting("GDL_DISC_PATH"), pick), "and stays picked");
    stand_in("../My disc.iso", 1);
    SDL_Delay(1100);
    lc_disc_again(0);
    check(!lc_disc_lost(NULL)[0] && !strcmp(lc_disc_where(), pick), "once back, it is used again");

    stand_in("default.xbe", 0);
    check(lc_disc_set(".") == GDL_DISC_OK && lc_has_disc_dir(), "the current folder itself, with the files, is taken");
    check(chdir("..") == 0 && whole(gdl_setting("GDL_DISC_PATH")) &&
              gdl_disc_check(gdl_setting("GDL_DISC_PATH")) == GDL_DISC_OK,
          "and kept as a whole path");
    check(lc_disc_set("") == GDL_DISC_OK && !lc_disc_lost(NULL)[0], "the pick forgotten");
    printf("test_disc_look: %s\n", failures ? "FAIL" : "PASS");
    return failures != 0;
}
