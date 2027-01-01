/* gdl-launcher: the window (launcher_gui.c), or with --cli a job with no
 * window, for scripts and CI:
 *
 *   gdl-launcher --cli paths              where the game, its files and gdl.ini are
 *   gdl-launcher --cli hw                 this PC's screen and graphics card
 *   gdl-launcher --cli get <setting>      GDL_VSYNC or video.vsync
 *   gdl-launcher --cli set <setting> <value>
 *   gdl-launcher --cli disc [<path>|auto] the game files in use; pick an image or folder, or forget the pick
 *   gdl-launcher --cli play               start the game and wait for it
 *   gdl-launcher --cli portable [on|off]  portable mode: settings and saves next to the game
 *   gdl-launcher --cli screenshot <state|all> <png|dir> [scale] [seconds]
 *   gdl-launcher --cli window <w> <h>     the size the window opens at with that much of the screen free
 *   gdl-launcher --cli icon <ico>         the app icon (launcher/app.ico)
 *   gdl-launcher --dev                    the window, with the HD texture review
 *   gdl-launcher --cli texpack fetch      download the upscaler (docs/hd-textures.md)
 *   gdl-launcher --cli texpack build <pc|switch> [model] [pack]
 *   gdl-launcher --cli texpack info [pack]
 *   gdl-launcher --cli texpack review <folder> <png> [scale] [texture]   the review screen, real files
 *   gdl-launcher --cli texpack scan       count the disc's textures (GDL_SCAN_KEYS=1 lists them)
 *   gdl-launcher --cli version            this build's version and release feed
 *   gdl-launcher --cli update check       is there a newer release (docs/updater.md)
 *   gdl-launcher --cli update apply       download, check and swap it in (no restart)
 *   gdl-launcher --cli links [on|off]     the handler for invite links (lc_links.c)
 *   gdl-launcher --cli invite <link>      the room an invite link names (nothing started)
 *   gdl-launcher --cli saves ...          export, import, upload, download, sync (docs/cross-save.md)
 *   gdl-launcher legacy-unbound://join/CODE   start the game straight into that room
 */
#include "gdl_platform.h"
#include "launcher_core.h"
#include "gdl_disc_pick.h"
#include "gdl_invite.h"
#include "launcher_gui.h"
#include "lc_links.h"
#include "lc_update.h"
#include "texpack_build.h"
#include "texpack_review.h"
#include "texpack_disc.h"
#include "ui_icon.h"
#include "saves_sync.h"
#include "gdl_sync.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* A setting by its environment name or as section.key. */
static const GdlSetting *find(const char *name)
{
    int i;

    for (i = 0; i < gdl_setting_count(); i++) {
        const GdlSetting *s = gdl_setting_at(i);
        char sk[96];
        snprintf(sk, sizeof sk, "%s.%s", s->section, s->key);
        if (!SDL_strcasecmp(s->env, name) || !SDL_strcasecmp(sk, name))
            return s;
    }
    fprintf(stderr, "launcher: no setting %s\n", name);
    return NULL;
}

static TpBuildOpts tp_opts;
static TpProgress tp_pr;

static int SDLCALL tp_thread(void *u)
{
    (void)u;
    return tp_build(&tp_opts, &tp_pr);
}

static int scan_n;
static uint64_t scan_px;
static char scan_dir[256];

static int scan_cb(void *u, uint64_t key, int w, int h, const unsigned char *rgba, const char *dir)
{
    (void)u;
    if (getenv("GDL_SCAN_KEYS")) {
        /* With the share of its visible pixels that are part see-through
         * (soft edges, glows, smoke), for choosing models. */
        int i, vis = 0, soft = 0, levels = 0;
        unsigned char seen[256] = {0};
        for (i = 0; i < w * h; i++) {
            int a = rgba[i * 4 + 3];
            vis += a > 0;
            soft += a > 8 && a < 248;
            levels += !seen[a];
            seen[a] = 1;
        }
        printf("%016llx %dx%d %s %.3f %d %d\n", (unsigned long long)key, w, h, dir, vis ? (double)soft / vis : 0.0,
               soft, levels);
    }
    else if (strncmp(dir, scan_dir, strlen(scan_dir)) != 0 || !scan_dir[0]) {
        snprintf(scan_dir, sizeof scan_dir, "%.*s", (int)strcspn(dir, "/\\"), dir);
        printf("%s\n", scan_dir);
    }
    scan_n++;
    scan_px += (uint64_t)w * h;
    return 0;
}

