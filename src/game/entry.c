/* The game's entry on the Switch.
 *
 * On the Xbox, `main` (code\g3dmain.cpp, the decomp's g3dmain.4.cpp)
 * starts the display (g_3dhal's InitializeDisplay, which also creates the
 * vertex buffers every draw writes into), sets up the lights, render
 * states and transforms, then calls GauntletMain, the game's main loop
 * (code\game\main.c). The platform's own main wins the link over the
 * game's, so src/game/patches.txt renames the game's to gdl_xbox_main and
 * this calls it once the platform layer is up. Calling GauntletMain
 * directly skipped all of that: hardware run 17's first blit wrote
 * through a NULL vertex pointer. Whatever it reaches that has no C is a
 * generated stub, which logs and stops (stub_log.c).
 * First the data the decomp has no C for comes from the player's XBE
 * (datafill.c). */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define GDL_GLAPI_SHOT __stdcall
#else
#define GDL_GLAPI_SHOT
#endif

#include "datafill.h"
#include "gdl_canon.h"
#include "gdl_net.h"
#include "gdl_netstate.h"
#include "gdl_platform.h"
#include "gdl_report.h"
#include "gdl_update.h"
#include "gdl_rt.h"
#include "gdl_run.h"
#ifdef __SWITCH__
void gdl_nx_memory(uint64_t *used, uint64_t *total); /* nx_init.c */
#endif

int gdl_xbox_main(void);
void gdl_watchdog_start(void); /* watchdog.c: GDL_WATCHDOG */
void gdl_player_watch(unsigned long long frame); /* player_watch.c: GDL_PLAYERS */
void gdl_player_goto(unsigned long long frame);  /* player_watch.c: GDL_GOTO */
void gdl_gamecheck_frame(unsigned long long frame); /* gamecheck.c: GDL_GAMECHECK */
void gdl_screenlog_frame(unsigned long long frame); /* screenlog.c: GDL_SCREENLOG */
void gdl_trailer_bot_init(void);                 /* trailer_bot.c: GDL_BOT */
void gdl_statehash_frame(uint64_t frame); /* statehash.c: GDL_STATEHASH */
void gdl_rollback_frame(uint64_t frame); /* rollback.c: GDL_ROLLBACK_SIM */
void gdl_rollback_init(void);
uint64_t gdl_statehash_now(void);         /* statehash.c: netplay's desync check */
void gdl_statehash_write_dump(const char *path, uint64_t frame); /* statehash.c */

/* The game's own (decomp: controls.c, player.c). */
extern int active_players;
extern int controller_lost;
extern int lbl_00BCDF8C;           /* main.c's main_state: 9 in play */
extern int paused, help, cam_wait; /* a menu, a help page, a scripted camera */
void inactivate_player(int num);
extern int gdl_frame_replaying; /* platform.c: a rollback replay's frame */

/* A player who left a netplay session (BACK and START held, or dropped at
 * the timeout) leaves the game as one who quits (inactivate_player: the
 * character out of the level, the port no longer active), at the frame end
 * where the session's presence first lacks them: the same frame on every
 * console, a rollback replay's too, and before rollback's save of that
 * frame. The game only asks for a controller back (message.c's "Please
 * reconnect the controller", which holds the whole game) for an active
 * player's port; before this every console stopped there and waited for a
 * pad that would never come (Legacy-Unbound issue 7). A pad unplugged with
 * no session still gets the prompt, as on the Xbox. */
static void players_left(void)
{
    unsigned m = gdl_pad_left;

    gdl_pad_left = 0;
    for (int i = 0; i < 4; i++) {
        if (!(m & (1u << i)) || !(active_players & (1 << i)))
            continue;
        if (!gdl_frame_replaying) {
            printf("gdl: player %d left the game (frame %llu)\n", i + 1, (unsigned long long)gdl_clock_frame());
            fflush(stdout);
        }
        inactivate_player(i);
        controller_lost &= ~(1 << i);
    }
}

/* After every frame (gdl_platform_end_frame): a progress line every 600
 * frames, and GDL_FRAMES stops the run there with exit code 0, so headless
 * runs end on their own as the boot path's do. GDL_CRASH_TEST=N
 * writes to address 8 after frame N, to check the crash report (the
 * smoke test's GDL_SMOKE_CRASH, in the game). */
