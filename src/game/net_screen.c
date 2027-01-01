/* The game builds' start screen (gdl.exe from GDL_GAME_C, and gdl.nro):
 * Play, Host a LAN game or Join a LAN game, then the lobby while the
 * consoles gather (src/platform/xdk/xapi/net.c, docs/netplay.md). Drawn by
 * the launcher's code (launcher/ui_net.c) into a canvas of the window's own
 * pixels, which goes to the window as a texture through a framebuffer blit,
 * before the game has touched GL.
 *
 * Shown to a player only: never headless, with GDL_FRAMES (tests and
 * hardware runs) or with GDL_START_SCREEN=0 ([net] start_screen in
 * gdl.ini). With GDL_NET set the menu is skipped and the lobby shows.
 * GDL_NET_LOBBY_FRAMES draws the lobby (only) in those cases too.
 *
 * On the Switch a release build also looks for a newer release while the
 * menu shows, and offers it (Y on the Xbox pad, X on the Switch's): gdl.nro
 * downloads next to the running one, is checked against SHA256SUMS,
 * replaces it, and the game quits for the player to start it again (or,
 * with [update] restart = 1, starts it itself; docs/updater.md).
 *
 * The menu's X button (the Switch's Y) is "Report a problem" (docs/report.md,
 * launcher/ui_report.c), and the first start after a crash asks whether to
 * report it.
 *
 * Controls, the menu's last item, says what each button does in the game
 * (controls_help.c); a new player also gets it once before the first Play. */
#include "gdl_buttons.h"
#include "gdl_controls_help.h"
#include "gdl_disc_pick.h"
#include "gdl_gl.h"
#include "gdl_invite.h"
#include "gdl_room_keys.h"
#include "gdl_net.h"
#include "gdl_pad_layout.h"
#include "gdl_platform.h"
#include "gdl_report.h"
#include "gdl_rt.h"
#include "gdl_run.h"
#include "gdl_system_back.h"
#include "gdl_update.h"
#include "gfx_restart.h"
#include "ui_disc.h"
#include "ui_draw.h"
#include "ui_font.h"
#include "ui_net.h"
#include "ui_report.h"
#include "ui_saves.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __SWITCH__
#include <switch.h>
extern const char *gdl_nx_self; /* src/platform/sdl/main.c */
int gdl_nx_sockets(void);       /* src/platform/switch/nx_init.c */
void gdl_nx_sockets_exit(void);
#elif defined(__ANDROID__)
#include <SDL_system.h>
#include <jni.h>
#endif

void gdl_start_screen(void);

#define W ((int)UI_NET_W)
#define H ((int)UI_NET_H)

enum {
    B_UP = 1, B_DOWN = 2, B_OK = 4, B_BACK = 8, B_START = 16, B_Y = 32, B_LEFT = 64, B_RIGHT = 128, B_X = 256,
    B_R = 512 /* the right shoulder button */
};

static struct {
    uint32_t *px, *rgba; /* the canvas, and its pixels in GL's byte order */
    int w, h;            /* the canvas's size in pixels, the texture's too */
    int plain;           /* tests: one pixel a unit whatever the window */
    int pictures;        /* since the canvas got its size, and the quickest */
    double quickest;     /* of them, in ms (canvas_pace) */
    GLuint tex, fbo;
    UiCanvas c;
    UiNet s;
    SDL_Window *win;
    uint64_t start, last_draw;
    unsigned held;
    UiReport *report; /* the report's pages show instead of ui_net's */
    UiSaves *saves;   /* so do the saves pages */
    UiDisc *disc;     /* and the Game files page */
} g;

/* A canvas of w x h pixels that shows the whole page. -1, and the old one
 * kept, when there is no memory for it. */
static int canvas_size(int w, int h)
{
    uint32_t *px, *rgba;

    if (g.px && g.w == w && g.h == h)
        return 0;
    px = (uint32_t *)malloc((size_t)w * h * 4);
    rgba = (uint32_t *)malloc((size_t)w * h * 4);
    if (!px || !rgba) {
        free(px);
        free(rgba);
        return -1;
    }
    free(g.px);
    free(g.rgba);
    g.px = px;
    g.rgba = rgba;
    g.w = w;
    g.h = h;
    g.pictures = 0;
    ui_font_flush();
    ui_canvas_init(&g.c, px, w, h, SDL_max(w / UI_NET_W, h / UI_NET_H));
    ui_clear(&g.c, UI_RGB(0, 0, 0));
    return 0;
}

/* The page is drawn at the window's own pixels, so it is as sharp as the
 * screen, up to this many pixels a unit: 4K, or what a slower machine
 * keeps up with (canvas_pace). Past that, and in a window smaller than the
 * layout, the blit scales it. */
static float scale_most = 4.0f;

static void canvas_fit(int w, int h)
{
    if (g.plain || w < W)
        w = W, h = H;
    else if (w > (int)(W * scale_most))
        w = (int)(W * scale_most), h = (int)(H * scale_most);
    if ((w != g.w || h != g.h) && canvas_size(w, h) == 0 && !g.plain)
        printf("gdl: start screen: drawn at %d x %d\n", w, h);
}

/* ms: what a picture took. When even the quickest of eight took too long,
 * the next ones have as many pixels as fit in the time. */
#define SLOW_MS 50.0 /* 20 pictures a second */
static void canvas_pace(double ms)
{
    if (g.pictures++ == 0 || ms < g.quickest)
        g.quickest = ms;
    if (g.pictures < 8)
        return;
    g.pictures = 0;
    if (g.quickest > SLOW_MS && g.c.scale > 1.0f) {
        scale_most = SDL_max(1.0f, g.c.scale * (float)SDL_sqrt(0.8 * SLOW_MS / g.quickest));
        printf("gdl: start screen: %.0f ms a picture at %d x %d; fewer pixels from here\n", g.quickest, g.w, g.h);
    }
}

static int screen_open(void)
{
    gdl_rt_release(); /* this screen draws itself */
    g.win = SDL_GL_GetCurrentWindow();
    if (!g.win || !gdl_gl_ready() || ui_font_init() != 0)
        return -1;
    g.plain = gdl_config.headless || getenv("GDL_START_SCREEN_SCRIPT");
    if (canvas_size(W, H) != 0) /* screen_present fits it to the window */
        return -1;
    memset(&g.s, 0, sizeof g.s);
    g.s.switch_buttons = gdl_glyphs_switch();
    g.s.address = gdl_setting("GDL_NET_ADDRESS");
    g.start = SDL_GetTicks64();
    GLF(GenTextures)(1, &g.tex);
    GLF(BindTexture)(GL_TEXTURE_2D, g.tex);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLF(TexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, g.w, g.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    GLF(GenFramebuffers)(1, &g.fbo);
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, g.fbo);
    GLF(FramebufferTexture2D)(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g.tex, 0);
    GLF(Disable)(GL_SCISSOR_TEST);
    return 0;
}

/* n canvas pixels as GL's bytes R, G, B, A. to may be from. */
static void to_gl(uint32_t *to, const uint32_t *from, int n)
{
    for (int i = 0; i < n; i++) {
        uint32_t v = from[i];
#if SDL_BYTEORDER == SDL_LIL_ENDIAN
        to[i] = 0xFF000000u | (v & 0xFF) << 16 | (v & 0xFF00) | (v >> 16 & 0xFF);
#else
        to[i] = v << 8 | 0xFF;
#endif
    }
}

/* The page showing now, into a canvas of any size. */
static void page_draw(UiCanvas *c)
{
    if (g.report) {
        g.report->t = g.s.t;
        ui_report_draw(c, g.report, UI_NET_W, UI_NET_H);
    } else if (g.saves) {
        g.saves->t = g.s.t;
        ui_saves_draw(c, g.saves, UI_NET_W, UI_NET_H);
    } else if (g.disc) {
        ui_disc_draw(c, g.disc, UI_NET_W, UI_NET_H);
    } else {
        ui_net_draw(c, &g.s);
    }
}

/* GDL_NET_LOBBY_FRAMES=<folder>: each picture of this screen also goes to
 * <folder>/lobby-<ms>.ppm at 1920 x 1080 (ms since the screen opened), for
 * recording the lobby; headless too, where the screen is otherwise never
 * shown (docs/netplay.md). */
static void frames_save(void)
{
    static uint32_t *big;
    const char *dir = getenv("GDL_NET_LOBBY_FRAMES");
    const int bw = 1920, bh = 1080;
    char path[1024];
    UiCanvas c;
    FILE *f;

    if (!dir || !*dir)
        return;
    if (!big && !(big = (uint32_t *)malloc((size_t)bw * bh * 4)))
        return;
    ui_canvas_init(&c, big, bw, bh, (float)bw / UI_NET_W);
    page_draw(&c);
    snprintf(path, sizeof path, "%s/lobby-%08llu.ppm", dir, (unsigned long long)(g.last_draw - g.start));
    if (!(f = fopen(path, "wb")))
        return;
    fprintf(f, "P6 %d %d 255\n", bw, bh);
    /* RGB in place over the canvas (it is drawn again next time), one write */
    for (int i = 0; i < bw * bh; i++) {
        uint32_t v = big[i];
        unsigned char *o = (unsigned char *)big + i * 3;
        o[0] = (unsigned char)(v >> 16);
        o[1] = (unsigned char)(v >> 8);
        o[2] = (unsigned char)v;
    }
    fwrite(big, 3, (size_t)bw * bh, f);
    fclose(f);
}