static int cli_texpack(int argc, char **argv)
{
    const char *sub = argc > 3 ? argv[3] : "";

    if (!strcmp(sub, "fetch")) {
        char err[512];
        if (tp_fetch_upscaler(lc_upscaler_dir(), NULL, err, sizeof err) != 0) {
            fprintf(stderr, "launcher: %s\n", err);
            return 1;
        }
        printf("%s\n", tp_upscaler_exe(lc_upscaler_dir()));
        return 0;
    }
    if (!strcmp(sub, "upscale") && argc > 6) {
        /* One model over a folder's rgb/ and a/ PNGs, with the models the
         * launcher carries put in first: tools/scripts/upscaler_check.py. */
        const char *dir = lc_upscaler_dir();
        int r;
        if (tp_install_models(dir) != 0) {
            fprintf(stderr, "launcher: couldn't write the models to %s\n", dir);
            return 1;
        }
        r = tp_upscale_dir(dir, argv[4], argv[5], argv[6], NULL, NULL);
        if (r != 0)
            fprintf(stderr, "launcher: the upscaler failed (%s, model %s)\n",
                    tp_upscaler_exe(dir)[0] ? tp_upscaler_exe(dir) : "no upscaler", argv[4]);
        return r != 0;
    }
    if (!strcmp(sub, "review") && argc > 5)
        return launcher_gui_review_shot(argv[4], argv[5], argc > 6 ? (float)atof(argv[6]) : 1.0f,
                                        argc > 7 ? atoi(argv[7]) : 0) != 0;
    if (!strcmp(sub, "scan")) {
        int n = tp_disc_walk(lc_hd_disc(), scan_cb, NULL);
        printf("%d textures, %.1f megapixels, in %s\n", n, scan_px / 1e6, lc_hd_disc());
        return n < 0;
    }
    if (!strcmp(sub, "info")) {
        const char *path = argc > 4 ? argv[4] : lc_hd_pack(0);
        int count, scale;
        uint64_t bytes;
        if (tp_pack_info(path, &count, &scale, &bytes) != 0) {
            fprintf(stderr, "launcher: %s is not a texture pack\n", path);
            return 1;
        }
        {
            int s = tp_pack_style(path);
            printf("%s: %d textures, %dx, %.1f MB, %s\n", path, count, scale, bytes / 1048576.0,
                   s >= 0 && s < tp_nstyles ? tp_styles[s].name : "style unknown");
        }
        return 0;
    }
    if (!strcmp(sub, "build") && argc > 4) {
        static const char *const stages[] = {"reading", "upscaling", "packing", "done"};
        int nx = !strcmp(argv[4], "switch");
        SDL_Thread *th;
        Uint32 last = 0;
        tp_opts.disc_dir = lc_hd_disc();
        tp_opts.work_dir = lc_hd_work_dir();
        tp_opts.upscaler_dir = lc_upscaler_dir();
        tp_opts.scale = nx ? 2 : 4;
        /* --style <name>, else GDL_HD_STYLE or gdl.ini's hd_style. */
        tp_opts.style = tp_style_index(gdl_setting_or_default("GDL_HD_STYLE"));
        {
            int a;
            for (a = 5; a + 1 < argc; a++)
                if (!strcmp(argv[a], "--style")) {
                    int s;
                    for (s = 0; s < tp_nstyles && SDL_strcasecmp(tp_styles[s].name, argv[a + 1]); s++)
                        ;
                    if (s == tp_nstyles) {
                        fprintf(stderr, "launcher: no HD texture style %s\n", argv[a + 1]);
                        return 2;
                    }
                    tp_opts.style = s;
                    memmove(&argv[a], &argv[a + 2], sizeof(char *) * (size_t)(argc - a - 2));
                    argc -= 2;
                    break;
                }
        }
        tp_opts.model = argc > 5 ? argv[5] : tp_models[0].name;
        tp_opts.out_path = argc > 6 ? argv[6] : lc_hd_pack(nx);
        {
            /* The shipped picks, then GDL_HD_CHOICES or the player's own file. */
            int sh;
            const char *env = getenv("GDL_HD_CHOICES");
            static char path[1100];
            snprintf(path, sizeof path, "%s", env && *env ? env : tr_choices_target(0, &sh));
            tp_opts.choices = path;
            tp_opts.choices_base = tr_shipped();
        }
        /* The Switch's pack comes from the PC's when there is one. */
        if (nx && argc <= 5 && tp_pack_info(lc_hd_pack(0), &(int){0}, &(int){0}, &(uint64_t){0}) == 0)
            tp_opts.from_pack = lc_hd_pack(0);
        {
            char dir[1100];
            size_t n;
            snprintf(dir, sizeof dir, "%s", tp_opts.out_path);
            n = strlen(dir);
            while (n > 0 && dir[n - 1] != '/' && dir[n - 1] != '\\')
                dir[--n] = 0;
            if (n > 0)
                tp_mkdirs(dir);
        }
        th = SDL_CreateThread(tp_thread, "texpack", NULL);
        while (!tp_pr.finished) {
            SDL_Delay(200);
            if (SDL_GetTicks() - last >= 2000) {
                last = SDL_GetTicks();
                printf("%s %d/%d\n", stages[tp_pr.stage], tp_pr.done, tp_pr.total);
                fflush(stdout);
            }
        }
        SDL_WaitThread(th, NULL);
        if (tp_pr.result != 0) {
            fprintf(stderr, "launcher: %s\n", tp_pr.err[0] ? tp_pr.err : "cancelled");
            return 1;
        }
        {
            int s = tp_pack_style(tp_opts.out_path);
            printf("%s: %d textures, %.1f MB, %s\n", tp_opts.out_path, tp_pr.textures, tp_pr.bytes / 1048576.0,
                   s >= 0 && s < tp_nstyles ? tp_styles[s].name : "style unknown");
        }
        return 0;
    }
    fprintf(stderr, "usage: gdl-launcher --cli texpack fetch | scan | build <pc|switch> [--style classic|detailed] [model] [pack] |\n"
                    "       info [pack] | upscale <model> <in> <out>\n");
    return 2;
}