static Uint64 start_ms;
static uint64_t crash_frame;
static uint64_t menu_fit_frame; /* GDL_MENU_FIT: menu_fit.c's check */

/* GDL_SHOT=N[,M...]: frame N's back buffer as shot-<N>.ppm in the working
 * directory, at the internal resolution, as the boot path's GDL_SHOT
 * (docs/pc64.md). Present leaves the back buffer as it was, so it is
 * read here, after the frame end. */
static void shot(uint64_t f)
{
    typedef void(GDL_GLAPI_SHOT * ReadPixels)(int, int, int, int, unsigned, unsigned, void *);
    static ReadPixels read_pixels;
    const char *list = getenv("GDL_SHOT");
    char name[64];
    unsigned char *px;
    FILE *out;
    int y, w = 640, h = 480, want = 0;

    for (; list && *list; list = strchr(list, ',') ? strchr(list, ',') + 1 : "")
        if (strtoull(list, NULL, 10) == f)
            want = 1;
    if (!want || !gdl_gl_ready() || !gdl_gl_back_buffer_size(&w, &h))
        return;
    gdl_rt_release(); /* read here, on this thread */
    if (!read_pixels)
        read_pixels = (ReadPixels)SDL_GL_GetProcAddress("glReadPixels");
#ifdef GDL_GLES
    /* ES reads RGBA for certain, not RGB: RGBA after the RGB rows, packed
     * down into them. */
    px = malloc((size_t)w * h * 7);
    if (!px || !read_pixels) {
        free(px);
        return;
    }
    {
        unsigned char *rgba = px + (size_t)w * h * 3;
        size_t i, n = (size_t)w * h;
        read_pixels(0, 0, w, h, 0x1908 /* GL_RGBA */, 0x1401 /* GL_UNSIGNED_BYTE */, rgba);
        for (i = 0; i < n; i++) {
            px[i * 3] = rgba[i * 4];
            px[i * 3 + 1] = rgba[i * 4 + 1];
            px[i * 3 + 2] = rgba[i * 4 + 2];
        }
    }
#else
    px = malloc((size_t)w * h * 3 * 2);
    if (!px || !read_pixels) {
        free(px);
        return;
    }
    read_pixels(0, 0, w, h, 0x1907 /* GL_RGB */, 0x1401 /* GL_UNSIGNED_BYTE */, px);
#endif
    /* Top row first, flipped in memory, then one write: a row at a time
     * through stdio's small buffer took about 12 s on the Switch's SD card
     * (hundreds of small writes), stalling the game for every shot. */
    {
        unsigned char *rows = px + (size_t)w * h * 3;
        for (y = 0; y < h; y++)
            memcpy(rows + (size_t)y * w * 3, px + (size_t)(h - 1 - y) * w * 3, (size_t)w * 3);
        snprintf(name, sizeof name, "shot-%llu.ppm", (unsigned long long)f);
        out = fopen(name, "wb");
        if (out) {
            setvbuf(out, NULL, _IONBF, 0);
            fprintf(out, "P6\n%d %d\n255\n", w, h);
            fwrite(rows, 1, (size_t)w * h * 3, out);
            fclose(out);
            printf("gdl: frame %llu saved to %s\n", (unsigned long long)f, name);
        }
    }
    free(px);
}

/* GDL_FRAME_STATS=1: wall time between frame ends, summed up every 600
 * frames: the mean, the worst frame, and how many took longer than the
 * game's 34 ms frame (a dropped frame at 29.4 fps). GDL_FRAME_STATS=2 also
 * logs each frame over 50 ms with its number, to place the hitches. */
/* Without GDL_FRAME_STATS, a line a minute (1,800 frames): the game's
 * frames and the pictures to the window a second, on the wall clock, and
 * the display's rate, so a player's log shows how a device paces the game
 * (LU #6: a picture pair dropped every 20 on an AYN Thor). */
static void pacing_line(uint64_t f)
{
    static Uint64 t0;
    static uint64_t f0;
    Uint64 now = SDL_GetPerformanceCounter();

    if (t0 && f % 1800 != 0)
        return;
    if (t0 && now > t0 && f > f0) {
        uint64_t psum, pworst;
        unsigned pover, pn = gdl_platform_picture_stats(&psum, &pworst, &pover);
        double secs = (double)(now - t0) / (double)SDL_GetPerformanceFrequency();
        char disp[160];
        gdl_platform_display_line(disp, sizeof disp);
        printf("gdl: pacing to %llu: game %.2f fps, %.1f pictures a second (worst gap %.1f ms, %u over 25 ms); %s\n",
               (unsigned long long)f, (double)(f - f0) / secs, pn / secs, pworst / 1000.0, pover, disp);
    } else {
        uint64_t psum, pworst;
        unsigned pover;
        gdl_platform_picture_stats(&psum, &pworst, &pover);
    }
    t0 = now;
    f0 = f;
}

