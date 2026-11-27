/* Entry point: opens the platform layer, then runs the game where gdl
 * links it (GDL_GAME: the Switch, src/game/entry.c), or empty frames
 * elsewhere (the PC runs the game through the boot path). */
#include "gdl_net.h"
#include "gdl_platform.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef GDL_GAME
#include "gdl_update.h"
int gdl_game_main(int argc, char **argv);
void gdl_start_screen(void); /* src/game/net_screen.c */
#ifdef __SWITCH__
void gdl_nx_cpu_boost(void); /* src/platform/switch/nx_cpu.c */
/* argv[0]: this NRO on the SD card, which an update replaces
 * (src/game/net_screen.c, docs/updater.md). */
const char *gdl_nx_self;
#endif
#endif

#if defined(GDL_GAME) && !defined(__SWITCH__)
static int file_there(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

static void put_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

/* An install keeps the game next to gdl.exe, as the Switch keeps it in
 * sdmc:/switch/gdl (src/platform/switch/nx_init.c): the files extracted
 * from the player's disc in disc/, or their disc image as gdl.iso.
 * GDL_DISC_DIR or GDL_DISC_IMAGE (the launcher sets one) win. */
static void find_disc(void)
{
    const char *dir = getenv("GDL_DISC_DIR"), *img = getenv("GDL_DISC_IMAGE");
    char *base, path[1200];

    if ((dir && *dir) || (img && *img) || !(base = SDL_GetBasePath()))
        return;
    snprintf(path, sizeof path, "%sdisc%cdefault.xbe", base, base[strlen(base) - 1]);
    if (file_there(path)) {
        snprintf(path, sizeof path, "%sdisc", base);
        put_env("GDL_DISC_DIR", path);
    } else {
        snprintf(path, sizeof path, "%sgdl.iso", base);
        if (file_there(path))
            put_env("GDL_DISC_IMAGE", path);
    }
    SDL_free(base);
}
#endif

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
#if defined(GDL_GAME) && defined(__SWITCH__)
    gdl_nx_self = argc > 0 ? argv[0] : NULL;
#endif
#ifdef __SWITCH__
    /* GDL_NAME=value arguments (nxlink passes them after the NRO) win over
     * env.txt, as gdlrc.nro's do (src/recomp/rc_host.c), so a test run
     * needn't touch the player's env.txt. */
    for (int i = 1; i < argc; i++) {
        char *eq = argv[i] ? strchr(argv[i], '=') : NULL;
        if (eq && strncmp(argv[i], "GDL_", 4) == 0) {
            *eq = 0;
            setenv(argv[i], eq + 1, 1);
            *eq = '=';
        }
    }
#endif
    SDL_SetMainReady();
#if defined(GDL_GAME) && !defined(__SWITCH__)
    find_disc();
#endif
#ifdef GDL_GAME
    /* The build's version (GDL_VERSION, docs/updater.md). */
    printf("gdl: version %s\n", gdl_version());
#endif
    gdl_config_load();
    if (gdl_platform_init() != 0)
        return 1;
#if defined(GDL_GAME) && defined(__SWITCH__)
    gdl_nx_cpu_boost();
#endif
    /* GDL_FRAME_US=34000: the fixed clock at netplay's step without a
     * session, for a reference run to compare one with. */
    if (getenv("GDL_FRAME_US"))
        gdl_clock_set_frame_us(strtoull(getenv("GDL_FRAME_US"), NULL, 10));
    /* The start screen (Play, or a LAN game to host or join) and GDL_NET's
     * lobby, before the game's first frame (docs/netplay.md). */
#ifdef GDL_GAME
    gdl_start_screen();
#else
    gdl_net_start();
#endif
#ifdef GDL_GAME
    {
        /* The game's own main loop; a function it reaches without C stops
         * it from its stub (src/game/stub_log.c). */
        static char *game_argv[] = {"gdl", NULL};
        int rc;
        printf("gdl: starting the game\n");
        fflush(stdout);
        rc = gdl_game_main(1, game_argv);
        printf("gdl: the game returned %d after %llu frames\n", rc,
               (unsigned long long)gdl_clock_frame());
        gdl_platform_shutdown();
        return rc;
    }
#else
    while (gdl_platform_poll()) {
        gdl_platform_end_frame();
        if (gdl_config.max_frames && gdl_clock_frame() >= (uint64_t)gdl_config.max_frames)
            break;
    }
    /* ctest and ci.py read this line; the pointer size shows the Win32
     * reference build really is 32-bit. */
    printf("gdl: %llu frames, clock %llu us%s, %u-bit\n", (unsigned long long)gdl_clock_frame(),
           (unsigned long long)gdl_clock_us(), gdl_config.fixed_clock ? " (fixed)" : "",
           (unsigned)(sizeof(void *) * 8));
    gdl_platform_shutdown();
    return 0;
#endif
}
