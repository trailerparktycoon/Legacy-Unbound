/* The game builds' start screen (gdl.exe from GDL_GAME_C, and gdl.nro):
 * Play, Host a LAN game or Join a LAN game, then the lobby while the
 * consoles gather (src/platform/xdk/xapi/net.c, docs/netplay.md). Drawn by
 * the launcher's code (launcher/ui_net.c) into a canvas, which goes to the
 * window as a texture through a framebuffer blit, before the game has
 * touched GL.
 *
 * Shown to a player only: never headless, with GDL_FRAMES (tests and
 * hardware runs) or with GDL_START_SCREEN=0 ([net] start_screen in
 * gdl.ini). With GDL_NET set the menu is skipped and the lobby shows.
 *
 * On the Switch a release build also looks for a newer release while the
 * menu shows, and offers it (Y on the Xbox pad, X on the Switch's): gdl.nro
 * downloads next to the running one, is checked against SHA256SUMS,
 * replaces it, and the game starts again (docs/updater.md). */
#include "gdl_gl.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_update.h"
#include "ui_draw.h"
#include "ui_font.h"
#include "ui_net.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __SWITCH__
#include <switch.h>
extern const char *gdl_nx_self; /* src/platform/sdl/main.c */
int gdl_nx_sockets(void);       /* src/platform/switch/nx_init.c */
void gdl_nx_sockets_exit(void);
#endif

void gdl_start_screen(void);

#define W ((int)UI_NET_W)
#define H ((int)UI_NET_H)

enum { B_UP = 1, B_DOWN = 2, B_OK = 4, B_BACK = 8, B_START = 16, B_Y = 32, B_LEFT = 64, B_RIGHT = 128 };

static struct {
    uint32_t *px, *rgba;
    GLuint tex, fbo;
    UiCanvas c;
    UiNet s;
    SDL_Window *win;
    uint64_t start, last_draw;
    unsigned held;
} g;

static int screen_open(void)
{
    const char *glyphs = gdl_setting_or_default("GDL_GLYPHS");

    g.win = SDL_GL_GetCurrentWindow();
    if (!g.win || !gdl_gl_ready() || ui_font_init() != 0)
        return -1;
    g.px = (uint32_t *)malloc((size_t)W * H * 4);
    g.rgba = (uint32_t *)malloc((size_t)W * H * 4);
    if (!g.px || !g.rgba) {
        free(g.px);
        free(g.rgba);
        g.px = g.rgba = NULL;
        return -1;
    }
    ui_canvas_init(&g.c, g.px, W, H, 1.0f);
    memset(&g.s, 0, sizeof g.s);
    g.s.switch_buttons = glyphs && SDL_strcasecmp(glyphs, "switch") == 0;
    g.s.address = gdl_setting("GDL_NET_ADDRESS");
    g.start = SDL_GetTicks64();
    GLF(GenTextures)(1, &g.tex);
    GLF(BindTexture)(GL_TEXTURE_2D, g.tex);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    GLF(GenFramebuffers)(1, &g.fbo);
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, g.fbo);
    GLF(FramebufferTexture2D)(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.tex, 0);
    GLF(Disable)(GL_SCISSOR_TEST);
    return 0;
}

/* The canvas to the window, at most 30 times a second. */
static void screen_present(void)
{
    uint64_t now = SDL_GetTicks64();
    int dw = 0, dh = 0, bw, bh, bx, by, i;

    if (now - g.last_draw < 33)
        return;
    g.last_draw = now;
    g.s.t = 30.0 + (double)(now - g.start) / 1000.0;
    ui_net_draw(&g.c, &g.s);
    for (i = 0; i < W * H; i++) {
        uint32_t v = g.px[i];
        uint8_t *o = (uint8_t *)&g.rgba[i];
        o[0] = (uint8_t)(v >> 16);
        o[1] = (uint8_t)(v >> 8);
        o[2] = (uint8_t)v;
        o[3] = 255;
    }
    GLF(BindTexture)(GL_TEXTURE_2D, g.tex);
    GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, g.rgba);
    SDL_GL_GetDrawableSize(g.win, &dw, &dh);
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, g.fbo);
    GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, 0);
    GLF(Viewport)(0, 0, dw, dh);
    GLF(ClearColor)(0, 0, 0, 1);
    GLF(Clear)(GL_COLOR_BUFFER_BIT);
    /* 16:9, letterboxed; the canvas's first row is the top. */
    bw = dw;
    bh = dw * H / W;
    if (bh > dh) {
        bh = dh;
        bw = dh * W / H;
    }
    bx = (dw - bw) / 2;
    by = (dh - bh) / 2;
    GLF(BlitFramebuffer)(0, 0, W, H, bx, by + bh, bx + bw, by, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    SDL_GL_SwapWindow(g.win);
}