/* The canvas to the window, at most 30 times a second. */
static void screen_present(void)
{
    uint64_t now = SDL_GetTicks64(), t0;
    int dw = 0, dh = 0, bw, bh, bx, by;

    if (now - g.last_draw < 33)
        return;
    g.last_draw = now;
    g.s.t = 30.0 + (double)(now - g.start) / 1000.0;
    /* 16:9, letterboxed. */
    SDL_GL_GetDrawableSize(g.win, &dw, &dh);
    bw = dw;
    bh = dw * H / W;
    if (bh > dh) {
        bh = dh;
        bw = dh * W / H;
    }
    bx = (dw - bw) / 2;
    by = (dh - bh) / 2;
    canvas_fit(bw, bh);
    t0 = SDL_GetPerformanceCounter();
    page_draw(&g.c);
    to_gl(g.rgba, g.px, g.w * g.h);
    GLF(BindTexture)(GL_TEXTURE_2D, g.tex);
    GLF(TexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, g.w, g.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, g.rgba);
    canvas_pace((double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    frames_save();
    GLF(BindFramebuffer)(GL_READ_FRAMEBUFFER, g.fbo);
    GLF(BindFramebuffer)(GL_DRAW_FRAMEBUFFER, 0);
    GLF(Viewport)(0, 0, dw, dh);
    GLF(ClearColor)(0, 0, 0, 1);
    GLF(Clear)(GL_COLOR_BUFFER_BIT);
    /* The canvas's first row is the top. */
    GLF(BlitFramebuffer)(0, 0, g.w, g.h, bx, by + bh, bx + bw, by, GL_COLOR_BUFFER_BIT,
                         g.w == bw && g.h == bh ? GL_NEAREST : GL_LINEAR);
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

static void save_canvas(const char *path);

/* GDL_START_SCREEN_SCRIPT=<file>: the start screen driven by a script, for
 * the long screen tour (tools/scripts/screentour_long.py, docs/screen-tour.md),
 * headless and with GDL_FRAMES too, on any platform. Lines, by the time
 * since the screen opened (it runs before the game's frame clock):
 *
 *   <ms> UP|DOWN|LEFT|RIGHT|OK|BACK|START|X|Y|R   that button pressed
 *   <ms> page <name>   a page mark in GDL_UI_TEXTLOG (ui_text_log_page)
 *   <ms> shot <file>   the screen's picture (save_canvas; in GDL_SHOT_DIR)
 *   <ms> end           the run stops here (exit 0)
 *
 * The pads and keyboard are left out while it runs. */
static struct {
    FILE *f;
    int on;
    uint64_t t0, at;
    char what[200];
} scr;

static int script_open(void)
{
    const char *path = getenv("GDL_START_SCREEN_SCRIPT");

    if (!scr.on && path && *path && (scr.f = fopen(path, "r")) != NULL) {
        scr.on = 1;
        scr.t0 = SDL_GetTicks64();
        scr.what[0] = 0;
        printf("gdl: start screen: script %s\n", path);
    }
    return scr.on;
}

/* The script's buttons due by now; its marks and shots done on the way. */
static unsigned script_pressed(void)
{
    static const char *names[] = {"UP", "DOWN", "OK", "BACK", "START", "Y", "LEFT", "RIGHT", "X", "R"};
    unsigned b = 0;
    char line[256], arg[200];
    unsigned long long ms;
    int i;

    for (;;) {
        if (!scr.what[0]) {
            if (!scr.f || !fgets(line, sizeof line, scr.f))
                return b;
            if (line[0] == '#' || sscanf(line, "%llu %199[^\n]", &ms, scr.what) != 2) {
                scr.what[0] = 0;
                continue;
            }
            scr.at = ms;
        }
        if (SDL_GetTicks64() - scr.t0 < scr.at)
            return b;
        if (sscanf(scr.what, "page %199s", arg) == 1) {
            ui_text_log_page(arg);
        } else if (sscanf(scr.what, "shot %199s", arg) == 1) {
            const char *dir = getenv("GDL_SHOT_DIR"); /* as GDL_SHOT_WINDOW's (platform.c) */
            char path[512];
            snprintf(path, sizeof path, "%s%s%s", dir && *dir ? dir : "", dir && *dir ? "/" : "", arg);
            if (g.px)
                save_canvas(path);
        } else if (!strncmp(scr.what, "end", 3)) {
            printf("gdl: start screen: script ends at %llu ms\n", (unsigned long long)scr.at);
            fflush(stdout);
            exit(0);
        } else {
            for (i = 0; i < (int)(sizeof names / sizeof names[0]); i++)
                if (!strcmp(scr.what, names[i])) {
                    /* One button a call: two presses due in one slow frame
                     * (a console's first frames) would merge into one, and
                     * six DOWNs to Saves would stop at Find a game. The rest
                     * wait for the next frames. */
                    if (b)
                        return b;
                    b = 1u << i;
                }
        }
        scr.what[0] = 0;
    }
}

/* Buttons pressed since the last call, from this console's pad 0 and the
 * keyboard (the game's own bindings: Enter is START, Z is A, X is B), or
 * GDL_START_SCREEN_SCRIPT's. */
static unsigned pressed(void)
{
    GdlNetPad p;
    unsigned now = 0, down;

    if (scr.on)
        return script_pressed();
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
    if (p.analog[2] > 128)
        now |= B_X;
    if (p.analog[3] > 128)
        now |= B_Y;
    if (p.analog[4] > 128)
        now |= B_R;
    if ((p.buttons & 0x0004) || p.lx < -16000)
        now |= B_LEFT;
    if ((p.buttons & 0x0008) || p.lx > 16000)
        now |= B_RIGHT;
    down = now & ~g.held;
    g.held = now;
    return down;
}

/* Ctrl (or Cmd on a Mac) and a key on the keyboard, pressed since the
 * last call: C copies, V pastes. */
static int ctrl_held(void)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    return k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_RCTRL] || k[SDL_SCANCODE_LGUI] || k[SDL_SCANCODE_RGUI];
}

static int ctrl_key(SDL_Scancode sc, int *was)
{
#ifdef __SWITCH__
    (void)sc;
    (void)was;
    return 0;
#else
    int now = SDL_GetKeyboardState(NULL)[sc] && ctrl_held();
    int down = now && !*was;
    *was = now;
    return down;
#endif
}

static int copy_pressed(void)
{
    static int was;
    return ctrl_key(SDL_SCANCODE_C, &was);
}

/* The host's room can be shared as an invite link only on the build's own
 * server: the link's page and a friend's game both mean that one. */
static int invite_server(void)
{
    const char *s = gdl_net_server();
    return s && (!SDL_strcasecmp(s, GDL_DEFAULT_SERVER) || !SDL_strcasecmp(s, GDL_DEFAULT_SERVERS));
}

/* A short note over the lobby, for two seconds. */
static uint64_t toast_until;
static void toast(const char *text)
{
    g.s.toast = text;
    toast_until = SDL_GetTicks64() + 2000;
}

/* The room on the clipboard: its invite link, which a friend opens straight
 * into this room (include/gdl_invite.h), or on another server its code. */
static void invite_copy(const GdlNetLobby *l)
{
    int own = invite_server();
    char link[96];

    gdl_invite_link(l->code, link, sizeof link);
    if (SDL_SetClipboardText(own ? link : l->code) != 0) {
        printf("gdl: net: the clipboard didn't take the room: %s\n", SDL_GetError());
        toast(own ? "The link couldn't be copied" : "The code couldn't be copied");
    } else {
        printf("gdl: net: the room %s is on the clipboard\n", own ? "invite link" : "code");
        toast(own ? "Invite link copied" : "Room code copied");
    }
    fflush(stdout);
}

#ifdef __ANDROID__
/* A GameActivity method on the running activity, for the two below. */
static jobject activity_method(JNIEnv **env, const char *name, const char *sig, jmethodID *m)
{
    jobject act;
    jclass cls;

    *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    act = *env ? (jobject)SDL_AndroidGetActivity() : NULL;
    if (!act)
        return NULL;
    cls = (**env)->GetObjectClass(*env, act);
    *m = (**env)->GetMethodID(*env, cls, name, sig);
    (**env)->DeleteLocalRef(*env, cls);
    if (*m)
        return act;
    (**env)->ExceptionClear(*env);
    (**env)->DeleteLocalRef(*env, act);
    return NULL;
}

/* GameActivity.shareInvite: Android's share menu with the room's invite
 * link in it (its code on another server). */
static void invite_share(const GdlNetLobby *l)
{
    JNIEnv *env;
    jmethodID m;
    jobject act = activity_method(&env, "shareInvite", "(Ljava/lang/String;)V", &m);
    char link[96];
    jstring text;

    if (!act)
        return;
    gdl_invite_link(l->code, link, sizeof link);
    text = (*env)->NewStringUTF(env, invite_server() ? link : l->code);
    if (text)
        (*env)->CallVoidMethod(env, act, m, text);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        fprintf(stderr, "gdl: net: no share menu\n");
    }
    if (text)
        (*env)->DeleteLocalRef(env, text);
    (*env)->DeleteLocalRef(env, act);
}

/* GameActivity.takeInvite: the room of an invite link opened while this
 * screen shows. Asking also tells the app that the game can take one now.
 * 1 with the code in code[7]. */
static int invite_opened(char *code)
{
    JNIEnv *env;
    jmethodID m;
    jobject act = activity_method(&env, "takeInvite", "()Ljava/lang/String;", &m);
    jstring got;
    int ok = 0;

    if (!act)
        return 0;
    got = (jstring)(*env)->CallObjectMethod(env, act, m);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        got = NULL;
    }
    if (got) {
        const char *t = (*env)->GetStringUTFChars(env, got, NULL);
        ok = t && strlen(t) == 6 && gdl_invite_code6(t, code);
        if (t)
            (*env)->ReleaseStringUTFChars(env, got, t);
        (*env)->DeleteLocalRef(env, got);
    }
    (*env)->DeleteLocalRef(env, act);
    return ok;
}
#endif

/* An invite link that the system hands to the app itself, which can't start
 * the game straight into the room as the PC's launcher does: Android's
 * (InviteActivity.java). The link that started the game leaves its room in
 * GDL_NET_INVITE; one opened while this screen shows comes from
 * invite_opened. Only a code comes in, checked here again, and all it does
 * is fill in Join online. */
static int invite_env(char *code)
{
    const char *e = getenv("GDL_NET_INVITE");
    return e && strlen(e) == 6 && gdl_invite_code6(e, code);
}

static const char invite_note[] = "This is the room from your invite. Choose Join to go in.";

/* An invite's room into code[7], once each; 0 when there is none. */
static int invite_take(char *code)
{
    static int env_done;
    char got[7];
    int ok = !env_done && invite_env(got);

    env_done = 1;
#ifdef __ANDROID__
    static uint64_t next;
    if (!ok && SDL_GetTicks64() >= next) {
        next = SDL_GetTicks64() + 250;
        ok = invite_opened(got);
    }
#endif
    if (!ok)
        return 0;
    memcpy(code, got, 7);
    printf("gdl: start screen: an invite to an online room\n");
    fflush(stdout);
    return 1;
}

/* The host's picked card: the next joiner in, from `from` in direction d. */
static int next_joiner(unsigned in_mask, int from, int d)
{
    for (int k = 1; k <= 3; k++) {
        int i = ((from - 1 + d * k) % 3 + 3) % 3 + 1;
        if ((in_mask >> i) & 1)
            return i;
    }
    return -1;
}

/* The lobby's room settings into the screen's (ui_net.h). */
static void room_show(const GdlNetLobby *l)
{
    g.s.room_known = l->room_known;
    g.s.room_listed = l->room.listed;
    g.s.room_locked = l->room.locked;
    g.s.room_max = l->room.max_players;
    g.s.room_difficulty = l->room.difficulty;
    g.s.room_mp = l->room.mp_mode;
    g.s.room_best = l->room.best_host;
    g.s.room_changed = l->room_changed;
    gdl_net_room_name(l->room.name, g.s.room_name, (int)sizeof g.s.room_name);
}

/* The host's settings panel: up and down pick a row, left and right
 * change it (A gives the name row a new name), B or X closes it. */