/* --cli update check|apply: 0 when up to date or updated, 1 on an error.
 * A dev build says so and never asks the feed (GDL_UPDATE_CURRENT stands
 * in for the version in tests). */
/* Saves (docs/cross-save.md) without the window, for scripts and the
 * local-server test (tools/scripts/sync_e2e.py). Each prints what it did. */
static int cli_saves(int argc, char **argv)
{
    const char *sub = argc > 3 ? argv[3] : "";
    const char *user = lc_user_dir();
    const char *url = gdl_sync_url(gdl_setting("GDL_SYNC_URL"), gdl_setting("GDL_REPORT_URL"));
    static SavesSync r;
    static GdlLus b;
    char err[400], path[GDL_LUS_PATH];
    int keep = -1, rc = 0, refused;

    if (!user[0]) {
        /* Headless (GDL_HEADLESS): no gdl.ini, so no user folder to use. */
        fprintf(stderr, "saves: no user folder (gdl.ini isn't used in a headless run)\n");
        return 1;
    }
    for (int a = 4; a + 1 < argc; a++)
        if (!strcmp(argv[a], "--keep"))
            keep = !strcmp(argv[a + 1], "here") ? 1 : !strcmp(argv[a + 1], "server") ? 0 : -1;
    memset(&r, 0, sizeof r);
    snprintf(r.url, sizeof r.url, "%s", url);
    snprintf(r.user, sizeof r.user, "%s", user);
    snprintf(r.key, sizeof r.key, "%s", saves_sync_key());
    if (!strcmp(sub, "status")) {
        GdlSyncState st;
        int n = gdl_lus_read(user, &b);
        gdl_sync_state_load(user, &st);
        printf("user      %s\nsaves     %d slot(s), hash %08lx\nservice   %s\nsync      %s (revision %lld)\n", user,
               n, gdl_lus_hash(&b), url, r.key[0] ? "on" : "off", st.rev);
        return 0;
    }
    if (!strcmp(sub, "export")) {
        if (gdl_lus_write_saves(user, user, "saves", path, sizeof path) != 0) {
            fprintf(stderr, "saves: export failed\n");
            return 1;
        }
        printf("exported  %s\n", path);
        return 0;
    }
    if (!strcmp(sub, "import") && argc > 4) {
        int pr = gdl_lus_load(argv[4], &b);
        if (pr != GDL_LUS_OK) {
            fprintf(stderr, "saves: %s: %s\n", argv[4], gdl_lus_error(pr));
            return 1;
        }
        if (gdl_lus_apply(user, &b, NULL, path, sizeof path, err, sizeof err) != 0) {
            fprintf(stderr, "saves: %s\n", err);
            return 1;
        }
        printf("imported  %s (backup %s)\n", argv[4], path);
        return 0;
    }
    if (!strcmp(sub, "upload")) {
        static unsigned char buf[GDL_LUS_MAX];
        char code[GDL_SYNC_CODE + 1], shown[16];
        long long exp = 0;
        size_t n;
        gdl_lus_read(user, &b);
        n = gdl_lus_pack(&b, buf);
        rc = gdl_sync_upload(url, buf, n, code, &exp, NULL, err, sizeof err);
        if (rc != GDL_SYNC_OK) {
            fprintf(stderr, "saves: %s\n", err);
            return 1;
        }
        gdl_sync_shown(code, shown, sizeof shown);
        printf("code      %s\nexpires   %lld\n", shown, exp);
        return 0;
    }
    if ((!strcmp(sub, "download") || !strcmp(sub, "delete")) && argc > 4) {
        unsigned char *buf = NULL;
        size_t n = 0;
        if (!strcmp(sub, "delete")) {
            rc = gdl_sync_delete(url, argv[4], err, sizeof err);
            printf("delete    %s\n", rc == GDL_SYNC_OK ? "done" : err);
            return rc != GDL_SYNC_OK;
        }
        rc = gdl_sync_download(url, argv[4], &buf, &n, err, sizeof err);
        if (rc != GDL_SYNC_OK) {
            fprintf(stderr, "saves: %s\n", err);
            return rc == GDL_SYNC_NONE ? 3 : 1;
        }
        rc = gdl_lus_parse(buf, n, &b);
        free(buf);
        if (rc != GDL_LUS_OK || gdl_lus_apply(user, &b, NULL, path, sizeof path, err, sizeof err) != 0) {
            fprintf(stderr, "saves: %s\n", rc != GDL_LUS_OK ? gdl_lus_error(rc) : err);
            return 1;
        }
        printf("downloaded and applied (backup %s)\n", path);
        return 0;
    }
    if (!strcmp(sub, "sync-on"))
        saves_sync_turn_on(&r);
    else if (!strcmp(sub, "join") && argc > 4)
        saves_sync_join(&r, argv[4]);
    else if (!strcmp(sub, "sync"))
        saves_sync_run(&r);
    else if (!strcmp(sub, "push"))
        (r.push_only = 1, saves_sync_run(&r));
    else if (!strcmp(sub, "sync-off"))
        saves_sync_turn_off(&r);
    else {
        fprintf(stderr, "usage: gdl-launcher --cli saves status | export | import <file> | upload | download <code> |\n"
                        "       delete <code> | sync-on | join <code|key> | sync | push | sync-off  [--keep here|server]\n");
        return 2;
    }
    if (r.result == SAVES_SYNC_ASK && keep >= 0)
        saves_sync_resolve(&r, keep);
    /* A typed key the server doesn't have wasn't taken: sync stays as it was
     * here. */
    refused = !strcmp(sub, "join") && r.result == SAVES_SYNC_GONE && !strcmp(r.key, saves_sync_key());
    printf("sync      %d %s\n", r.result, refused ? r.err : saves_sync_text(&r));
    if (r.result == SAVES_SYNC_FAILED && r.err[0])
        printf("why       %s\n", r.err);
    if (r.backup[0])
        printf("backup    %s\n", r.backup);
    if (!strcmp(sub, "sync-on") && r.result == SAVES_SYNC_PUSHED) {
        char code[GDL_SYNC_CODE + 1], shown[32];
        long long exp;
        gdl_sync_shown(r.key, shown, sizeof shown);
        printf("key       %s\n", shown);
        if (gdl_sync_pair(url, r.key, code, &exp, NULL, err, sizeof err) == GDL_SYNC_OK) {
            gdl_sync_shown(code, shown, sizeof shown);
            printf("pairing   %s\n", shown);
        } else
            printf("pairing   none: %s\n", err);
    }
    rc = refused || r.result == SAVES_SYNC_FAILED || r.result == SAVES_SYNC_OFF ? 1 :
         r.result == SAVES_SYNC_ASK ? 3 : 0;
    saves_sync_free(&r);
    return rc;
}