static void screen_close(void)
{
    /* GL as the game expects to find it, and the screen black. */
    GLF(BindFramebuffer)(GL_FRAMEBUFFER, 0);
    GLF(DeleteFramebuffers)(1, &g.fbo);
    GLF(BindTexture)(GL_TEXTURE_2D, 0);
    GLF(DeleteTextures)(1, &g.tex);
    GLF(Clear)(GL_COLOR_BUFFER_BIT);
    SDL_GL_SwapWindow(g.win);
    free(g.px);
    free(g.rgba);
    g.px = g.rgba = NULL;
}

/* Buttons pressed since the last call, from this console's pad 0 and the
 * keyboard (the game's own bindings: Enter is START, Z is A, X is B). */
static unsigned pressed(void)
{
    GdlNetPad p;
    unsigned now = 0, down;

    gdl_pad_local_state(&p);
    if ((p.buttons & 0x0001) || p.ly > 16000)
        now |= B_UP;
    if ((p.buttons & 0x0002) || p.ly < -16000)
        now |= B_DOWN;
    if (p.analog[0] > 128)
        now |= B_OK;
    if (p.analog[1] > 128 || (p.buttons & 0x0020))
        now |= B_BACK;
    if (p.buttons & 0x0010)
        now |= B_START;
    if (p.analog[3] > 128)
        now |= B_Y;
    if ((p.buttons & 0x0004) || p.lx < -16000)
        now |= B_LEFT;
    if ((p.buttons & 0x0008) || p.lx > 16000)
        now |= B_RIGHT;
    down = now & ~g.held;
    g.held = now;
    return down;
}

static int lobby_hook(const GdlNetLobby *l)
{
    unsigned b = pressed();

    g.s.page = UI_NET_LOBBY;
    g.s.mode = l->mode;
    g.s.stage = l->stage;
    g.s.players = l->players;
    g.s.you = l->you;
    g.s.where = l->where;
    g.s.note = l->note;
    g.s.online = l->online;
    memcpy(g.s.path, l->path, sizeof g.s.path);
    memcpy(g.s.ping, l->ping, sizeof g.s.ping);
    g.s.delay = l->delay;
    g.s.delay_auto = l->delay_auto;
    screen_present();
    if (b & B_BACK)
        return GDL_NET_CANCEL;
    if (l->mode == 1 && (b & (B_START | B_OK)))
        return GDL_NET_BEGIN;
    return GDL_NET_KEEP;
}

/* A desync stopped the session: say so over the game until the player
 * presses a button or closes the window; then the game exits. */
static void desync_hook(unsigned frame, const char *report)
{
    if (screen_open() != 0)
        return;
    g.s.page = UI_NET_DESYNC;
    g.s.desync_frame = frame;
    g.s.note = report;
    g.held = ~0u;
    for (;;) {
        if (!gdl_platform_poll())
            break;
        if (pressed() & (B_OK | B_BACK | B_START))
            break;
        screen_present();
        SDL_Delay(5);
    }
}

/* src/platform/gl/gl_d3d.c: the last frame again, with a band over it. */
int gdl_d3d_show_notice(int width, int height, const uint32_t *rgba, int bw, int bh);

/* A frame waits for another console: "Waiting for player 2" over the
 * game's last frame, until the frame goes on. GDL_NET_SHOT=<file.ppm>
 * saves the first one shown (headless runs draw to a hidden window). */
