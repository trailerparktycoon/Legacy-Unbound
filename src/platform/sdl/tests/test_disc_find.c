/* gdl_disc_probe and gdl_find_ci (src/platform/sdl/disc_find.c): a disc
 * folder holding Default.xbe, as copied from a Windows PC or the disc, is
 * found where the game looks for default.xbe. argv[1] is a folder, with
 * its trailing separator, holding disc/Default.xbe and video/disc/VIDEO_TS
 * (CMakeLists.txt). */
#include "gdl_disc_find.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failures++;
}

int main(int argc, char **argv)
{
    char dir[1200], image[1200], path[1200], want[1200];
    int found;

    if (argc < 2) {
        fprintf(stderr, "usage: platform_disc_find <folder>/\n");
        return 2;
    }
    found = gdl_disc_probe(argv[1], dir, sizeof dir, image, sizeof image);
    check(found == 1, "the disc folder found by its Default.xbe");
    snprintf(want, sizeof want, "%sdisc", argv[1]);
    check(strcmp(dir, want) == 0, "the disc folder's path");

    check(gdl_find_ci(path, sizeof path, dir, "default.xbe"), "default.xbe found as Default.xbe");
    check(strstr(path, "Default.xbe") != NULL || strstr(path, "default.xbe") != NULL, "the found name");
    check(!gdl_find_ci(path, sizeof path, dir, "default.xb"), "a shorter name not found");
    check(!gdl_find_ci(path, sizeof path, dir, "missing.xbe"), "a missing name not found");
    check(!gdl_find_ci(image, sizeof image, argv[1], "gdl.iso"), "no gdl.iso");

    /* A disc folder holding only the disc's video part (video/disc/VIDEO_TS). */
    check(!gdl_disc_video_only(dir), "a disc folder with default.xbe isn't the video part");
    snprintf(path, sizeof path, "%svideo%cdisc", argv[1], argv[1][strlen(argv[1]) - 1]);
    check(gdl_disc_video_only(path), "a disc folder holding only VIDEO_TS");
    snprintf(path, sizeof path, "%svideo", argv[1]);
    check(!gdl_disc_video_only(path), "a folder without VIDEO_TS");

    check(gdl_app_folder(path, sizeof path, "/Games/Legacy/Legacy Unbound.app/Contents/MacOS/") &&
              strcmp(path, "/Games/Legacy/") == 0, "a Mac app: the folder holding it");
    check(gdl_app_folder(path, sizeof path, "/Games/Legacy Unbound.app/Contents/MacOS") &&
              strcmp(path, "/Games/") == 0, "a Mac app, no trailing separator");
    check(!gdl_app_folder(path, sizeof path, "/Games/build/mac/"), "a build folder isn't an app");
    check(!gdl_app_folder(path, sizeof path, "/Games/Legacy/Contents/MacOS/"), "Contents/MacOS outside an app");
#ifdef __APPLE__
    check(gdl_app_folder(path, sizeof path, "/Games/Legacy/Legacy Unbound.app/Contents/Resources/") &&
              strcmp(path, "/Games/Legacy/") == 0, "a Mac app's Resources: the folder holding it");
    check(!gdl_app_folder(path, sizeof path, "/Games/Legacy/Contents/Resources/"), "Contents/Resources outside an app");
#endif

    printf(failures ? "platform_disc_find: FAIL\n" : "platform_disc_find: PASS\n");
    return failures != 0;
}