static void settings_input(const GdlNetLobby *l, unsigned b)
{
    int rows[UI_NET_ROWS], n = ui_net_room_rows(&g.s, rows), at = 0, d = 0;
    GdlNetRoom r = l->room;

    for (int i = 0; i < n; i++)
        if (rows[i] == g.s.settings_row)
            at = i;
    if (b & B_UP)
        at = (at + n - 1) % n;
    if (b & B_DOWN)
        at = (at + 1) % n;
    g.s.settings_row = rows[at];
    if (b & (B_BACK | B_X)) {
        g.s.settings_open = 0;
        return;
    }
    if (b & B_LEFT)
        d = -1;
    if (b & B_RIGHT)
        d = 1;
    if (!d && !((b & B_OK) && g.s.settings_row == UI_NET_ROW_NAME))
        return;
    switch (g.s.settings_row) {
    case UI_NET_ROW_WHO:
        r.listed = !r.listed;
        break;
    case UI_NET_ROW_PLAYERS:
        r.max_players = (r.max_players - 2 + d + 3) % 3 + 2;
        break;
    case UI_NET_ROW_NEW:
        r.locked = !r.locked;
        break;
    case UI_NET_ROW_DIFFICULTY:
        r.difficulty = (r.difficulty + d + 3) % 3;
        break;
    case UI_NET_ROW_SHOTS:
        r.mp_mode = (r.mp_mode + d + 3) % 3;
        break;
    case UI_NET_ROW_BEST:
        r.best_host = !r.best_host;
        break;
    case UI_NET_ROW_NAME: {
        /* Another pair of words and number, from the clock. */
        uint64_t z = SDL_GetPerformanceCounter() * 0x9E3779B97F4A7C15ull;
        z ^= z >> 29;
        r.name[0] = (unsigned)(z & 0xFFFF);
        r.name[1] = (unsigned)((z >> 16) & 0xFFFF);
        r.name[2] = (unsigned)((z >> 32) & 0xFF);
        break;
    }
    default:
        g.s.details = !g.s.details;
        return;
    }
    gdl_net_lobby_set(&r);
}

/* The online host's ways to invite (ui_net.h): the clipboard, Android's
 * share menu, or on the Switch, which has neither, the QR code alone (so
 * nothing at all there on a server without an invite page). */
static void invite_show(const GdlNetLobby *l)
{
    int waiting = l->mode == 1 && l->online && l->stage == GDL_NET_WAITING && l->code[0];
    char link[96] = "";

    if (waiting && invite_server())
        gdl_invite_link(l->code, link, sizeof link);
#ifdef __SWITCH__
    g.s.invite_how = UI_NET_INVITE_SHOW;
    g.s.invite_hint = waiting && link[0];
#elif defined(__ANDROID__)
    g.s.invite_how = UI_NET_INVITE_SHARE;
    g.s.invite_hint = waiting;
#else
    g.s.invite_how = UI_NET_INVITE_COPY;
    g.s.invite_hint = waiting;
    g.s.copy_hint = 1;
    g.s.copy_link = invite_server();
#endif
    if (!g.s.invite_hint)
        g.s.invite_open = 0;
    if (g.s.invite_open)
        ui_net_invite(&g.s, link);
}

/* The invite panel's buttons: A copies, or shares on Android, where Y
 * copies; B or the shoulder button closes it. */
static void invite_input(const GdlNetLobby *l, unsigned b)
{
    if (b & (B_BACK | B_R))
        g.s.invite_open = 0;
    else if (g.s.invite_how == UI_NET_INVITE_COPY && (b & B_OK))
        invite_copy(l);
#ifdef __ANDROID__
    else if (b & B_OK)
        invite_share(l);
    else if (b & B_Y)
        invite_copy(l);
#endif
}

static int lobby_hook(const GdlNetLobby *l)
{
    unsigned b = pressed();
    int copy = copy_pressed();

    /* The C of Ctrl+C is also the pad's X by default, which opens or closes
     * the room settings: a copy is only a copy. The F of the Mac's Cmd+Ctrl+F
     * (fullscreen) is its Left, which changes the setting picked. */
    if (copy || ctrl_held())
        b = 0;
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
    g.s.in_mask = l->in_mask;
    g.s.ready_mask = l->ready_mask;
    g.s.all_ready = l->all_ready;
    g.s.ready = l->ready;
    memcpy(g.s.loss, l->loss, sizeof g.s.loss);
    memcpy(g.s.mesh_ping, l->mesh_ping, sizeof g.s.mesh_ping);
    g.s.mesh = 1;
    g.s.again = l->again;
    for (int i = 0; i < 4; i++)
        g.s.bars[i] = gdl_net_bars(l->ping[i], l->loss[i]);
    room_show(l);
    if (l->mode != 1 || l->stage != GDL_NET_WAITING)
        g.s.settings_open = 0;
    invite_show(l);
    /* The host's picked joiner stays on one that is in. */
    if (l->mode == 1 && (g.s.sel_player < 1 || !((l->in_mask >> g.s.sel_player) & 1)))
        g.s.sel_player = next_joiner(l->in_mask, g.s.sel_player < 1 ? 1 : g.s.sel_player, 1);
    if (g.s.kick_confirm && !((l->in_mask >> (g.s.kick_confirm - 1)) & 1))
        g.s.kick_confirm = 0; /* it left meanwhile */
    if (SDL_GetTicks64() >= toast_until)
        g.s.toast = NULL;
    if (copy && l->mode == 1 && l->online && l->code[0])
        invite_copy(l);
    if (g.s.kick_confirm) {
        /* Remove player N? A removes, B keeps them. */
        int port = g.s.kick_confirm - 1;
        if (b & B_OK) {
            gdl_net_lobby_remove(port);
            g.s.kick_confirm = 0;
        } else if (b & (B_BACK | B_Y)) {
            g.s.kick_confirm = 0;
        }
        screen_present();
        return GDL_NET_KEEP;
    }
    if (g.s.settings_open) {
        settings_input(l, b);
        room_show(l);
        screen_present();
        /* START still begins the game from here. */
        return (b & B_START) ? GDL_NET_BEGIN : GDL_NET_KEEP;
    }
    if (g.s.invite_open) {
        invite_input(l, b);
        screen_present();
        return (b & B_START) ? GDL_NET_BEGIN : GDL_NET_KEEP; /* as above */
    }
    if ((b & B_R) && g.s.invite_hint) {
        g.s.invite_open = 1;
        invite_show(l);
        screen_present();
        return GDL_NET_KEEP;
    }
    if ((b & B_X) && l->mode == 1 && l->stage == GDL_NET_WAITING) {
        int rows[UI_NET_ROWS];
        g.s.settings_open = 1;
        ui_net_room_rows(&g.s, rows);
        g.s.settings_row = rows[0];
    } else if (b & B_X) {
        g.s.details = !g.s.details;
    }
    if (l->mode == 1 && g.s.sel_player > 0) {
        if (b & B_LEFT)
            g.s.sel_player = next_joiner(l->in_mask, g.s.sel_player, -1);
        if (b & B_RIGHT)
            g.s.sel_player = next_joiner(l->in_mask, g.s.sel_player, 1);
        if (b & B_Y)
            g.s.kick_confirm = g.s.sel_player + 1;
    }
    if (l->mode == 2 && (b & B_OK))
        gdl_net_lobby_ready(!l->ready);
    screen_present();
    if (b & B_BACK)
        return GDL_NET_CANCEL;
    if (l->mode == 1 && (b & (B_START | B_OK)) && !g.s.kick_confirm)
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
    g.s.online = gdl_net_room_code() && *gdl_net_room_code();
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
    static uint32_t *px;
    static int fonts = -1, shot, room;
    UiCanvas c;
    SDL_Window *win;
    int dw = 0, dh = 0, w, h;

    gdl_rt_release(); /* it swaps itself */
    win = SDL_GL_GetCurrentWindow();

    if (!win || !gdl_gl_ready())
        return;
    if (fonts < 0)
        fonts = ui_font_init() == 0;
    if (!fonts)
        return;
    /* At the size gl_d3d.c shows it: an eighth of the window's height, and
     * no wider than the window. */
    SDL_GL_GetDrawableSize(win, &dw, &dh);
    h = dh / 8;
    w = (int)(h * UI_NET_NOTICE_W / UI_NET_NOTICE_H);
    if (w > dw) {
        w = dw;
        h = (int)(w * UI_NET_NOTICE_H / UI_NET_NOTICE_W);
    }
    if (w <= 0 || h <= 0)
        return;
    if (w * h > room) {
        free(px);
        px = (uint32_t *)malloc((size_t)w * h * 4);
        room = px ? w * h : 0;
    }
    if (!px)
        return;
    ui_canvas_init(&c, px, w, h, w / UI_NET_NOTICE_W);
    ui_net_notice(&c, text, line, (double)SDL_GetTicks64() / 1000.0);
    to_gl(px, px, w * h);
    if (!gdl_d3d_show_notice(dw, dh, px, w, h))
        return;
    if (!shot) {
        const char *path = getenv("GDL_NET_SHOT");
        shot = 1;
        if (path && *path && gdl_gl_save_window(path, dw, dh) == 0)
            printf("gdl: net: the notice \"%s\" saved to %s\n", text, path);
    }
    {
        unsigned was = gdl_gl_swap_begin();
        SDL_GL_SwapWindow(win);
        gdl_gl_swap_end(was);
    }
}

static void save_canvas(const char *path);
void gdl_title_restart(int code, const char *next); /* net_title.c */
int gdl_game_restart_can(void);
void gdl_game_restart(void);
void gdl_title_disc_lost(void);
void gdl_title_fatal(int code);
int gdl_title_was_lost(void);
extern void (*gdl_disc_failed_hook)(void);          /* fakelib_files.c */
extern void (*gdl_fatal_hook)(int code);            /* fatal_log.c */

/* Hardware tests: GDL_NET_PAGE_SECS=<n> lets a page that waits for a
 * button (a session's end, a refusal) go on by itself after n seconds, as
 * if pressed, so a console run without anyone at it goes on to the start
 * screen. 0 when unset. */
static uint64_t page_until(void)
{
    const char *e = getenv("GDL_NET_PAGE_SECS");
    int n = e ? atoi(e) : 0;
    return n > 0 ? SDL_GetTicks64() + (uint64_t)n * 1000u : 0;
}

/* The session ended on this console (the host ended it, removed this
 * console, or the link was lost): say so until the player presses a button
 * or closes the window; then net.c goes back to the start screen
 * (gdl_net_title_hook). Headless the page is only logged (and saved with
 * GDL_NET_END_SHOT=<file.ppm>), with no wait. */
static void end_hook(const char *title, const char *line)
{
    const char *shot = getenv("GDL_NET_END_SHOT");

    printf("gdl: net: shown: %s\n", title);
    fflush(stdout);
    if (screen_open() != 0)
        return;
    g.s.page = UI_NET_ENDED;
    g.s.online = gdl_net_room_code() && *gdl_net_room_code(); /* the page's ONLINE GAME or LAN GAME */
    g.s.end_title = title;
    g.s.end_line = line;
    g.s.end_back = 1;
    g.held = ~0u;
    if (shot && *shot) {
        g.s.t = 31.0;
        ui_net_draw(&g.c, &g.s);
        save_canvas(shot);
    }
    for (uint64_t until = page_until(); !gdl_config.headless;) {
        if (!gdl_platform_poll())
            break;
        if (pressed() & (B_OK | B_BACK | B_START))
            break;
        if (until && SDL_GetTicks64() >= until) {
            printf("gdl: net: the page went on by itself (GDL_NET_PAGE_SECS)\n");
            break;
        }
        screen_present();
        SDL_Delay(5);
    }
    screen_close();
}