static void notice_hook(const char *text, const char *line)
{
    enum { NW = (int)UI_NET_NOTICE_W, NH = (int)UI_NET_NOTICE_H };
    static uint32_t px[NW * NH], rgba[NW * NH];
    static int fonts = -1, shot;
    static UiCanvas c;
    SDL_Window *win = SDL_GL_GetCurrentWindow();
    int dw = 0, dh = 0, i;

    if (!win || !gdl_gl_ready())
        return;
    if (fonts < 0) {
        fonts = ui_font_init() == 0;
        ui_canvas_init(&c, px, NW, NH, 1.0f);
    }
    if (!fonts)
        return;
    ui_net_notice(&c, text, line, (double)SDL_GetTicks64() / 1000.0);
    for (i = 0; i < NW * NH; i++) {
        uint32_t v = px[i];
        uint8_t *o = (uint8_t *)&rgba[i];
        o[0] = (uint8_t)(v >> 16);
        o[1] = (uint8_t)(v >> 8);
        o[2] = (uint8_t)v;
        o[3] = 255;
    }
    SDL_GL_GetDrawableSize(win, &dw, &dh);
    if (!gdl_d3d_show_notice(dw, dh, rgba, NW, NH))
        return;
    if (!shot) {
        const char *path = getenv("GDL_NET_SHOT");
        shot = 1;
        if (path && *path && gdl_gl_save_window(path, dw, dh) == 0)
            printf("gdl: net: the notice \"%s\" saved to %s\n", text, path);
    }
    SDL_GL_SwapWindow(win);
}

/* The session ended because another console left (the host ended it):
 * say so until the player presses a button or closes the window; then the
 * game exits. Back to the start screen mid-game is a later step. */
static void end_hook(const char *title, const char *line)
{
    if (screen_open() != 0)
        return;
    g.s.page = UI_NET_ENDED;
    g.s.end_title = title;
    g.s.end_line = line;
    g.held = ~0u;
    for (;;) {
        if (!gdl_platform_poll())
            break;
        if (pressed() & (B_OK | B_BACK | B_START))
            break;
        screen_present();
        SDL_Delay(5);
    }
}

/* The canvas as it is to a PPM file (GDL_NET_SHOT, for headless tests). */
static void save_canvas(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6 %d %d 255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        unsigned char b[3] = {(unsigned char)(g.px[i] >> 16), (unsigned char)(g.px[i] >> 8), (unsigned char)g.px[i]};
        fwrite(b, 1, 3, f);
    }
    fclose(f);
    printf("gdl: net: the page saved to %s\n", path);
}

/* The host couldn't let this console in (another build, or no room): say
 * why until a button is pressed. back: the press goes back to the start
 * screen, else the game closes after it. Headless, with GDL_NET_SHOT the
 * page is saved and there is no wait. 1 if there was something to say. */
static int refused_page(int back)
{
    const char *line = NULL, *title = gdl_net_refused(&line), *shot = getenv("GDL_NET_SHOT");

    if (!title)
        return 0;
    printf("gdl: net: shown: %s\n", title);
    fflush(stdout);
    g.s.page = UI_NET_REFUSED;
    g.s.end_title = title;
    g.s.end_line = line;
    g.s.end_back = back;
    g.held = ~0u;
    if (shot && *shot) {
        g.s.t = 31.0;
        ui_net_draw(&g.c, &g.s);
        save_canvas(shot);
    }
    if (gdl_config.headless)
        return 1;
    for (;;) {
        if (!gdl_platform_poll())
            break;
        if (pressed() & (B_OK | B_BACK | B_START))
            break;
        screen_present();
        SDL_Delay(5);
    }
    g.held = ~0u;
    return 1;
}

/* The codes' letters (server/proto.go): no I, L, O, 0 or 1. */
static const char room_letters[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";

/* A key typed on the keyboard since the last call: a code letter, '\b'
 * for Backspace, or 0 (Enter is START, read with the pad). Read from the key state, as the
 * game's own keyboard is (no text input events reach the start screen). */
static int typed(void)
{
    static Uint8 was[SDL_NUM_SCANCODES];
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    int got = 0;

    for (int sc = 0; sc < SDL_NUM_SCANCODES; sc++) {
        int c = 0;
        if (!k[sc] || was[sc]) {
            was[sc] = k[sc];
            continue;
        }
        was[sc] = 1;
        if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z)
            c = 'A' + (sc - SDL_SCANCODE_A);
        else if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9)
            c = '1' + (sc - SDL_SCANCODE_1);
        else if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9)
            c = '1' + (sc - SDL_SCANCODE_KP_1);
        else if (sc == SDL_SCANCODE_BACKSPACE)
            c = '\b';
        if (c && (c == '\b' || strchr(room_letters, c)))
            got = c;
    }
    return got;
}