static int cli_update(int apply)
{
    static LcUpdate u;
    const char *cur = gdl_update_current();

    if (!gdl_version_is_release(cur)) {
        printf("version   %s\nthis is a dev build (GDL_VERSION=dev), which never updates\n", cur);
        return 0;
    }
    if (lc_update_check(&u) != 0) {
        fprintf(stderr, "launcher: update check: %s\n", u.err);
        return 1;
    }
    printf("version   %s\nlatest    %s\n", cur, u.version);
    if (u.state != LU_AVAILABLE) {
        printf("up to date\n");
        return 0;
    }
    if (!apply || lc_update_notify_only()) {
        printf("update available: v%s\n", u.version);
        if (lc_update_page(&u)[0])
            printf("release   %s\n", lc_update_page(&u));
        if (apply)
            printf("this build only points at the release page: nothing was downloaded\n");
        return 0;
    }
    if (lc_update_apply(&u) != 0) {
        fprintf(stderr, "launcher: update: %s\n", u.err);
        return 1;
    }
    printf("updated to v%s: %s\nstart the launcher again to use it\n", u.version, u.applied);
    return 0;
}

/* What --cli paths and disc say of the game files; none: when there are none
 * and nothing is picked. */
static const char *disc_state(const char *none)
{
    static char s[420];

    if (lc_has_disc())
        return "found";
    if (!lc_disc_lost(NULL)[0])
        return none;
    snprintf(s, sizeof s, "not found: %s", lc_disc_help());
    return s;
}