static void frame_stats(uint64_t f)
{
    static int on = -1;
    static int each;
    static Uint64 last, sum, worst;
    static unsigned n, over;
    /* Paced by the vblanks: the vblanks the frames are shown at. */
    static uint64_t shown_last, shown_sum, shown_worst;
    static unsigned shown_n, shown_over, late_last, shown_rep;
    static uint64_t gpu_last;
    /* GDL_FRAME_SLEEP (timer.c) and the process's CPU time. */
    static uint64_t sleep_n_last, sleep_us_last, cpu_last;
    /* Since the first frame: the time gone by, what the frames should have
     * taken, and how many ended a quarter of a frame early or more. */
    static uint64_t real_all, due_all;
    static unsigned short_all;
    Uint64 now, freq, dt;
    uint64_t shown;
    unsigned late;

    if (on < 0) {
        const char *e = getenv("GDL_FRAME_STATS");
        on = e && *e && strcmp(e, "0") != 0;
        each = on && atoi(e) >= 2;
    }
    if (!on) {
        if (!gdl_config.fixed_clock && !gdl_config.headless)
            pacing_line(f);
        return;
    }
    now = SDL_GetPerformanceCounter();
    freq = SDL_GetPerformanceFrequency();
    if (last) {
        dt = (now - last) * 1000000u / freq; /* us */
        sum += dt;
        n++;
        {
            uint64_t due = gdl_config.fixed_clock ? 0 : gdl_clock_vsync_us();
            due = due ? due : 34000u;
            real_all += dt;
            due_all += due;
            short_all += dt < due * 3 / 4;
        }
        if (dt > worst)
            worst = dt;
        if (dt > 34000u)
            over++;
        if (each && dt > 50000u)
            printf("gdl: frame stats: frame %llu took %.1f ms\n", (unsigned long long)f, dt / 1000.0);
    }
    last = now;
    shown = gdl_vsync_shown_us(&late);
    if (shown && shown_last && shown > shown_last) {
        uint64_t d = shown - shown_last;
        shown_sum += d;
        shown_n++;
        if (d > shown_worst)
            shown_worst = d;
        if (d > 34000u)
            shown_over++;
        /* Vblanks with no new picture: a frame is two. */
        if (d > 41667u)
            shown_rep += (unsigned)((d + 8333u) / 16667u) - 2u;
    }
    shown_last = shown;
    if (f % 600 == 0 && n) {
        if (each) {
            void gdl_interp_report_period(void); /* d3d_interp.c */
            gdl_interp_report_period();
        }
        printf("gdl: frame stats to %llu: mean %.2f ms (%.1f fps), worst %.2f ms, %u of %u over 34 ms\n",
               (unsigned long long)f, sum / 1000.0 / n, 1e6 * n / (double)sum, worst / 1000.0, over, n);
        printf("gdl: test clock %llu: real %llu ms, game %llu ms, short %u\n", (unsigned long long)f,
               (unsigned long long)(real_all / 1000u), (unsigned long long)(due_all / 1000u), short_all);
        {
            uint64_t sn, sus, margin, cpu = gdl_process_cpu_us();
            gdl_timer_sleep_stats(&sn, &sus, &margin);
            if (cpu && cpu_last)
                printf("gdl: frame wait to %llu: CPU %.0f%% of a core; slept %.2f ms a frame in %.1f sleeps, "
                       "spin margin %.2f ms\n",
                       (unsigned long long)f, 100.0 * (double)(cpu - cpu_last) / (double)sum,
                       (sus - sleep_us_last) / 1000.0 / n, (double)(sn - sleep_n_last) / n, margin / 1000.0);
            cpu_last = cpu;
            sleep_n_last = sn;
            sleep_us_last = sus;
        }
        if (gdl_vsync_lead_us())
            printf("gdl: frames paced by the vblanks: the wait ends %.1f ms before one\n",
                   (double)gdl_vsync_lead_us() / 1000.0);
        if (shown_n)
            printf("gdl: frames shown to %llu: mean %.2f ms, worst %.2f ms, %u of %u over 34 ms; %u vblanks with no "
                   "new picture, %u held late; GPU wait %.2f ms a frame\n",
                   (unsigned long long)f, shown_sum / 1000.0 / shown_n, shown_worst / 1000.0, shown_over, shown_n,
                   shown_rep + (late - late_last), late - late_last, (gdl_gpu_wait_us - gpu_last) / 1000.0 / shown_n);
        {
            uint64_t psum, pworst;
            unsigned pover, pn = gdl_platform_picture_stats(&psum, &pworst, &pover);
            if (pn && psum)
                printf("gdl: pictures to the window to %llu: %u, mean %.2f ms (%.1f fps), worst %.2f ms, %u over "
                       "25 ms\n",
                       (unsigned long long)f, pn, psum / 1000.0 / pn, 1e6 * pn / (double)psum, pworst / 1000.0,
                       pover);
        }
        late_last = late;
        gpu_last = gdl_gpu_wait_us;
        shown_sum = shown_worst = 0;
        shown_n = shown_over = shown_rep = 0;
        sum = worst = 0;
        n = over = 0;
    }
}