/* Join online: the room code, from the keyboard or the pad (up and down
 * pick each letter, left and right move). 1 with six letters in code, 0
 * when the player backed out. */
static int code_entry(char *code)
{
    int n = (int)strlen(room_letters);

    g.s.page = UI_NET_CODE;
    memset(g.s.code, 0, sizeof g.s.code);
    g.s.code_pos = 0;
    if (!code[0])
        g.s.note = NULL; /* else the last try's note: why it failed */
    g.held = ~0u;
    typed();
    for (;;) {
        unsigned b;
        int c, pos = g.s.code_pos;
        char *ch = &g.s.code[pos];

        if (!gdl_platform_poll()) {
            screen_close();
            exit(0);
        }
        b = pressed();
        c = typed();
        if (c) {
            /* Z and X on the keyboard are also the game's A and B. */
            b &= ~(unsigned)(B_OK | B_BACK);
            if (c == '\b') {
                if (!*ch && pos > 0)
                    ch = &g.s.code[--g.s.code_pos];
                *ch = 0;
            } else {
                *ch = (char)c;
                if (pos < 5)
                    g.s.code_pos++;
            }
        }
        if (b & (B_UP | B_DOWN)) {
            const char *at = *ch ? strchr(room_letters, *ch) : NULL;
            int i = !at ? (b & B_UP ? 0 : n - 1) : ((int)(at - room_letters) + (b & B_UP ? 1 : n - 1)) % n;
            *ch = room_letters[i];
        }
        if ((b & B_LEFT) && pos > 0)
            g.s.code_pos--;
        if ((b & B_RIGHT) && pos < 5 && *ch)
            g.s.code_pos++;
        if (b & B_BACK)
            return 0;
        if (b & (B_OK | B_START)) {
            if (strlen(g.s.code) == 6) {
                memcpy(code, g.s.code, 7);
                return 1;
            }
            if (*ch && pos < 5)
                g.s.code_pos++;
        }
        screen_present();
        SDL_Delay(5);
    }
}

/* A session: 0 once it started, else back to the menu. */
static int run_lobby(void)
{
    int r;

    gdl_net_lobby_hook = lobby_hook;
    g.held = ~0u; /* the press that chose this is not the next one */
    r = gdl_net_start();
    gdl_net_lobby_hook = NULL;
    if (r == 0 && gdl_net_active()) {
        gdl_net_desync_hook = desync_hook;
        gdl_net_end_hook = end_hook;
    }
    return r == 0 && gdl_net_active() ? 0 : -1;
}

/* ---- updates (the Switch; docs/updater.md) ---- */

enum { UPD_NONE, UPD_CHECKING, UPD_AVAILABLE, UPD_DOWNLOADING, UPD_READY, UPD_FAILED };

static struct {
    volatile int state;
    GdlRelease rel;
    char err[400];
    char path[512], next[540]; /* this NRO, and the new one beside it */
    volatile long long got, total;
    volatile int quit;     /* exit: the download stops at its next block */
    SDL_Thread *thread;    /* the check or the download, joined at exit */
} upd;

/* At exit, before the platform's own shutdown (atexit runs the other way
 * round): no thread of this run may outlive it, and libcurl's TLS service
 * is closed, since the Homebrew Menu starts the next NRO in this same
 * process (docs/switch.md, "Starting again from the Homebrew Menu"). A
 * check still waiting on its connection holds the exit up to its 15 s
 * connect timeout. */
static void upd_join(void)
{
    upd.quit = 1;
    if (upd.thread) {
        SDL_WaitThread(upd.thread, NULL);
        upd.thread = NULL;
    }
    gdl_http_cleanup();
}

