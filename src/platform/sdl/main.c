/* Entry point: opens the platform layer, then runs the game where gdl
 * links it (GDL_GAME: the Switch, src/game/entry.c), or empty frames
 * elsewhere (the PC runs the game through the boot path). */
#include "gdl_loadstats.h"
#include "gdl_net.h"
#include "gdl_own_path.h"
#include "gdl_platform.h"
#include "gdl_rt.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(GDL_GAME) && defined(__APPLE__)
#include <mach/mach.h>
#include <mach/mach_vm.h>
#endif
#ifdef __ANDROID__
#include <fcntl.h>
#include <unistd.h>
#endif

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

#ifdef GDL_GAME
/* This run's arguments, for starting the game again at its start screen
 * after a netplay session (src/game/net_title.c). */
int gdl_main_argc;
char **gdl_main_argv;
#endif

#ifdef GDL_GAME
#include "gdl_disc_find.h"
#include "gdl_disc_pick.h"
#ifdef __SWITCH__
#include "../switch/nx_platform.h"
#endif

void gdl_xapi_disc_changed(void); /* src/platform/xdk/xapi/file.c */
const char *gdl_game_disc_base(void);
void gdl_game_disc_use(const char *path);

/* "" takes the variable away. */
static void put_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    if (*value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

#ifdef __ANDROID__
/* The live copy's symbol table (src/game/canon.c, docs/livecopy.md) is an
 * asset in the APK, which canon.c can't open with fopen: copied to the
 * files folder as canon-table.txt (not gdl.canon, which SDL would find
 * there before the asset next time) on each start, so it is always this
 * build's. GDL_CANON_TABLE wins. */
static void android_canon_table(const char *dir)
{
    const char *e = getenv("GDL_CANON_TABLE");
    SDL_RWops *in;
    FILE *out;
    static char buf[65536];
    char path[1100];
    size_t n;
    int ok = 1;

    if ((e && *e) || !dir)
        return;
    snprintf(path, sizeof path, "%s/canon-table.txt", dir);
    remove(path);
    in = SDL_RWFromFile("gdl.canon", "rb");
    if (!in) {
        printf("gdl: canon: no gdl.canon in the APK\n");
        return;
    }
    out = fopen(path, "wb");
    if (!out) {
        printf("gdl: canon: can't write %s\n", path);
        SDL_RWclose(in);
        return;
    }
    while ((n = SDL_RWread(in, buf, 1, sizeof buf)) > 0)
        ok &= fwrite(buf, 1, n, out) == n;
    SDL_RWclose(in);
    if (fclose(out) != 0 || !ok) {
        printf("gdl: canon: can't write %s\n", path);
        remove(path);
        return;
    }
    put_env("GDL_CANON_TABLE", path);
    printf("gdl: canon: the APK's gdl.canon in %s\n", path);
}
#endif

/* The game's folder, with its trailing separator: where an install's own
 * game files are. On a Mac the folder holding the app; on the Switch
 * sdmc:/switch/gdl; on Android the app's external files folder
 * (Android/data/<package>/files), which adb can write. "" when unknown. */
const char *gdl_game_disc_base(void)
{
    static char dir[1200];

    if (dir[0])
        return dir;
#if defined(__SWITCH__)
    snprintf(dir, sizeof dir, "%s/", gdl_nx_dir);
#elif defined(__ANDROID__)
    {
        const char *ext = SDL_AndroidGetExternalStoragePath();
        if (ext)
            snprintf(dir, sizeof dir, "%s/", ext);
    }
#else
    {
        char *base = gdl_base_path();
        if (base && !gdl_app_folder(dir, sizeof dir, base))
            snprintf(dir, sizeof dir, "%s", base);
        SDL_free(base);
    }
#endif
    return dir;
}

/* The game plays from path (a disc image or a folder) from here on; before
 * the game has read any of its data (the start screen's Game files page). */
void gdl_game_disc_use(const char *path)
{
    int folder = gdl_disc_is_folder(path);

    put_env("GDL_DISC_DIR", folder ? path : "");
    put_env("GDL_DISC_IMAGE", folder ? "" : path);
    gdl_xapi_disc_changed();
}

/* GDL_DISC_IMAGE or GDL_DISC_DIR when the player set it outside the game
 * (the Switch's env.txt, a launch option): it wins over a pick again at
 * every start. NULL when not: the launcher's follows the pick, and so does
 * the one a run hands on when it starts again (net_title.c). */
static const char *disc_env;

const char *gdl_game_disc_env(void)
{
    return disc_env;
}

/* The player's game files (include/gdl_disc_pick.h): the ones they picked,
 * else disc/ or a disc image of any name in the game's folder. GDL_DISC_DIR
 * or GDL_DISC_IMAGE (the launcher sets one) win. After gdl_config_load,
 * which reads the pick. */
static void find_disc(void)
{
    const char *dir = getenv("GDL_DISC_DIR"), *img = getenv("GDL_DISC_IMAGE"), *base = gdl_game_disc_base();
    char path[1200];
    int found;

    if ((dir && *dir) || (img && *img)) {
        if (!getenv("GDL_FROM_LAUNCHER") && !getenv("GDL_RESTARTED"))
            disc_env = img && *img ? "GDL_DISC_IMAGE" : "GDL_DISC_DIR";
        return;
    }
    if (!*base)
        return;
    found = gdl_disc_locate(base, gdl_setting("GDL_DISC_PATH"), path, sizeof path);
    printf("gdl: disc: %s\n", found ? path : "none found");
    if (found) {
        gdl_game_disc_use(path);
        return;
    }
    snprintf(path, sizeof path, "%sdisc", base);
    if (gdl_disc_video_only(path))
        put_env("GDL_DISC_VIDEO_ONLY", "1"); /* the Game files page says why */
}

#ifdef __ANDROID__
/* Android (docs/android.md): run files (the log, exit-state.txt, crash
 * reports) go in the app's internal files folder, the working folder from
 * here, with gdl.ini and the saves (SDL's pref path there). */
static void android_files(void)
{
    const char *in = SDL_AndroidGetInternalStoragePath();
    const char *log = getenv("GDL_LOG"), *again = getenv("GDL_RESTARTED");
    if (in && chdir(in) != 0)
        fprintf(stderr, "gdl: can't work in %s\n", in);
    /* Nothing reads an app's stdout: the log goes to GDL_LOG, else
     * gdl.log there (adb shell run-as <package> cat files/gdl.log).
     * Started again after a netplay session (net_title.c), it goes on.
     * Opened apart and put over fds 1 and 2 with dup2, which swaps
     * each in one step: freopen closes fd 1 first, and Android's own
     * threads, already running, now and then took the free fd 1 for a
     * unique_fd, and freopen's dup3 over it then aborted ("fdsan:
     * failed to exchange ownership of file descriptor: fd 1 is owned
     * by unique_fd"), about one start in 40. */
    {
        int fd = open(log && *log ? log : "gdl.log",
                      O_WRONLY | O_CREAT | O_CLOEXEC | (again && *again ? O_APPEND : O_TRUNC), 0666);
        if (fd >= 0) {
            fflush(stdout);
            fflush(stderr);
            dup2(fd, STDOUT_FILENO);
            dup2(fd, STDERR_FILENO);
            close(fd);
            setvbuf(stdout, NULL, _IONBF, 0);
            setvbuf(stderr, NULL, _IONBF, 0);
        }
    }
    android_canon_table(in);
}
#endif
#endif

#ifdef __ANDROID__
/* Registered before anything else, so it runs after every exit handler of
 * the game's and before the static destructors of the libraries loaded
 * before it: those include Android's UI renderer, whose thread still runs
 * and aborted on a mutex they had destroyed ("FORTIFY:
 * pthread_mutex_lock called on a destroyed mutex", SIGABRT in hwuiTask0)
 * on every exit, logged as a crash. The game's files are written by then;
 * the exit status isn't kept (exit-state.txt says why it stopped). */
static void android_quick_exit(void)
{
    fflush(NULL);
    _exit(0);
}

/* That alone still lost about one exit in three to the same abort, most
 * often when starting again after netplay (the activity pauses, so hwui's
 * task threads are busy): exit runs every exit handler newest first, and
 * the static destructors of libraries loaded after main registered
 * android_quick_exit ran before
 * it, destroying a mutex hwuiTask0 then took. Every exit in libmain.so
 * (the game's Quit below, net_title.c's start again) comes here instead
 * (-Wl,--wrap=exit, CMakeLists.txt), which runs only the handlers
 * libmain.so registered (the game's own: its files, the goodbye to the
 * session, SDL's shutdown), newest first; the last of them is
 * android_quick_exit. */
extern void *__dso_handle;
void __cxa_finalize(void *dso);
void __wrap_exit(int code);

void __wrap_exit(int code)
{
    (void)code;
    gdl_rt_stop(); /* before any exit handler (rt.c) */
    __cxa_finalize(&__dso_handle);
    android_quick_exit();
}
#endif

#if defined(GDL_GAME) && defined(__APPLE__)
/* The Mac keeps the game's memory above 1 TB, as Linux and Windows do
 * (src/game/canon.c, local_heap): the program is linked there
 * (CMakeLists.txt), and here every free range between 4 GB and 1 TB is
 * taken, inaccessible, before the game allocates anything, so the pool
 * and every later heap or mapping lands above it. Below that, a pair of
 * small ints side by side reads as an address in the game's memory, and
 * which pairs did would change from run to run with where things loaded,
 * so two Macs' images of the same game would differ. */
static void mac_memory_high(void)
{
    mach_vm_address_t at = 1ull << 32, end = 1ull << 40;
    unsigned taken = 0;

    while (at < end) {
        mach_vm_address_t r = at;
        mach_vm_size_t size = 0;
        vm_region_basic_info_data_64_t info;
        mach_msg_type_number_t n = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t obj = MACH_PORT_NULL;
        mach_vm_address_t hole_end;

        if (mach_vm_region(mach_task_self(), &r, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &n,
                           &obj) != KERN_SUCCESS)
            r = end, size = 0;
        hole_end = r < end ? r : end;
        if (hole_end > at &&
            mach_vm_map(mach_task_self(), &at, hole_end - at, 0, VM_FLAGS_FIXED, MACH_PORT_NULL, 0, FALSE,
                        VM_PROT_NONE, VM_PROT_NONE, VM_INHERIT_NONE) == KERN_SUCCESS)
            taken++;
        if (!size)
            break;
        at = r + size;
    }
    (void)taken;
}
#endif

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__ANDROID__)
/* The Switch and Linux: every exit in the program (-Wl,--wrap=exit,
 * CMakeLists.txt) stops the render thread before exit runs any exit
 * handler. Mesa's, newer than the render thread's own, freed what an
 * upload still queued then used (rt.c). Android's __wrap_exit above does
 * the same; the Mac and Windows stop it at the frame limit, a closed
 * window and the game's Quit before exit, and in its exit handler. */