/* The canvas as it is to a PPM file (GDL_NET_SHOT, GDL_START_SCREEN_SCRIPT's
 * shot, for headless tests). */
static void save_canvas(const char *path)
{
    FILE *f = fopen(path, "wb");
    const char *cells = getenv("GDL_SHOT_CELLS");
    if (!f)
        return;
    if (cells && *cells && *cells != '0') { /* the screen tour's cells, as the window's (gl.c) */
        unsigned char *rgb = (unsigned char *)malloc((size_t)g.w * g.h * 3);
        if (rgb) {
            for (int i = 0; i < g.w * g.h; i++) {
                rgb[i * 3] = (unsigned char)(g.px[i] >> 16);
                rgb[i * 3 + 1] = (unsigned char)(g.px[i] >> 8);
                rgb[i * 3 + 2] = (unsigned char)g.px[i];
            }
            gdl_shot_cells(f, rgb, g.w, g.h, 0);
            free(rgb);
            fclose(f);
            printf("gdl: net: the page's cells saved to %s\n", path);
            return;
        }
    }
    fprintf(f, "P6 %d %d 255\n", g.w, g.h);
    for (int i = 0; i < g.w * g.h; i++) {
        unsigned char b[3] = {(unsigned char)(g.px[i] >> 16), (unsigned char)(g.px[i] >> 8), (unsigned char)g.px[i]};
        fwrite(b, 1, 3, f);
    }
    fclose(f);
    printf("gdl: net: the page saved to %s\n", path);
}

/* The host or the online server couldn't let this console in (another
 * build, no room, no answer): say why until a button is pressed. back: the
 * press goes back to the start screen, else the game closes after it.
 * failed: why it came to nothing where nobody refused it (no network at
 * all), or NULL. Headless, with GDL_NET_SHOT the page is saved and there is
 * no wait. 1 if there was something to say. */
static int refused_page(int back, const char *failed)
{
    const char *line = NULL, *title = gdl_net_refused(&line), *shot = getenv("GDL_NET_SHOT");

    if (!title && failed && *failed) {
        title = "The game couldn't start";
        line = failed;
    }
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
    for (uint64_t until = page_until();;) {
        if (!gdl_platform_poll())
            break;
        if (pressed() & (B_OK | B_BACK | B_START))
            break;
        if (until && SDL_GetTicks64() >= until) {
            printf("gdl: net: the page went on by itself (GDL_NET_PAGE_SECS)\n");
            break;
        }
        screen_present();
        SDL_Delay(5);
    }
    g.held = ~0u;
    return 1;
}

/* Use the same alphabet as clipboard and invite-link validation. */
static const char room_letters[] = GDL_INVITE_LETTERS;

/* Cross-save keeps its existing key-state input. Room codes use key events
 * below so a short tap and the keyboard layout are preserved. */
static int typed_keys(int any)
{
    static Uint8 was[SDL_NUM_SCANCODES];
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    int got = 0;

    for (int sc = 0; sc < SDL_NUM_SCANCODES; sc++) {
        SDL_Keysym key = {0};
        int c;
        if (!k[sc] || was[sc]) {
            was[sc] = k[sc];
            continue;
        }
        was[sc] = 1;
        /* The layout's letter, as in a room code: by place, a French
         * keyboard's A typed a Q. */
        key.scancode = (SDL_Scancode)sc;
        key.sym = SDL_GetKeyFromScancode((SDL_Scancode)sc);
        c = gdl_room_key(&key);
        if (c && (c == '\b' || any || strchr(room_letters, c)))
            got = c;
    }
    return got;
}

/* A whole code into Join online's boxes. */
static void code_set(const char *code, const char *note)
{
    memcpy(g.s.code, code, 6);
    g.s.code[6] = 0;
    g.s.code_pos = 5;
    g.s.note = note;
}

/* The clipboard's room code or invite link into the boxes. */
static void code_paste(const char *done)
{
    char *t = SDL_GetClipboardText(), pasted[7];

    if (gdl_invite_from_text(t, pasted))
        code_set(pasted, done);
    else
        g.s.note = "The clipboard holds no room code or invite link.";
    SDL_free(t);
}

/* Room-code text must not also operate a game binding. With the default
 * bindings, T is D-pad Up; applying both inputs turns a freshly typed T
 * into U (gdl_room_keys.h). Consume key-down events rather than polling
 * held keys, which also misses a press released before the next poll. */
static int code_keyboard;
static unsigned code_action;
/* The last room's code is in the boxes as it was filled in, the cursor at its
 * end: a letter typed now begins another room's code. */
static int code_offered;
static int code_event(const void *e)
{
    const SDL_Event *ev = (const SDL_Event *)e;
    SDL_Keycode key;
    int c;

    if (ev->type != SDL_KEYDOWN)
        return 0;
    key = ev->key.keysym.sym;
    /* Alt+Enter and the Mac's Cmd+Ctrl+F are the window's (fullscreen). */
    if ((ev->key.keysym.mod & KMOD_ALT) || ((ev->key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) && key != SDLK_v))
        return 0;
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_ESCAPE) {
        if (!ev->key.repeat && !code_action) {
            code_keyboard = 1;
            code_action = key == SDLK_ESCAPE ? B_BACK : B_START;
        }
        return 1;
    }
    c = gdl_room_key(&ev->key.keysym);
    if (!c)
        return 0; /* Arrow keys and controllers keep their normal bindings. */

    /* SDL's merged keyboard/pad state still sees these physical keys: the
     * frame of the press takes no pad presses. A repeat makes no new one. */
    if (ev->key.repeat)
        return 1;
    code_keyboard = 1;
    if (ev->key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) {
        code_paste("Pasted. Press Enter to join.");
        return 1;
    }
    if (code_offered && strchr(room_letters, c)) {
        memset(g.s.code, 0, sizeof g.s.code);
        g.s.code_pos = 0;
        g.s.note = NULL;
        code_offered = 0;
    }
    if (c == '\b')
        code_offered = 0; /* its last letter is put right */
    gdl_room_type(g.s.code, &g.s.code_pos, c, room_letters);
    return 1;
}

/* Join online: type a room code or use the pad to pick each letter.
 * Return 1 with all six letters, or 0 when the player backs out. */
static int code_entry(char *code)
{
    int (*old_hook)(const void *) = gdl_event_hook;
    const char *last = getenv("GDL_NET_LAST_ROOM");

    g.s.page = UI_NET_CODE;
#ifndef __SWITCH__
    g.s.paste_hint = 1; /* the Switch has no clipboard */
#endif
    memset(g.s.code, 0, sizeof g.s.code);
    g.s.code_pos = 0;
    if (!code[0])
        g.s.note = NULL; /* else the last try's: no room had that code */
    /* The code tried last, or the last room's (a session ended and the game
     * started again, net_title.c), filled in: rejoining is one press. */
    if (!code[0] && last && strlen(last) == 6 && strspn(last, room_letters) == 6) {
        memcpy(code, last, 7);
        g.s.note = "The last room's code is filled in.";
    }
    code_offered = code[0] && last && strcmp(code, last) == 0;
    if (strlen(code) == 6 && strspn(code, room_letters) == 6) {
        memcpy(g.s.code, code, 6);
        g.s.code_pos = 5;
    }
    g.held = ~0u;
    gdl_event_hook = code_event;
    for (;;) {
        unsigned b;
        int pos;
        char *ch, invited[7];

        code_keyboard = 0;
        code_action = 0;
        if (!gdl_platform_poll()) {
            gdl_event_hook = old_hook;
            screen_close();
            exit(0);
        }
        b = pressed();
        if (code_keyboard)
            b = 0;
        b |= code_action;
        if (invite_take(invited))
            code_set(invited, invite_note);
        else if ((b & B_Y) && g.s.paste_hint)
            code_paste("Pasted. Choose Join to go in.");
        pos = g.s.code_pos;
        ch = &g.s.code[pos];
        if (b & (B_UP | B_DOWN | B_LEFT | B_RIGHT))
            code_offered = 0;
        gdl_room_pick(g.s.code, &g.s.code_pos, b & B_UP, b & B_DOWN, b & B_LEFT, b & B_RIGHT, room_letters);
        if (b & B_BACK) {
            gdl_event_hook = old_hook;
            return 0;
        }
        if (b & (B_OK | B_START)) {
            if (strlen(g.s.code) == 6) {
                memcpy(code, g.s.code, 7);
                gdl_event_hook = old_hook;
                return 1;
            }
            if (*ch && pos < 5)
                g.s.code_pos++;
        }
        screen_present();
        SDL_Delay(5);
    }
}

/* Find a game: the public games of this version (net.c's gdl_net_browse),
 * up and down pick one, A joins it, Y joins the first open one, X asks
 * again, B goes back. 1 with the chosen room's code in code. */