/* A finished check or download's thread, joined before the next starts. */
static int upd_start(SDL_ThreadFunction fn, const char *name)
{
    static int registered;

    if (upd.thread) {
        SDL_WaitThread(upd.thread, NULL);
        upd.thread = NULL;
    }
    if (!registered) {
        atexit(upd_join);
        registered = 1;
    }
    upd.thread = SDL_CreateThread(fn, name, NULL);
    return upd.thread ? 0 : -1;
}

/* gdl.ini's folder, where update-token.txt may be. */
static const char *user_dir(void)
{
    static char d[1024];
    size_t n;

    snprintf(d, sizeof d, "%s", gdl_config_path());
    n = strlen(d);
    while (n > 0 && d[n - 1] != '/' && d[n - 1] != '\\')
        n--;
    while (n > 0 && (d[n - 1] == '/' || d[n - 1] == '\\'))
        n--;
    d[n] = 0;
    return d[0] ? d : NULL;
}

static int SDLCALL upd_check_thread(void *u)
{
    int newer = 0;

    (void)u;
    if (gdl_update_fetch(gdl_update_url(gdl_setting("GDL_UPDATE_URL")), gdl_update_token(user_dir()), &upd.rel,
                         &newer, upd.err, (int)sizeof upd.err) != 0) {
        printf("gdl: update check: %s\n", upd.err);
        upd.state = UPD_NONE;
    } else if (!newer) {
        printf("gdl: update check: v%s is the latest\n", gdl_update_current());
        upd.state = UPD_NONE;
    } else if (!gdl_update_notify_only(gdl_setting("GDL_UPDATE_MODE")) &&
               (!gdl_release_asset(&upd.rel, "gdl.nro") || !gdl_release_asset(&upd.rel, "SHA256SUMS"))) {
        printf("gdl: update check: v%s has no gdl.nro and SHA256SUMS\n", upd.rel.version);
        upd.state = UPD_NONE;
    } else {
        printf("gdl: update check: v%s is available\n", upd.rel.version);
        upd.state = UPD_AVAILABLE;
    }
    fflush(stdout);
    return 0;
}

static int upd_progress(void *u, long long got, long long total)
{
    (void)u;
    upd.got = got;
    upd.total = total;
    return upd.quit;
}

static int SDLCALL upd_download_thread(void *u)
{
    (void)u;
    /* Writes only gdl.nro.new beside this NRO: saves, settings, the disc
     * and the data built from it on first run are never touched. */
    upd.state = gdl_update_self_download(&upd.rel, "gdl.nro", upd.path, gdl_update_token(user_dir()), upd_progress,
                                         NULL, upd.err, (int)sizeof upd.err) == 0
                    ? UPD_READY
                    : UPD_FAILED;
    return 0;
}

/* Looks for a newer release on a thread while the menu shows: release
 * builds on the Switch only ([update] check = 0 turns it off), and only
 * when this NRO's own path on the SD card is known. */
static void upd_begin(void)
{
#ifdef __SWITCH__
    const char *on = gdl_setting("GDL_UPDATE_CHECK");
    const char *self = gdl_nx_self;
    size_t n = self ? strlen(self) : 0;

    if (!gdl_version_is_release(gdl_update_current()) || (on && !strcmp(on, "0")) || !gdl_http_available())
        return;
    if (gdl_update_notify_only(gdl_setting("GDL_UPDATE_MODE"))) {
        self = "sdmc:/switch/gdl.nro"; /* never written in notify mode */
        n = strlen(self);
    }
    if (n < 5 || strncmp(self, "sdmc:/", 6) != 0 || strcmp(self + n - 4, ".nro") != 0) {
        printf("gdl: update check: this NRO's path isn't known (%s)\n", self ? self : "no argv[0]");
        return;
    }
    /* The sockets come up here, on the main thread, as the LAN screens
     * bring them up: started first on the check thread, libnx faulted in
     * socketInitialize (tmemCreate) on hardware, once the update had
     * restarted the NRO without nxlink's sockets already up. */
    if (gdl_nx_sockets() != 0) {
        printf("gdl: update check: no network\n");
        return;
    }
    snprintf(upd.path, sizeof upd.path, "%s", self);
    snprintf(upd.next, sizeof upd.next, "%s.new", self);
    upd.state = UPD_CHECKING;
    if (upd_start(upd_check_thread, "update-check") != 0)
        upd.state = UPD_NONE;
#endif
}