void __real_exit(int code);
void __wrap_exit(int code);

void __wrap_exit(int code)
{
    gdl_rt_stop();
    __real_exit(code);
}
#endif

int main(int argc, char **argv)
{
    uint64_t ls_t0;

    (void)argc;
    (void)argv;
#if defined(GDL_GAME) && defined(__APPLE__)
    mac_memory_high();
#endif
#ifdef GDL_GAME
    gdl_main_argc = argc;
    gdl_main_argv = argv;
#endif
#if defined(GDL_GAME) && defined(__SWITCH__)
    gdl_nx_self = argc > 0 ? argv[0] : NULL;
#endif
#ifdef __SWITCH__
    /* GDL_NAME=value arguments (nxlink passes them after the NRO) win over
     * env.txt, so a test run needn't touch the player's env.txt. */
    for (int i = 1; i < argc; i++) {
        char *eq = argv[i] ? strchr(argv[i], '=') : NULL;
        if (eq && strncmp(argv[i], "GDL_", 4) == 0) {
            *eq = 0;
            setenv(argv[i], eq + 1, 1);
            *eq = '=';
        }
    }
#endif
#ifdef __ANDROID__
    atexit(android_quick_exit);
#endif
    SDL_SetMainReady();
#if defined(GDL_GAME) && defined(__ANDROID__)
    android_files();
#endif
#ifdef GDL_GAME
    /* The build's version (GDL_VERSION, docs/updater.md). */
    printf("gdl: version %s\n", gdl_version());
#endif
    gdl_config_load();
#ifdef GDL_GAME
    find_disc();
#endif
    /* GDL_LOAD_STATS counts from here (gdl_loadstats.h). */
    gdl_ls_on();
    ls_t0 = gdl_ls_t0();
    if (gdl_platform_init() != 0)
        return 1;
    gdl_ls_step("platform up", ls_t0);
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
#ifdef __ANDROID__
        /* SDLActivity would keep the process (and the game's state) for
         * the next start; a fresh one each time, as on the PC. */
        exit(rc);
#endif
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