static int find_page(char *code)
{
    static GdlNetBrowse b;
    static uint64_t note_until;
    char sel_code[8] = {0};
    int refresh = 0;

    g.s.page = UI_NET_FIND;
    g.s.find_sel = 0;
    g.s.find_note = NULL;
    memset(&b, 0, sizeof b);
    g.held = ~0u;
    for (;;) {
        unsigned k;
        int pick = -1;

        if (!gdl_platform_poll()) {
            gdl_net_browse_stop();
            screen_close();
            exit(0);
        }
        k = pressed();
        gdl_net_browse(&b, refresh);
        refresh = 0;
        g.s.find_state = b.state == GDL_NET_BROWSE_LISTED ? 1 : b.state == GDL_NET_BROWSE_FAILED ? 2 : 0;
        g.s.find_n = b.n;
        g.s.find_total = b.total;
        if (b.state == GDL_NET_BROWSE_FAILED)
            g.s.find_note = b.note;
        else if (SDL_GetTicks64() >= note_until)
            g.s.find_note = NULL;
        for (int i = 0; i < b.n && i < UI_NET_FIND_MAX; i++) {
            UiNetGame *o = &g.s.find[i];
            const GdlNetListed *l = &b.rooms[i];
            memcpy(o->code, l->code, sizeof o->code);
            gdl_net_room_name(l->name, o->name, (int)sizeof o->name);
            o->players = l->players;
            o->max_players = l->max_players;
            o->in_game = l->in_game;
            o->locked = l->locked;
            o->difficulty = l->difficulty;
            o->mp_mode = l->mp_mode;
            o->ping_ms = l->ping_ms;
        }
        /* The list reorders as it updates: the pick stays on its room. */
        if (sel_code[0] && b.state == GDL_NET_BROWSE_LISTED) {
            for (int i = 0; i < b.n; i++)
                if (!strcmp(b.rooms[i].code, sel_code))
                    g.s.find_sel = i;
        }
        if (g.s.find_sel >= b.n)
            g.s.find_sel = b.n > 0 ? b.n - 1 : 0;
        if ((k & B_UP) && g.s.find_sel > 0)
            g.s.find_sel--;
        if ((k & B_DOWN) && g.s.find_sel + 1 < b.n)
            g.s.find_sel++;
        if (g.s.find_sel < b.n)
            memcpy(sel_code, b.rooms[g.s.find_sel].code, sizeof sel_code);
        if (k & B_BACK) {
            gdl_net_browse_stop();
            return 0;
        }
        if (k & B_X) {
            if (b.state == GDL_NET_BROWSE_FAILED) {
                gdl_net_browse_stop();
                memset(&b, 0, sizeof b);
            } else {
                refresh = 1;
            }
        }
        if ((k & B_Y) && b.state == GDL_NET_BROWSE_LISTED) {
            pick = gdl_net_browse_open(&b);
            if (pick < 0) {
                g.s.find_note = "No open game right now.";
                note_until = SDL_GetTicks64() + 2500;
            }
        }
        if ((k & (B_OK | B_START)) && b.state == GDL_NET_BROWSE_LISTED && b.n > 0) {
            const GdlNetListed *l = &b.rooms[g.s.find_sel];
            if (l->in_game || l->locked || l->players >= l->max_players) {
                g.s.find_note = l->in_game ? "That game has started: try it again once it's back in its lobby."
                                : l->locked ? "That game is closed to new players."
                                            : "That game is full.";
                note_until = SDL_GetTicks64() + 2500;
            } else {
                pick = g.s.find_sel;
            }
        }
        if (pick >= 0) {
            memcpy(code, b.rooms[pick].code, 7);
            printf("gdl: net: joining public room %s\n", code);
            fflush(stdout);
            gdl_net_browse_stop();
            return 1;
        }
        screen_present();
        SDL_Delay(5);
    }
}

/* What the code page says when the server has no such room. */
#define NO_ROOM_NOTE "No room has that code. Check it with the host."

/* A session: 0 once it started, 1 when the player left the lobby, -1 when it
 * failed: gdl_net_refused says why, or else the lobby's last note. */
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
        gdl_net_title_hook = gdl_title_restart;
    } else {
        g.s.note = gdl_net_note(); /* also when no lobby showed: no network at all */
    }
    return r ? 1 : gdl_net_active() ? 0 : -1;
}

/* ---- updates (the Switch, and the Linux folder build; docs/updater.md) ---- */

/* The release asset this build installs: gdl.nro replaces itself; the
 * Linux folder build takes its tarball (src/update/update_linux.c). */
/* Android has no updater (the store or the player's sideload updates it). */
#if defined(__linux__) && !defined(__SWITCH__) && !defined(__ANDROID__)
#define UPD_ASSET GDL_UPDATE_LINUX_ASSET
#define UPD_LINUX 1
#include <unistd.h>
#else
#define UPD_ASSET "gdl.nro"
#endif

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

static const char *settings_dir(void)
{
    return user_dir();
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
               (!gdl_release_asset(&upd.rel, UPD_ASSET) || !gdl_release_asset(&upd.rel, "SHA256SUMS"))) {
        printf("gdl: update check: v%s has no %s and SHA256SUMS\n", upd.rel.version, UPD_ASSET);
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
#ifdef UPD_LINUX
    /* The tarball checked, unpacked and swapped in, all or nothing; the
     * disc, disc image, saves and settings are never touched. */
    upd.state = gdl_update_linux_apply(&upd.rel, upd.path, gdl_update_token(user_dir()), upd_progress, NULL, NULL, 0,
                                       upd.err, (int)sizeof upd.err) == 0
                    ? UPD_READY
                    : UPD_FAILED;
    return 0;
#endif
    /* Writes only gdl.nro.new beside this NRO: saves, settings, the disc
     * and the data built from it on first run are never touched. */
    upd.state = gdl_update_self_download(&upd.rel, "gdl.nro", upd.path, gdl_update_token(user_dir()), upd_progress,
                                         NULL, upd.err, (int)sizeof upd.err) == 0
                    ? UPD_READY
                    : UPD_FAILED;
    return 0;
}

/* Looks for a newer release on a thread while the menu shows, or before it
 * the Game files page (disc_page), once a run: release builds on the Switch
 * and in the Linux folder only ([update] check = 0 turns it off), and only
 * when this NRO's own path on the SD card is known. */
static void upd_begin(void)
{
    if (upd.thread)
        return;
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
#elif defined(UPD_LINUX)
    /* Release builds, where the game's own folder can be written (a
     * folder the player unpacked; not a system or read-only install). */
    const char *on = gdl_setting("GDL_UPDATE_CHECK");
    char *base;
    size_t n;

    if (!gdl_version_is_release(gdl_update_current()) || (on && !strcmp(on, "0")) || !gdl_http_available())
        return;
    base = SDL_GetBasePath();
    if (!base)
        return;
    snprintf(upd.path, sizeof upd.path, "%s", base);
    SDL_free(base);
    n = strlen(upd.path);
    while (n > 1 && upd.path[n - 1] == '/')
        upd.path[--n] = 0;
    if (!gdl_update_notify_only(gdl_setting("GDL_UPDATE_MODE")) && access(upd.path, W_OK) != 0) {
        printf("gdl: update check: %s can't be written, so it isn't updated from here\n", upd.path);
        return;
    }
    gdl_update_linux_cleanup(upd.path);
    upd.state = UPD_CHECKING;
    if (upd_start(upd_check_thread, "update-check") != 0)
        upd.state = UPD_NONE;
#endif
}

/* The new gdl.nro is checked and beside this one: it takes this one's
 * place, and the loader starts it next. */
#ifdef __SWITCH__
/* 1 when an update starts the new version itself: [update] restart = 1
 * and the loader takes a next NRO. Otherwise (the default) it quits. */
static int upd_restarts(void)
{
    const char *restart = gdl_setting_or_default("GDL_UPDATE_RESTART");

    return restart && !strcmp(restart, "1") && envHasNextLoad();
}
#endif