/* The new gdl.nro is checked and beside this one: it takes this one's
 * place, and the loader starts it next. */
static void upd_finish(void)
{
#ifdef __SWITCH__
    static char argv[560], note[200];
    const char *restart;

    romfsExit(); /* the romfs is read from this NRO's file */
    if (gdl_update_replace(upd.path, upd.next, upd.err, (int)sizeof upd.err) != 0) {
        romfsInit();
        remove(upd.next);
        g.s.update_step = UI_NET_UPD_FAILED;
        g.s.update_note = upd.err;
        return;
    }
    printf("gdl: updated %s to v%s\n", upd.path, upd.rel.version);
    fflush(stdout);
    /* Nothing this run handed a system service may outlive it: the loader
     * starts the next NRO in this same process. On the test Switch the restarted
     * NRO twice faulted writing fresh heap memory (docs/updater.md). */
    gdl_http_cleanup();
    gdl_nx_sockets_exit();
    restart = gdl_setting_or_default("GDL_UPDATE_RESTART");
    if (restart && !strcmp(restart, "1") && envHasNextLoad()) {
        snprintf(argv, sizeof argv, "\"%s\"", upd.path);
        if (R_SUCCEEDED(envSetNextLoad(upd.path, argv))) {
            printf("gdl: update: starting v%s\n", upd.rel.version);
            fflush(stdout);
            g.s.update_step = UI_NET_UPD_RESTART;
            g.s.update_note = "Starting the new version.";
            g.last_draw = 0;
            screen_present();
            screen_close();
            gdl_platform_shutdown();
            exit(0);
        }
    }
    /* The default ([update] restart = 0): quit, and the player starts the
     * new version from a fresh Homebrew Menu. A second gdl.nro started in
     * the same Homebrew Menu session crashes (docs/updater.md, known
     * issue), so the menu must be closed first. */
    snprintf(note, sizeof note, "Updated. Close the Homebrew Menu (HOME, then X) and start the game again.");
    g.s.update_step = UI_NET_UPD_RESTART;
    g.s.update_note = note;
#endif
}

/* The update page: ask, download, then restart or say why not. */
static void upd_page(void)
{
    g.s.page = UI_NET_UPDATE;
    g.s.update_step = UI_NET_UPD_ASK;
    g.s.update_note = NULL;
    if (gdl_update_notify_only(gdl_setting("GDL_UPDATE_MODE"))) {
        /* Notify mode: the release page, nothing downloaded. */
        g.s.update_step = UI_NET_UPD_NOTIFY;
        g.s.update_note = upd.rel.page;
    }
    g.s.update_frac = 0;
    g.held = ~0u;
    for (;;) {
        unsigned b;

        if (!gdl_platform_poll()) {
            screen_close();
            exit(0);
        }
        b = pressed();
        if (g.s.update_step == UI_NET_UPD_ASK) {
            if (b & B_BACK)
                break;
            if (b & (B_OK | B_START)) {
                upd.got = 0;
                upd.total = -1;
                upd.state = UPD_DOWNLOADING;
                if (upd_start(upd_download_thread, "update") == 0) {
                    g.s.update_step = UI_NET_UPD_DOWNLOADING;
                } else {
                    upd.state = UPD_AVAILABLE;
                }
            }
        } else if (g.s.update_step == UI_NET_UPD_DOWNLOADING) {
            g.s.update_frac = upd.total > 0 ? (double)upd.got / (double)upd.total : 0.0;
            if (upd.state == UPD_READY) {
                upd_finish();
            } else if (upd.state == UPD_FAILED) {
                printf("gdl: update: %s\n", upd.err);
                fflush(stdout);
                g.s.update_step = UI_NET_UPD_FAILED;
                g.s.update_note = upd.err;
            }
        } else if (g.s.update_step == UI_NET_UPD_FAILED || g.s.update_step == UI_NET_UPD_NOTIFY) {
            if (b & (B_BACK | B_OK | B_START)) {
                upd.state = UPD_AVAILABLE;
                break;
            }
        } else if (b & (B_OK | B_BACK | B_START)) {
            screen_close();
            exit(0);
        }
        screen_present();
        SDL_Delay(5);
    }
    g.s.page = UI_NET_MENU;
    g.held = ~0u;
}