static void on_frame(void)
{
    uint64_t f = gdl_clock_frame();

    frame_stats(f);
    gdl_timer_play(lbl_00BCDF8C == 9 && !(paused | help | cam_wait));

    if (crash_frame && f == crash_frame) {
        printf("gdl: crash test (GDL_CRASH_TEST=%llu)\n", (unsigned long long)f);
        fflush(stdout);
        *(volatile int *)(uintptr_t)8 = 0;
    }
    if (menu_fit_frame && f == menu_fit_frame) {
        int gdl_menu_fit_check(void); /* menu_fit.c */
        exit(gdl_menu_fit_check());
    }
    gdl_player_watch(f);
    gdl_player_goto(f);
    gdl_gamecheck_frame(f);
    gdl_screenlog_frame(f);
    gdl_trailer_bot_init();
    shot(f);
    players_left();
    gdl_netstate_frame(f);
    gdl_rollback_frame(f);
    gdl_statehash_frame(f);
    gdl_canon_frame(f);
    {
        void gdl_alpha_dump_frame(uint64_t frame); /* alpha_dump.c */
        gdl_alpha_dump_frame(f);
    }
    if (f % 600 == 0) {
        printf("gdl: frame %llu (%.1f s wall)\n", (unsigned long long)f,
               (double)(SDL_GetTicks64() - start_ms) / 1000.0);
        gdl_hd_textures_report();
#ifdef __SWITCH__
        {
            uint64_t used = 0, total = 0;
            gdl_nx_memory(&used, &total);
            printf("gdl: memory: %.1f MB used of %.1f MB\n", used / 1048576.0, total / 1048576.0);
        }
#endif
        fflush(stdout);
    }
    if (gdl_config.max_frames && f >= (uint64_t)gdl_config.max_frames) {
        printf("gdl: stop: frame limit (%llu frames, GDL_FRAMES)\n", (unsigned long long)f);
        fflush(stdout);
        gdl_rt_stop(); /* before any exit handler runs (rt.c) */
        exit(0);
    }
}