static void upd_finish(void)
{
#ifdef __SWITCH__
    static char argv[560], note[200];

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
    if (upd_restarts()) {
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
#elif defined(UPD_LINUX)
    static char note[200];

    /* Already in place (upd_download_thread): this run keeps its own copy
     * of the old files until it exits. */
    printf("gdl: updated %s to v%s\n", upd.path, upd.rel.version);
    fflush(stdout);
    snprintf(note, sizeof note, "Updated to v%s. The game closes now; start it again from Steam or the launcher.",
             upd.rel.version);
    g.s.update_step = UI_NET_UPD_RESTART;
    g.s.update_note = note;
#endif
}

/* The update page: ask, download, then restart or say why not. unasked: it
 * came up by itself (disc_page), so a press in its first moments was meant
 * for the page before and isn't an answer. */
static void upd_page(int unasked)
{
    uint64_t from = SDL_GetTicks64() + (unasked ? 700 : 0);

    g.s.page = UI_NET_UPDATE;
    g.s.update_step = UI_NET_UPD_ASK;
    g.s.update_note = NULL;
    if (gdl_update_notify_only(gdl_setting("GDL_UPDATE_MODE"))) {
        /* Notify mode: the release page, nothing downloaded. */
        g.s.update_step = UI_NET_UPD_NOTIFY;
        g.s.update_note = upd.rel.page;
    }
    g.s.update_frac = 0;
    /* The release's notes, scrolled by up and down (held, it goes on). */
    g.s.update_notes = upd.rel.notes;
    g.s.update_scroll = 0;
#ifdef __SWITCH__
    g.s.update_restarts = upd_restarts();
#endif
    g.held = ~0u;
    for (;;) {
        unsigned b;

        if (!gdl_platform_poll()) {
            screen_close();
            exit(0);
        }
        b = pressed();
        if (SDL_GetTicks64() < from)
            b = 0;
        if (g.s.update_step == UI_NET_UPD_ASK) {
            if (b & B_BACK)
                break;
            if (g.held & (B_UP | B_DOWN)) {
                static uint64_t last;
                uint64_t now = SDL_GetTicks64();
                float most = ui_net_update_scroll_max(&g.c, &g.s);
                /* A press moves a line; held, 400 units a second. */
                float d = b & (B_UP | B_DOWN) ? 22.0f : (float)(now - last) * 0.4f;
                g.s.update_scroll += g.held & B_DOWN ? d : -d;
                if (g.s.update_scroll > most)
                    g.s.update_scroll = most;
                if (g.s.update_scroll < 0)
                    g.s.update_scroll = 0;
                last = now;
            }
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

/* ---- reporting a problem (docs/report.md) ---- */

static UiReport report_state;

/* The report's text box: typed text and its keys, on a keyboard. Enter
 * goes on, Shift+Enter is a new line, Escape ends typing, then goes back
 * (with the box empty, at once); a pad's START and B too. Every key is the box's while it shows, so typing
 * never presses the menu's buttons. */
static volatile unsigned report_keys;
/* The on-screen keyboard (screen_kb, and the Switch's own): a tap asks for
 * it; screen_kb's Enter puts it away. */
static volatile int report_tap, report_kb_done;
/* Android's Back, which the pad's bindings don't read. */
static volatile int report_system_back;

static int report_event(const void *e)
{
    const SDL_Event *ev = (const SDL_Event *)e;
    UiReport *s = g.report;

#ifdef __ANDROID__
    if (s && ev->type == SDL_KEYDOWN && ev->key.keysym.sym == SDLK_AC_BACK) {
        if (!ev->key.repeat)
            report_system_back = 1;
        return 1;
    }
#endif
    if (s && s->step == UI_REP_TYPE && s->screen_kb) {
        /* Only the keyboard's own keys while it is up: the pad's buttons
         * still go to the page. */
        if (ev->type == SDL_TEXTINPUT && SDL_IsTextInputActive()) {
            ui_report_type(s, ev->text.text);
            return 1;
        }
        if (ev->type == SDL_KEYDOWN && SDL_IsTextInputActive()) {
            SDL_Keycode k = ev->key.keysym.sym;
            if (k == SDLK_BACKSPACE) {
                ui_report_backspace(s);
                return 1;
            }
            if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
                report_kb_done = 1;
                return 1;
            }
        }
        if (ev->type == SDL_FINGERDOWN)
            report_tap = 1;
        return 0;
    }
    if (!s || s->step != UI_REP_TYPE)
        return 0;
    if (!s->keyboard) {
        if (ev->type == SDL_FINGERDOWN)
            report_tap = 1;
        return 0;
    }
    if (ev->type == SDL_TEXTINPUT) {
        ui_report_type(s, ev->text.text);
        return 1;
    }
    if (ev->type == SDL_KEYDOWN) {
        SDL_Keycode k = ev->key.keysym.sym;
        if (k != SDLK_ESCAPE && k != SDLK_AC_BACK && k != SDLK_RETURN && k != SDLK_KP_ENTER)
            ui_report_resume(s);
        if (k == SDLK_BACKSPACE)
            ui_report_backspace(s);
        else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && (ev->key.keysym.mod & KMOD_SHIFT))
            ui_report_type(s, "\n");
        else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && !ev->key.repeat)
            report_keys |= UI_REP_B_START;
        else if ((k == SDLK_ESCAPE || k == SDLK_AC_BACK) && !ev->key.repeat)
            report_keys |= UI_REP_B_BACK;
        return 1;
    }
    if (ev->type == SDL_KEYUP)
        return 1;
    if (ev->type == SDL_MOUSEBUTTONDOWN || ev->type == SDL_FINGERDOWN)
        report_tap = 1;
    if (ev->type == SDL_CONTROLLERBUTTONDOWN) {
        if (ev->cbutton.button == SDL_CONTROLLER_BUTTON_START)
            report_keys |= UI_REP_B_START;
        else if (ev->cbutton.button == SDL_CONTROLLER_BUTTON_B)
            report_keys |= UI_REP_B_BACK;
        else if (ev->cbutton.button == SDL_CONTROLLER_BUTTON_A)
            ui_report_resume(s);
    }
    return 0;
}

/* A key of a real keyboard, held while Android's own is up. Its Enter puts
 * that away, and as the pad's START it went on to the next page as well.
 * Android's Back is the page's own (report_system_back). */
static int real_key_down(void)
{
    int n = 0;
    const Uint8 *k = SDL_GetKeyboardState(&n);

    for (int i = 0; i < n; i++)
        if (k[i] && i != SDL_SCANCODE_AC_BACK)
            return 1;
    return 0;
}

static unsigned report_buttons(unsigned b)
{
    unsigned r = 0;

    if (b & B_UP)
        r |= UI_REP_B_UP;
    if (b & B_DOWN)
        r |= UI_REP_B_DOWN;
    if (b & B_LEFT)
        r |= UI_REP_B_LEFT;
    if (b & B_RIGHT)
        r |= UI_REP_B_RIGHT;
    if (b & B_OK)
        r |= UI_REP_B_OK;
    if (b & B_BACK)
        r |= UI_REP_B_BACK;
    if (b & B_START)
        r |= UI_REP_B_START;
    if (b & B_X)
        r |= UI_REP_B_X;
    return r;
}

#ifdef __SWITCH__
/* The Switch's own keyboard, over the game, for what happened. It takes
 * at most 500 characters (hardware run: a longer limit or initial text is
 * refused), so up to 500 it edits the whole text, and past that each
 * opening adds to it, up to GDL_REPORT_DESC_MAX in all. */
#define SWKBD_MAX 500

static void report_swkbd(UiReport *s)
{
    static char out[SWKBD_MAX * 4 + 1];
    SwkbdConfig kbd;
    size_t have = 0;
    int add;

    for (const char *p = s->text; *p; p++)
        have += ((unsigned char)*p & 0xC0) != 0x80;
    add = have > SWKBD_MAX;
    if (have >= GDL_REPORT_DESC_MAX) {
        printf("gdl: report: the description is full (%d characters)\n", GDL_REPORT_DESC_MAX);
        fflush(stdout);
        return;
    }
    if (R_FAILED(swkbdCreate(&kbd, 0)))
        return;
    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetType(&kbd, SwkbdType_All);
    swkbdConfigSetStringLenMax(&kbd, add && GDL_REPORT_DESC_MAX - have < SWKBD_MAX ? (u32)(GDL_REPORT_DESC_MAX - have)
                                                                                    : SWKBD_MAX);
    swkbdConfigSetGuideText(&kbd, add ? "More about what happened" : "What happened?");
    swkbdConfigSetHeaderText(&kbd, add ? "This is added to what you wrote." : "What happened? What were you doing?");
    swkbdConfigSetInitialText(&kbd, add ? "" : s->text);
    if (R_SUCCEEDED(swkbdShow(&kbd, out, sizeof out))) {
        if (add) {
            if (out[0]) {
                ui_report_type(s, "\n");
                ui_report_type(s, out);
            }
        } else {
            ui_report_set_text(s, out);
        }
        printf("gdl: report: the keyboard gave %u bytes\n", (unsigned)strlen(s->text));
    } else {
        printf("gdl: report: the keyboard was closed without OK\n");
    }
    fflush(stdout);
    swkbdClose(&kbd);
}
#endif

/* The settings folder (gdl.ini's) and the run files' folder. */
static const char *settings_dir(void);

/* The report's pages, from "Report a problem" (or the crash prompt) until
 * the player is done; then back to the menu. */
static void report_page(int from_crash)
{
    UiReport *s = &report_state;
    const char *dirs[3];
    const char *gpu = (const char *)GLF(GetString)(GL_RENDERER);
    const char *sd = settings_dir();
#ifdef __SWITCH__
    uint64_t kbd_closed = 0;
#endif
#ifdef __ANDROID__
    GdlSystemBack back = {0};
#endif

    dirs[0] = gdl_run_dir();
    dirs[1] = sd && strcmp(sd, gdl_run_dir()) != 0 ? sd : NULL;
    dirs[2] = NULL;
#ifdef __SWITCH__
    s->switch_buttons = 1;
    s->keyboard = 0;
    /* The sockets come up on the main thread (upd_begin says why). */
    if (gdl_nx_sockets() != 0)
        printf("gdl: report: no network; a report will be saved instead\n");
#elif defined(__ANDROID__)
    /* The pad goes on, as on the Switch; OK or a tap on the page brings up
     * Android's on-screen keyboard, which types into the box. */
    s->switch_buttons = g.s.switch_buttons;
    s->keyboard = 0;
    s->screen_kb = 1;
    s->deck = 0;
#else
    s->switch_buttons = g.s.switch_buttons;
    s->keyboard = 1;
    s->deck = strcmp(gdl_report_platform(), "steamdeck") == 0;
#endif
    s->launcher = 0;
    /* A report that can't go is saved with the run files (the Switch's
     * sdmc:/switch/gdl, the settings folder elsewhere). */
    ui_report_open(s, dirs, getenv("GDL_LOG"), gpu, gdl_run_dir(),
                   gdl_report_url(gdl_setting("GDL_REPORT_URL")), from_crash);
    printf("gdl: report: %d files%s\n", gdl_report_count(&s->rep), from_crash ? " (after a crash)" : "");
    fflush(stdout);
    g.report = s;
    gdl_event_hook = report_event;
    g.held = ~0u;
    report_keys = 0;
    report_tap = report_kb_done = report_system_back = 0;
    for (;;) {
        unsigned b;
        int r, tap;

        if (!gdl_platform_poll()) {
            ui_report_close(s);
            screen_close();
            exit(0);
        }
        b = pressed();
        /* The keyboard's letters are also the pad's buttons: only the
         * box's own keys count here. */
        if (s->step == UI_REP_TYPE && (s->keyboard || (s->screen_kb && SDL_IsTextInputActive() && real_key_down())))
            b = 0;
        tap = s->step == UI_REP_TYPE && report_tap;
#ifdef __SWITCH__
        /* The tap on its keyboard's own OK doesn't open it again. */
        if (kbd_closed && SDL_GetTicks64() - kbd_closed < 500)
            tap = 0;
#endif
#ifdef __ANDROID__
        /* Many handhelds send Back for the pad's B as well: one press. */
        if ((b & B_BACK) && !gdl_system_back_pad(&back, SDL_GetTicks64()))
            b &= ~(unsigned)B_BACK;
        if (report_system_back) {
            report_system_back = 0;
            if (gdl_system_back_key(&back, SDL_GetTicks64()))
                report_keys |= UI_REP_B_SYSTEM;
        }
#endif
        ui_report_keyboard(s, tap, report_kb_done);
        report_tap = report_kb_done = 0;
        r = ui_report_input(s, report_buttons(b) | report_keys);
        report_keys = 0;
        ui_report_poll(s);
        if (r != UI_REP_KEEP)
            g.held = ~0u;
        if (r == UI_REP_CLOSE)
            break;
#ifdef __SWITCH__
        if (r == UI_REP_KEYBOARD || (tap && r == UI_REP_KEEP && s->step == UI_REP_TYPE)) {
            report_swkbd(s);
            kbd_closed = SDL_GetTicks64();
        }
#else
        /* OK brings the on-screen keyboard up, or puts it away. */
        if (r == UI_REP_KEYBOARD)
            ui_report_keyboard_toggle(s);
#endif
        if (r == UI_REP_OPEN_URL && SDL_OpenURL(s->url_full) != 0)
            printf("gdl: report: no browser to open the issue form (%s)\n", SDL_GetError());
        screen_present();
        SDL_Delay(5);
    }
    if (SDL_IsTextInputActive())
        SDL_StopTextInput();
    gdl_event_hook = NULL;
    g.report = NULL;
    ui_report_close(s);
    g.s.page = UI_NET_MENU;
    g.held = ~0u;
}

/* "Saves" (docs/cross-save.md): export, import, restore, upload, download and sync, until
 * the player backs out; then the menu. Only here, before any session: the
 * start screen is never up during one, and the import refuses then too
 * (gdl_xapi_save_io). */
const char *gdl_xapi_user_dir(void); /* src/platform/xdk/xapi/file.c */

/* ---- cross-save's sync key (docs/cross-save.md, launcher/saves_sync.c) ---- */

/* The pull when the start screen opens, on a thread while the menu shows. */
static struct {
    SavesSync r;
    SDL_Thread *thread;
    volatile int done;
    char note[300];
} boot;

static int SDLCALL boot_thread(void *u)
{
    (void)u;
    saves_sync_run(&boot.r);
    boot.done = 1;
    return 0;
}

static void sync_fill(SavesSync *r, int push_only)
{
    memset(r, 0, sizeof *r);
    snprintf(r->url, sizeof r->url, "%s", gdl_sync_url(gdl_setting("GDL_SYNC_URL"), gdl_setting("GDL_REPORT_URL")));
    snprintf(r->user, sizeof r->user, "%s", gdl_xapi_user_dir());
    snprintf(r->key, sizeof r->key, "%s", saves_sync_key());
    r->io = gdl_xapi_save_io();
    r->push_only = push_only;
}

/* At exit: this run's saves pushed, if they changed. Nothing is ever taken
 * or asked here; a conflict waits for the next start. */
static void sync_at_exit(void)
{
    SavesSync r;

    if (boot.thread) {
        SDL_WaitThread(boot.thread, NULL);
        boot.thread = NULL;
    }
    saves_sync_free(&boot.r);
    if (!saves_sync_key()[0])
        return;
    sync_fill(&r, 1);
    saves_sync_run(&r);
    printf("gdl: sync: at exit: %s%s%s\n", saves_sync_text(&r),
           r.result == SAVES_SYNC_FAILED && r.err[0] ? " " : "", r.result == SAVES_SYNC_FAILED ? r.err : "");
    fflush(stdout);
    saves_sync_free(&r);
    gdl_http_cleanup();
}

static void boot_begin(void)
{
    static int registered;

    if (!saves_sync_key()[0] || !gdl_http_available())
        return;
#ifdef __SWITCH__
    gdl_nx_sockets(); /* on the main thread, as upd_begin, which may not have: [update] check = 0 */
#endif
    if (!registered) {
        atexit(sync_at_exit);
        registered = 1;
    }
    sync_fill(&boot.r, 0);
    boot.done = 0;
    boot.thread = SDL_CreateThread(boot_thread, "saves-sync", NULL);
    if (boot.thread)
        g.s.sync_note = "Syncing your saves...";
}

static void saves_page(SavesSync *ask);

/* The pull's outcome: a note on the menu, or the ask page. wait: block
 * until it is done (leaving the menu). */
static void boot_poll(int wait)
{
    SavesSync *r = &boot.r;

    if (!boot.thread || (!boot.done && !wait))
        return;
    SDL_WaitThread(boot.thread, NULL);
    boot.thread = NULL;
    printf("gdl: sync: at start: %s%s%s\n", saves_sync_text(r), r->err[0] ? " " : "", r->err);
    fflush(stdout);
    g.s.sync_note = NULL;
    switch (r->result) {
    case SAVES_SYNC_TOOK: g.s.sync_note = "Your saves from your other device are here."; break;
    case SAVES_SYNC_PUSHED: g.s.sync_note = "Your saves are synced."; break;
    case SAVES_SYNC_GONE: g.s.sync_note = "Sync is off: this key's saves are gone from the server."; break;
    case SAVES_SYNC_FAILED:
    case SAVES_SYNC_OFF:
        snprintf(boot.note, sizeof boot.note, "Saves not synced: %s", r->err[0] ? r->err : "no answer.");
        g.s.sync_note = boot.note;
        break;
    case SAVES_SYNC_ASK:
        if (!wait) {
            saves_page(r);
            g.s.sync_note = NULL;
        }
        break;
    default: break;
    }
    saves_sync_free(r);
}

static void saves_page(SavesSync *ask)
{
    static UiSaves s;

    /* ui_report.h's buttons are ui_saves.h's (report_buttons). */
    SDL_COMPILE_TIME_ASSERT(saves_buttons, UI_SAVES_B_OK == UI_REP_B_OK && UI_SAVES_B_X == UI_REP_B_X &&
                                               UI_SAVES_B_RIGHT == UI_REP_B_RIGHT);
#ifdef __SWITCH__
    gdl_nx_sockets(); /* on the main thread, as upd_begin, which may not have: [update] check = 0 */
#endif
    s.switch_buttons = g.s.switch_buttons;
    s.launcher = 0;
#ifdef __ANDROID__
    s.phone = 1;
#endif
    if (ask)
        ui_saves_open_ask(&s, gdl_xapi_user_dir(), gdl_xapi_save_io(), ask);
    else
        ui_saves_open(&s, gdl_xapi_user_dir(), gdl_xapi_save_io(), -1);
    g.saves = &s;
    g.held = ~0u;
    typed_keys(1);
    for (;;) {
        unsigned b;
        int c;

        if (!gdl_platform_poll()) {
            ui_saves_close(&s);
            screen_close();
            exit(0);
        }
        b = report_buttons(pressed());
        c = typed_keys(1);
        if (ctrl_held())
            c = 0;
        if (c && s.step == UI_SAVES_ENTRY) {
            /* A letter typed, not the game's A or B on the keyboard. */
            b = 0;
            ui_saves_type(&s, c);
        }
        ui_saves_poll(&s);
        if (ui_saves_input(&s, b) == UI_SAVES_CLOSE)
            break;
        screen_present();
        SDL_Delay(5);
    }
    ui_saves_close(&s);
    g.saves = NULL;
    g.s.page = UI_NET_MENU;
    g.held = ~0u;
}

/* ---- the game files (include/gdl_disc_pick.h) ---- */

const char *gdl_game_disc_base(void);         /* src/platform/sdl/main.c */
void gdl_game_disc_use(const char *path);
const char *gdl_game_disc_env(void);
int gdl_game_data_ok(void);                   /* datafill.c */

/* The game files in use, or "". */
static const char *disc_now(void)
{
    const char *dir = getenv("GDL_DISC_DIR"), *img = getenv("GDL_DISC_IMAGE");

    return img && *img ? img : dir && *dir ? dir : "";
}

#ifndef __ANDROID__
/* The Game files page until the player picks files the game takes (1) or
 * backs out (0). first: there are none yet. */
static int disc_page(int first, const char *note)
{
    static UiDisc s;
    static char was[1024];
    unsigned held = 0;
    uint64_t again = 0, last;
    int r = UI_DISC_KEEP, offered = 0, k;

    snprintf(was, sizeof was, "%s", first ? "" : disc_now());
    s.switch_buttons = g.s.switch_buttons;
    s.quits = first;
    s.set_by = gdl_game_disc_env();
    ui_disc_open(&s, gdl_game_disc_base(), was, note);
    /* The menu, where updates are offered, comes only after this page: a
     * release that can't take the player's files would keep them from the
     * one that can. After the search for disc images, not beside it. */
    if (first)
        upd_begin();
    g.disc = &s;
    g.held = ~0u;
    last = SDL_GetTicks64();
    while (r != UI_DISC_CLOSE) {
        unsigned b;

        if (!gdl_platform_poll()) {
            ui_disc_close(&s);
            screen_close();
            exit(0);
        }
        b = pressed();
        /* Up and down held: the list goes on. */
        k = scr.on ? 0 : g.held & (B_UP | B_DOWN);
        if ((unsigned)k != held) {
            held = (unsigned)k;
            again = SDL_GetTicks64() + 400;
        } else if (k && SDL_GetTicks64() >= again) {
            b |= (unsigned)k;
            again = SDL_GetTicks64() + 70;
        }
        if (b)
            last = SDL_GetTicks64();
        /* The newer release's page: on Y, as on the menu, and once by
         * itself, a second after the last press. */
        s.update = first && upd.state == UPD_AVAILABLE ? upd.rel.version : NULL;
        if (s.update && ((b & B_Y) || (!offered && SDL_GetTicks64() - last >= 1000))) {
            offered = 1;
            g.disc = NULL;
            g.s.update_version = s.update;
            upd_page(!(b & B_Y));
            g.disc = &s;
            s.leaving = 0;
            continue;
        }
        r = ui_disc_input(&s, report_buttons(b));
        if (r == UI_DISC_PICKED) {
            gdl_game_disc_use(s.picked);
            if (gdl_game_data_ok())
                break;
            /* The game, but a changed copy: its own check says no. */
            ui_disc_refuse(&s, "Its default.xbe isn't the US Xbox release's, or it was changed.");
            gdl_game_disc_use(was);
        }
        screen_present();
        SDL_Delay(5);
    }
    if (r == UI_DISC_PICKED) {
        printf("gdl: game files: %s\n", s.picked);
        if (gdl_setting_save("GDL_DISC_PATH", s.picked) != 0)
            printf("gdl: game files: the choice wasn't saved (no gdl.ini); it is asked for again next time\n");
        fflush(stdout);
    }
    ui_disc_close(&s);
    g.disc = NULL;
    g.held = ~0u;
    return r == UI_DISC_PICKED;
}
#endif

/* No game files, or not the game's: the player picks them before anything
 * else. Backing out closes the game. */
static void disc_first(void)
{
#ifdef __ANDROID__
    /* DiscActivity.java asks before the game starts: it asks again, and
     * says so when there were files and they were refused ("bad"). "none":
     * the image picked before is gone, or its card is out. */
    int any = *disc_now() != 0;

    if (any && gdl_game_data_ok())
        return;
    printf(any ? "gdl: the game files aren't the US Xbox release's: asking for others\n"
               : "gdl: no game files: asking for them\n");
    setenv("GDL_PICK_DISC", any ? "bad" : "none", 1);
    screen_close();
    gdl_title_restart(0, NULL);
#else
    static char note[1400];
    const char *vo = getenv("GDL_DISC_VIDEO_ONLY"), *picked = gdl_setting("GDL_DISC_PATH"), *bad = disc_now();
    char shown[80];
    int why, lost = gdl_title_was_lost();

    note[0] = 0;
    if (*bad && gdl_game_data_ok()) {
        if (lost) {
            printf("gdl: game files: the last run couldn't read one of them; saying so\n");
            disc_page(0, GDL_DISC_LOST_TEXT);
        }
        return;
    }
    /* The player's own pick is the one to name when it fails, also when a
     * wrong copy next to the game was found in its place. */
    if (!gdl_game_disc_env() && picked && *picked && gdl_disc_check(picked) != GDL_DISC_OK)
        bad = picked;
    if (*bad) {
        why = gdl_disc_check(bad);
        gdl_disc_name(bad, shown, sizeof shown);
        if (why != GDL_DISC_OK)
            snprintf(note, sizeof note, "%s: %s", shown, gdl_disc_check_text(why));
        else
            snprintf(note, sizeof note, "%s can't be used: it isn't the US Xbox release, or it was changed.", shown);
    } else if (vo && *vo == '1') {
        snprintf(note, sizeof note, "The disc folder holds only VIDEO_TS, the disc's small video part: a PC's DVD drive "
                                    "can't read the game. It needs a full image, made on an Xbox or a drive made for "
                                    "dumping Xbox discs.");
    }
    printf("gdl: no game files: asking for them\n");
    fflush(stdout);
    if (disc_page(1, note))
        return;
    printf("gdl: no game files chosen; the game closes\n");
    fflush(stdout);
    screen_close();
    exit(0);
#endif
}

/* The menu's Game files. */
static void disc_change(void)
{
#ifdef __ANDROID__
    /* Android's own picker, which belongs to the app's first screen: the
     * app starts again there and asks (DiscActivity.java). */
    setenv("GDL_PICK_DISC", "1", 1);
    screen_close();
    gdl_title_restart(0, NULL);
#else
    disc_page(0, NULL);
    g.s.page = UI_NET_MENU;
#endif
}

/* ---- the controls (include/gdl_controls_help.h) ---- */

/* What each control does, by the buttons of the controller in hand, or by
 * the keyboard's keys when there is none. play: it came up by itself before
 * the first Play, and OK goes on into the game (1) while Back returns to
 * the menu (0). Opened from the menu, either button goes back. */
static int controls_page(int play)
{
    static GdlControlsHelp lines[GDL_CONTROLS_HELP_ROWS];
    static char ok[GDL_CONTROLS_HELP_NAME_MAX], back[GDL_CONTROLS_HELP_NAME_MAX];
    unsigned b = 0;

    printf("gdl: start screen: the Controls page%s\n", play ? ", before the first Play" : "");
    fflush(stdout);
    gdl_controls_help_shown();
    g.s.controls = lines;
    g.s.controls_play = play;
    g.held = ~0u;
    while (!(b & (B_OK | B_START | B_BACK))) {
        int keys;

        if (!gdl_platform_poll()) {
            screen_close();
            exit(0);
        }
        b = pressed();
#ifdef __ANDROID__
        keys = 0; /* its keyboard is rare: a controller's buttons, connected or not */
#else
        keys = gdl_buttons_has_keys(0) && !gdl_pad_has_controller(0);
#endif
        g.s.controls_n = gdl_controls_help(keys, lines, GDL_CONTROLS_HELP_ROWS);
        gdl_controls_help_key(GDL_CONTROLS_HELP_START, ok, sizeof ok);
        gdl_controls_help_key(GDL_CONTROLS_HELP_BACK, back, sizeof back);
        g.s.key_ok = keys ? ok : NULL;
        g.s.key_back = keys ? back : NULL;
        g.s.page = UI_NET_CONTROLS;
        screen_present();
        SDL_Delay(5);
    }
    g.s.page = UI_NET_MENU;
    g.held = ~0u;
    return (b & (B_OK | B_START)) != 0;
}

/* The first start after a crash: offered once per crash report. */
static void report_crash_prompt(void)
{
    char key[160];
    const char *e = getenv("GDL_REPORT_PROMPT");

    if (e && strcmp(e, "0") == 0)
        return;
    if (!gdl_report_crash_pending(gdl_run_dir(), key, sizeof key))
        return;
    printf("gdl: report: the last run crashed (%s); asking to report it\n", key);
    fflush(stdout);
    gdl_report_crash_seen(gdl_run_dir(), key);
    report_page(1);
}

/* A file on the disc can't be read in the game, or it stopped with an
 * error: only its own thread may close the window and start again. */
static SDL_threadID game_thread;

static void disc_lost(void)
{
    if (SDL_ThreadID() == game_thread)
        gdl_title_disc_lost();
}

static void game_fatal(int code)
{
    if (SDL_ThreadID() == game_thread)
        gdl_title_fatal(code);
}

void gdl_start_screen(void)
{
    const char *frames = getenv("GDL_FRAMES"), *on = gdl_setting("GDL_START_SCREEN");
    static char code[7 + 160]; /* Join online's: the one tried last */
    uint64_t quit_at;
    int quit_secs, again = 0;
    char invited[7]; /* an invite link is answered on this screen, asked for or not */

    /* The Graphics page's Restart now, with or without this screen. */
    if (gdl_game_restart_can())
        gdl_gfx_restart_hook = gdl_game_restart;
    game_thread = SDL_ThreadID();
    gdl_disc_failed_hook = disc_lost;
    gdl_fatal_hook = game_fatal;
    if ((!getenv("GDL_START_SCREEN_SCRIPT") &&
         (gdl_config.headless || (frames && *frames && strcmp(frames, "0") != 0) ||
          (on && strcmp(on, "0") == 0 && !invite_env(invited)))) ||
        screen_open() != 0) {
        /* Headless too: the notice draws to the hidden window; the end
         * page is logged, and the run starts again only with GDL_NET_THEN
         * (net_title.c). */
        const char *rec = getenv("GDL_NET_LOBBY_FRAMES"), *check = getenv("GDL_NETCHECK");

        /* [net] start_screen = 0: still a player, who needs game files, the
         * right ones: the game closes on wrong ones, on the Switch without
         * a word. Not GDL_NETCHECK's run (netcheck.c), which needs none. */
        if (!gdl_config.headless && !(check && *check) &&
            !(frames && *frames && strcmp(frames, "0") != 0) && !(*disc_now() && gdl_game_data_ok()) &&
            screen_open() == 0) {
            disc_first();
            screen_close();
        }

        gdl_net_notice_hook = notice_hook;
        gdl_net_end_hook = end_hook;
        gdl_net_title_hook = gdl_title_restart;
        if (gdl_config.net && rec && *rec && screen_open() == 0) {
            /* Recording the lobby (frames_save): drawn, as a player sees it. */
            run_lobby();
            screen_close();
        } else if (gdl_config.net || getenv("GDL_NET_CATCHUP")) {
            /* GDL_NET_CATCHUP: a session's log played back (tests, net.c). */
            gdl_net_start();
        }
        /* Refused by the host: say why (no start screen to go back to),
         * then close rather than play alone without saying so. */
        if (gdl_net_refused(NULL) && screen_open() == 0) {
            const char *m = gdl_setting("GDL_NET");
            g.s.online = m && strstr(m, "online") != NULL;
            refused_page(0, NULL);
            screen_close();
            printf("gdl: net: the host didn't let this console in; the game closes\n");
            fflush(stdout);
            /* Closes with exit 5, unless GDL_NET_THEN says what the next
             * run does (tests). */
            gdl_net_close(0);
            gdl_title_restart(5, NULL);
            exit(5);
        }
        return;
    }
    gdl_net_notice_hook = notice_hook;
    printf("gdl: start screen\n");
    fflush(stdout);
    script_open();
    disc_first();
    if (gdl_config.net) {
        const char *mode = gdl_setting("GDL_NET"), *room = gdl_setting("GDL_NET_ROOM");
        int join = mode && !SDL_strcasecmp(mode, "join-online"), r = run_lobby();

        if (r == 0) {
            screen_close();
            return;
        }
        /* Started straight into a lobby ([net] mode, GDL_NET) and not let
         * in (removed, mid-game, full, another build or settings): say why,
         * as a join from the menu does, then the menu. An invite link's
         * room that is gone: the code page, which says so. */
        again = r < 0 && join && room && strlen(room) == 6;
        if (again && gdl_net_no_room())
            g.s.note = NO_ROOM_NOTE;
        else if (refused_page(1, NULL))
            again = 0;
        if (again) {
            memcpy(code, room, 7);
            g.s.sel = UI_NET_JOIN_ONLINE;
        }
        g.held = ~0u;
    }
    gdl_config.net = 0;
    g.s.page = UI_NET_MENU;
    g.s.server = gdl_net_server();
    g.s.report_hint = 1;
    g.held = ~0u;
    upd_begin();
    report_crash_prompt();
    boot_begin();
    /* Hardware tests: GDL_START_SCREEN_SECS=<n> quits from the menu after
     * n seconds, once any update check has finished, as a player leaving
     * the update page does (two launches in one Homebrew Menu session,
     * docs/switch.md). GDL_FRAMES skips this screen, and the check with it. */
    quit_secs = getenv("GDL_START_SCREEN_SECS") ? atoi(getenv("GDL_START_SCREEN_SECS")) : 0;
    quit_at = SDL_GetTicks64() + (uint64_t)quit_secs * 1000u;
    for (;;) {
        static uint64_t back_armed;
        unsigned b;

        if (!gdl_platform_poll() ||
            (quit_secs > 0 && SDL_GetTicks64() >= quit_at && upd.state != UPD_CHECKING)) {
            if (quit_secs > 0)
                printf("gdl: start screen: quit (GDL_START_SCREEN_SECS=%d)\n", quit_secs);
            fflush(stdout);
            screen_close();
            exit(0);
        }
        boot_poll(0);
        b = again ? B_OK : pressed(); /* again: the code page, after a join that failed */
        again = 0;
        g.s.page = UI_NET_MENU;
        g.s.update_version = upd.state == UPD_AVAILABLE ? upd.rel.version : NULL;
#ifdef __ANDROID__
        g.s.no_pad = !scr.on && !gdl_pad_has_controller(0);
#endif
        /* Android's Back leaves the app as its Home does, the menu still
         * there on return; a pad's B does nothing here. */
        if (b & ~(unsigned)B_BACK)
            back_armed = 0;
        if (gdl_pad_system_back_leave(&back_armed, (b & B_BACK) != 0)) {
            printf("gdl: start screen: Back leaves the app\n");
            fflush(stdout);
            SDL_MinimizeWindow(g.win);
        }
        if ((b & B_Y) && g.s.update_version) {
            upd_page(0);
            continue;
        }
        if (b & B_X) {
            report_page(0);
            continue;
        }
        if (b & B_UP)
            g.s.sel = (g.s.sel + UI_NET_ITEMS - 1) % UI_NET_ITEMS;
        if (b & B_DOWN)
            g.s.sel = (g.s.sel + 1) % UI_NET_ITEMS;
        if (g.s.server && *g.s.server && invite_take(code)) {
            /* As Join online chosen, with the invite's room filled in: the
             * player goes in, or not, with one press. */
            g.s.sel = UI_NET_JOIN_ONLINE;
            g.s.note = invite_note;
            b = B_OK;
        }
        if (b & (B_OK | B_START)) {
            /* The pull finishes before a game starts: it may replace saves. */
            boot_poll(1);
            if (g.s.sel == UI_NET_PLAY) {
                /* A script presses its way into the game: no page it
                 * doesn't know of (GDL_CONTROLS_SEEN=0 shows it anyway). */
                if (gdl_controls_help_due() && (!scr.on || getenv("GDL_CONTROLS_SEEN")) && !controls_page(1))
                    continue;
                break;
            }
            if (g.s.sel == UI_NET_SHOW_CONTROLS) {
                controls_page(0);
                continue;
            }
            if (g.s.sel == UI_NET_SAVES) {
                boot_poll(1);
                saves_page(NULL);
                continue;
            }
            if (g.s.sel == UI_NET_DISC) {
                disc_change();
                continue;
            }
            if (g.s.sel >= UI_NET_HOST_ONLINE) {
                if (!g.s.server || !*g.s.server) {
                    screen_present();
                    SDL_Delay(5);
                    continue;
                }
                if (g.s.sel == UI_NET_JOIN_ONLINE && !code_entry(code)) {
                    g.held = ~0u;
                    continue;
                }
                if (g.s.sel == UI_NET_FIND_ONLINE && !find_page(code)) {
                    g.s.page = UI_NET_MENU;
                    g.held = ~0u;
                    continue;
                }
                gdl_net_set_online(g.s.sel == UI_NET_HOST_ONLINE ? "" : code);
                gdl_net_configure(g.s.sel == UI_NET_HOST_ONLINE ? 1 : 2);
            } else {
                gdl_net_set_online(NULL);
                gdl_net_configure(g.s.sel == UI_NET_HOST ? 1 : 2);
            }
            {
                int r = run_lobby();
                if (r == 0)
                    break;
                /* Joining by a code that no room has, or with no network at
                 * all: the code page again, which says so (docs/online.md).
                 * The host had another build, or was full, or the server
                 * didn't answer; or hosting, or a game found, that fails: a
                 * page of its own says why. */
                again = r < 0 && g.s.sel == UI_NET_JOIN_ONLINE;
                if (again && gdl_net_no_room())
                    g.s.note = NO_ROOM_NOTE;
                else if (refused_page(1, r < 0 && !again ? g.s.note : NULL))
                    again = 0;
                if (!again)
                    g.s.note = NULL; /* the lobby's */
            }
            g.held = ~0u;
        }
        screen_present();
        SDL_Delay(5);
    }
    printf("gdl: start screen: %s\n", gdl_net_active() ? (g.s.online ? "an online game" : "a LAN game") : "play");
    fflush(stdout);
    screen_close();
}