void gdl_start_screen(void)
{
    const char *frames = getenv("GDL_FRAMES"), *on = gdl_setting("GDL_START_SCREEN");
    uint64_t quit_at;
    int quit_secs;

    if (gdl_config.headless || (frames && *frames && strcmp(frames, "0") != 0) || (on && strcmp(on, "0") == 0) ||
        screen_open() != 0) {
        /* Headless too: the notice draws to the hidden window. */
        gdl_net_notice_hook = notice_hook;
        if (gdl_config.net)
            gdl_net_start();
        /* Refused by the host: say why (no start screen to go back to),
         * then close rather than play alone without saying so. */
        if (gdl_net_refused(NULL) && screen_open() == 0) {
            const char *m = gdl_setting("GDL_NET");
            g.s.online = m && strstr(m, "online") != NULL;
            refused_page(0);
            screen_close();
            printf("gdl: net: the host didn't let this console in; the game closes\n");
            fflush(stdout);
            exit(5);
        }
        return;
    }
    gdl_net_notice_hook = notice_hook;
    printf("gdl: start screen\n");
    fflush(stdout);
    if (gdl_config.net && run_lobby() == 0) {
        screen_close();
        return;
    }
    gdl_config.net = 0;
    g.s.page = UI_NET_MENU;
    g.s.server = gdl_setting("GDL_NET_SERVER");
    g.held = ~0u;
    upd_begin();
    /* Hardware tests: GDL_START_SCREEN_SECS=<n> quits from the menu after
     * n seconds, once any update check has finished, as a player leaving
     * the update page does (two launches in one Homebrew Menu session,
     * docs/switch.md). GDL_FRAMES skips this screen, and the check with it. */
    quit_secs = getenv("GDL_START_SCREEN_SECS") ? atoi(getenv("GDL_START_SCREEN_SECS")) : 0;
    quit_at = SDL_GetTicks64() + (uint64_t)quit_secs * 1000u;
    for (;;) {
        unsigned b;

        if (!gdl_platform_poll() ||
            (quit_secs > 0 && SDL_GetTicks64() >= quit_at && upd.state != UPD_CHECKING)) {
            if (quit_secs > 0)
                printf("gdl: start screen: quit (GDL_START_SCREEN_SECS=%d)\n", quit_secs);
            fflush(stdout);
            screen_close();
            exit(0);
        }
        b = pressed();
        g.s.page = UI_NET_MENU;
        g.s.update_version = upd.state == UPD_AVAILABLE ? upd.rel.version : NULL;
        if ((b & B_Y) && g.s.update_version) {
            upd_page();
            continue;
        }
        if (b & B_UP)
            g.s.sel = (g.s.sel + UI_NET_ITEMS - 1) % UI_NET_ITEMS;
        if (b & B_DOWN)
            g.s.sel = (g.s.sel + 1) % UI_NET_ITEMS;
        if (b & (B_OK | B_START)) {
            if (g.s.sel == UI_NET_PLAY)
                break;
            if (g.s.sel >= UI_NET_HOST_ONLINE) {
                static char code[7 + 160];
                if (!g.s.server || !*g.s.server) {
                    screen_present();
                    SDL_Delay(5);
                    continue;
                }
                if (g.s.sel == UI_NET_JOIN_ONLINE && !code_entry(code)) {
                    g.held = ~0u;
                    continue;
                }
                gdl_net_set_online(g.s.sel == UI_NET_HOST_ONLINE ? "" : code);
                gdl_net_configure(g.s.sel == UI_NET_HOST_ONLINE ? 1 : 2);
            } else {
                gdl_net_set_online(NULL);
                gdl_net_configure(g.s.sel == UI_NET_HOST ? 1 : 2);
            }
            if (run_lobby() == 0)
                break;
            refused_page(1); /* the host had another build, or was full */
            g.held = ~0u;
        }
        screen_present();
        SDL_Delay(5);
    }
    printf("gdl: start screen: %s\n", gdl_net_active() ? (g.s.online ? "an online game" : "a LAN game") : "play");
    fflush(stdout);
    screen_close();
}