int gdl_game_main(int argc, char **argv)
{
    extern const char *gdl_fatal_version; /* fatal_log.c's fatal.txt */
    int rc;

    gdl_fatal_version = gdl_version();
    (void)argc;
    (void)argv; /* the Xbox main builds GauntletMain's arguments itself */
#ifdef _WIN32
    {
        void gdl_win_reserve_low(void); /* win_crash.c: the 64-bit Windows build */
        void gdl_win_profile_start(void); /* win_profile.c: GDL_PROFILE */
        gdl_win_reserve_low();
        gdl_win_profile_start();
    }
#elif defined(__ANDROID__)
    {
        void gdl_android_game_start(void); /* android_crash.c: run files, crash report */
        gdl_android_game_start();
    }
#elif defined(__linux__)
    {
        void gdl_linux_reserve_low(void); /* linux_crash.c: the 64-bit Linux build */
        gdl_linux_reserve_low();
    }
#elif defined(__SWITCH__)
    gdl_run_prune(); /* the newest crash and desync reports (gdl_run.h) */
#endif
    if (getenv("GDL_NETCHECK") && *getenv("GDL_NETCHECK")) {
        int gdl_netcheck_run(const char *url); /* netcheck.c: CI's net reach check */
        return gdl_netcheck_run(getenv("GDL_NETCHECK"));
    }
    gdl_watchdog_start();
    start_ms = SDL_GetTicks64();
    crash_frame = getenv("GDL_CRASH_TEST") ? strtoull(getenv("GDL_CRASH_TEST"), NULL, 0) : 0;
    menu_fit_frame = getenv("GDL_MENU_FIT") ? strtoull(getenv("GDL_MENU_FIT"), NULL, 0) : 0;
    gdl_frame_hook = on_frame;
    gdl_netstate_init(); /* GDL_NETSTATE_BENCH (netstate.c) */
    gdl_rollback_init(); /* GDL_ROLLBACK (rollback.c), before a session's lobby */
    /* The game's loop never calls gdl_platform_poll; the frame end does. */
    gdl_platform_end_frame_polls = 1;
    gdl_net_hash = gdl_statehash_now;
    gdl_net_image = gdl_canon_image; /* the live copy (canon.c) */
    gdl_net_image_put = gdl_canon_restore;
    gdl_net_image_hash = gdl_canon_hash;
    gdl_net_image_digest = gdl_canon_digest;
    gdl_net_image_delta = gdl_canon_delta;
    gdl_net_image_apply = gdl_canon_apply;
    gdl_net_dump = gdl_statehash_write_dump;
    gdl_net_inputs = gdl_report_inputs_append;
    gdl_net_audio_dry = gdl_audio_dry_count;
    {
        void gdl_quick_chat_install(void); /* quick_chat.c */
        gdl_quick_chat_install();
    }
    /* GDL_VSYNC, as the boot path has it: the swap interval
     * nearest the game's 34 ms frame and the tick count shaped to it. Off,
     * the swap interval stays as gdl_platform_init set it. */
    if (gdl_config.vsync)
        gdl_platform_set_vsync(1);
    if (gdl_game_data_fill() != 0) {
        printf("gdl: the game needs its data from default.xbe; stopping\n");
        fflush(stdout);
        gdl_run_exit_state = "no game data";
#ifndef __SWITCH__
        /* A player sees no log: say it in a box, or the window just goes
         * (a Mac started from the launcher did, v0.9.0). Not in headless or
         * scripted (GDL_FRAMES) runs, which nobody watches. */
        if (!gdl_config.headless && !getenv("GDL_FRAMES")) {
            static const char help[] =
                "The game files weren't found, or aren't the US Xbox release.\n\n"
                "Start the game again and choose your own disc image (.iso) under Game files, in the launcher or on "
                "the start screen. It can have any name and be in any folder."
#if defined(__APPLE__)
                " In Documents, Desktop or Downloads, macOS asks first: allow Legacy Unbound in System Settings > "
                "Privacy & Security > Files and Folders, or use another folder."
#endif
                ;
            /* LU issue #2: disc/ holds what a PC's DVD drive reads of the
             * disc (main.c finds it). */
            static const char video[] =
                "The disc folder holds only VIDEO_TS. That's the disc's small video part, the only part a "
                "PC's DVD drive can read, and the game isn't in it. The game needs a full image of your disc, "
                "made on an Xbox or a drive made for dumping Xbox discs. Choose it under Game files.";
            char text[1800];
            const char *log = getenv("GDL_LOG"), *launched = getenv("GDL_FROM_LAUNCHER");
            const char *vo = getenv("GDL_DISC_VIDEO_ONLY");
            int n = snprintf(text, sizeof text, "%s", vo && *vo == '1' ? video : help);

            if (n > 0 && (size_t)n < sizeof text) {
                if (log && *log)
                    snprintf(text + n, sizeof text - (size_t)n, "\n\nThe reason is in %s.", log);
                else if (launched && *launched)
                    snprintf(text + n, sizeof text - (size_t)n, "\n\nThe reason is in %s.",
                             gdl_run_path("last-run.log"));
            }
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Legacy Unbound", text, NULL);
        }
#endif
        return 71;
    }
    rc = gdl_xbox_main();
    /* It returns only when InitializeDisplay fails, or the loop ends. */
    printf("gdl: the game's main returned %d\n", rc);
    fflush(stdout);
    return rc;
}