static int cli(int argc, char **argv)
{
    const char *cmd = argc > 2 ? argv[2] : "";
    const GdlSetting *s;

    if (!strcmp(cmd, "icon") && argc > 3)
        return ui_icon_write_ico(argv[3]) != 0;
    if (!strcmp(cmd, "window") && argc > 4) {
        int w, h;
        launcher_gui_window_size(atoi(argv[3]), atoi(argv[4]), &w, &h);
        printf("%d x %d\n", w, h);
        return 0;
    }
    if (!strcmp(cmd, "screenshot") && argc > 4) {
        float scale = argc > 5 ? (float)atof(argv[5]) : 1.0f;
        double t = argc > 6 ? atof(argv[6]) : 10.0;
        int i, bad = 0;
        if (strcmp(argv[3], "all") != 0)
            return launcher_gui_screenshot(argv[3], argv[4], scale, t) != 0;
        for (i = 0; launcher_gui_states[i]; i++) {
            char path[1024];
            snprintf(path, sizeof path, "%s/launcher-%s.png", argv[4], launcher_gui_states[i]);
            if (launcher_gui_screenshot(launcher_gui_states[i], path, scale, t) != 0) {
                fprintf(stderr, "launcher: %s didn't render\n", launcher_gui_states[i]);
                bad = 1;
            } else {
                printf("%s\n", path);
            }
        }
        return bad;
    }
    gdl_config_load();
    if (!strcmp(cmd, "paths")) {
        const char *exe = lc_game_exe();
        printf("launcher  %s\nroot      %s\ndisc      %s (%s)\ngame      %s\nsettings  %s\n", lc_exe_dir(),
               lc_root(), lc_disc_where(),
               disc_state(lc_disc_video_only()
                              ? "not found: the disc folder holds only VIDEO_TS, not the game"
                              : "not found: choose your disc image under Game files, or --cli disc <path>"),
               exe[0] ? exe : "(not built)", gdl_config_path()[0] ? gdl_config_path() : "(none)");
        printf("portable  %s\n",
               lc_portable_locked() ? "off (GDL_USER_DIR is set)" : lc_portable_on() ? "on" : "off");
        return 0;
    }
    if (!strcmp(cmd, "disc")) {
        if (argc > 3) {
            int r = lc_disc_set(strcmp(argv[3], "auto") ? argv[3] : "");
            if (r != GDL_DISC_OK) {
                fprintf(stderr, "launcher: %s can't be used. %s\n", argv[3],
                        r < 0 ? "gdl.ini couldn't be written." : gdl_disc_check_text(r));
                return 1;
            }
        }
        printf("disc      %s (%s)\n", lc_disc_where(), disc_state("not found"));
        return !lc_has_disc();
    }
    if (!strcmp(cmd, "portable")) {
        char msg[1200];
        int rc = 0;
        if (argc > 3 && (!strcmp(argv[3], "on") || !strcmp(argv[3], "off"))) {
            rc = lc_portable_set(!strcmp(argv[3], "on"), msg, (int)sizeof msg);
            printf("%s\n", msg);
        } else if (argc > 3) {
            fprintf(stderr, "usage: gdl-launcher --cli portable [on|off]\n");
            return 2;
        }
        printf("portable  %s\ngame      %s\nsettings  %s\n", lc_portable_on() ? "on" : "off",
               lc_portable_game_dir()[0] ? lc_portable_game_dir() : "(unknown)",
               gdl_config_path()[0] ? gdl_config_path() : "(none)");
        return rc != 0;
    }
    if (!strcmp(cmd, "hw")) {
        LcHardware hw;
        double fps;
        SDL_Init(SDL_INIT_VIDEO);
        lc_hardware(&hw, 1, 0);
        fps = lc_vsync_fps(hw.hz);
        printf("renderer  %s\nscreen    %dx%d %d Hz\nvsync     %s", hw.renderer[0] ? hw.renderer : "(unknown)",
               hw.screen_w, hw.screen_h, hw.hz, fps > 0 ? "suits it" : "stays off at this refresh");
        if (fps > 0)
            printf(" (%.2f fps)", fps);
        printf("\n");
        SDL_Quit();
        return 0;
    }
    if (!strcmp(cmd, "get") && argc > 3) {
        if (!(s = find(argv[3])))
            return 1;
        printf("%s\n", gdl_setting_saved(s->env));
        return 0;
    }
    if (!strcmp(cmd, "set") && argc > 4) {
        if (!(s = find(argv[3])))
            return 1;
        return gdl_setting_save(s->env, argv[4]) != 0;
    }
    if (!strcmp(cmd, "texpack"))
        return cli_texpack(argc, argv);
    if (!strcmp(cmd, "saves"))
        return cli_saves(argc, argv);
    if (!strcmp(cmd, "version")) {
        const char *s = gdl_setting("GDL_UPDATE_URL");
        printf("version   %s\nfeed      %s\nupdates   %s\n", gdl_version(), gdl_update_url(s),
               gdl_update_mode(gdl_setting("GDL_UPDATE_MODE")));
        return 0;
    }
    if (!strcmp(cmd, "update") && argc > 3 && (!strcmp(argv[3], "check") || !strcmp(argv[3], "apply")))
        return cli_update(!strcmp(argv[3], "apply"));
    if (!strcmp(cmd, "links")) {
        char msg[1300];
        int rc = 0;
        if (argc > 3 && !strcmp(argv[3], "on"))
            rc = lc_links_register(msg, (int)sizeof msg);
        else if (argc > 3 && !strcmp(argv[3], "off"))
            rc = lc_links_unregister(msg, (int)sizeof msg);
        else if (argc > 3) {
            fprintf(stderr, "usage: gdl-launcher --cli links [on|off]\n");
            return 2;
        } else
            lc_links_status(msg, (int)sizeof msg);
        printf("%s\n", msg);
        return rc != 0;
    }
    if (!strcmp(cmd, "invite") && argc > 3) {
        char code[7];
        if (!gdl_invite_parse(argv[3], code)) {
            printf("invite    not an invite link\n");
            return 1;
        }
        printf("invite    room %s\n", code);
        return 0;
    }
    if (!strcmp(cmd, "play")) {
        char err[600];
        int code = 0;
        if (lc_play(err, sizeof err, 1, &code) != 0) {
            fprintf(stderr, "launcher: %s\n", err);
            return 1;
        }
        return code;
    }
    fprintf(stderr, "usage: gdl-launcher --cli paths | hw | get <setting> | set <setting> <value> | play |\n"
                    "       disc [<path>|auto] | portable [on|off] | screenshot <state|all> <png|dir> [scale] [seconds] | version | update check|apply |\n"
                    "       saves ...\n");
    return 2;
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    /* As in the game (win_crash.c): a drive with nothing in it answers "not
     * there" at once, with no box of Windows' own asking for a disk. Its
     * SEM_NOGPFAULTERRORBOX is left out: the game writes a crash report of
     * its own, but of the launcher's crashes only Windows keeps a record. */
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
#endif
    /* What the last update left: the swapped-out launcher and the rest. */
    lc_update_cleanup();
    if (argc > 1 && !strcmp(argv[1], "--cli")) {
#ifdef _WIN32
        /* A window program has no console: print to the one it ran from,
         * unless the output already goes to a file or a pipe. */
        DWORD t = GetFileType(GetStdHandle(STD_OUTPUT_HANDLE));
        if (t != FILE_TYPE_DISK && t != FILE_TYPE_PIPE && AttachConsole(ATTACH_PARENT_PROCESS)) {
            freopen("CONOUT$", "w", stdout);
            freopen("CONOUT$", "w", stderr);
        }
#endif
        return cli(argc, argv);
    }
    if (argc > 1 && !strcmp(argv[1], "--dev"))
        launcher_gui_set_dev(1);
    /* An invite link (the system starts the launcher with it, lc_links.c):
     * straight into the room, no window. Only a link of exactly the right
     * shape counts; anything else opens the window as usual. */
    if (argc > 1 && !strncmp(argv[1], GDL_INVITE_SCHEME ":", sizeof GDL_INVITE_SCHEME)) {
        char code[7];
        static char err[600];
        if (!gdl_invite_parse(argv[1], code)) {
            launcher_gui_set_notice("That invite link isn't right",
                                    "Ask for the link again, or type the room's code under Join online.");
        } else {
            printf("launcher: invite link: room %s\n", code);
            gdl_config_load(); /* where gdl.ini and last-run.log are, as Play has them */
            if (lc_invite_play(code, err, sizeof err) == 0)
                return 0;
            launcher_gui_set_notice("The invite didn't open the game", err);
        }
    }
    return launcher_gui_run();
}
