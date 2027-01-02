/* The game's start screen and lobby (net_screen.c), used as a player uses
 * them: a keyboard and a pad press buttons pass by pass on a made-up clock,
 * and what the pages show is read back in the words launcher/ui_net.c and
 * ui_report.c draw. Keys arrive as they do on a PC, as SDL's events and as
 * the pad's buttons through pad.c's own default bindings: a typed T is also
 * the pad's Up, Z its A, X its B and Backspace its Back. The window, the
 * network, the updater, the saves, the disc and threads are stand-ins; no
 * game files, and nothing is read from or written to the user's folder.
 *
 * A page that never ends (a lost press, a timeout that doesn't come) fails
 * after a number of passes instead of hanging. */
#include <SDL.h>

#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* All net_screen.c includes, first: the names changed below then reach only
 * its own calls. */
#include "gdl_disc_pick.h"
#include "gdl_gl.h"
#include "gdl_invite.h"
#include "gdl_net.h"
#include "gdl_pad_layout.h"
#include "gdl_platform.h"
#include "gdl_report.h"
#include "gdl_room_keys.h"
#include "gdl_rt.h"
#include "gdl_run.h"
#include "gdl_system_back.h"
#include "gdl_update.h"
#include "ui_disc.h"
#include "ui_draw.h"
#include "ui_font.h"
#include "ui_net.h"
#include "ui_report.h"
#include "ui_saves.h"

#if defined(__linux__)
#include <unistd.h>
#endif

static int failures;
static const char *part = ""; /* the test running, for the messages */

#define CHECK(c)                                                                              \
    do {                                                                                      \
        if (!(c)) {                                                                           \
            fprintf(stderr, "%s:%d: CHECK failed (%s): %s\n", __FILE__, __LINE__, part, #c);  \
            failures++;                                                                       \
        }                                                                                     \
    } while (0)

static void same(int line, const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        fprintf(stderr, "%s:%d: CHECK failed (%s):\n  got  \"%s\"\n  want \"%s\"\n", __FILE__, line, part, got, want);
        failures++;
    }
}
#define SAME(got, want) same(__LINE__, got, want)

static void env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

/* ---- the made-up clock, and leaving a page that calls exit ---- */

static uint64_t clock_ms;
static unsigned pass_ms; /* how long a pass takes */
static int passes;
static jmp_buf out;
static int left; /* what exit was given, or NOT_LEFT */
enum { NOT_LEFT = -1, STUCK = -2 };

static uint64_t ticks(void)
{
    return clock_ms;
}

static void no_delay(Uint32 ms)
{
    (void)ms;
}

static void leave_run(int code)
{
    left = code;
    longjmp(out, 1);
}

static void (*at_exit[4])(void);
static int at_exits;
static int keep_at_exit(void (*fn)(void))
{
    if (at_exits < 4)
        at_exit[at_exits++] = fn;
    return 0;
}

/* ---- the keyboard and the pad ---- */

static Uint8 keys[SDL_NUM_SCANCODES];
static GdlNetPad pad; /* the controller, in the player's other hand */

/* pad.c reads player 1's keyboard here (src/platform/sdl/vpad.c, which
 * this program leaves out). */
int gdl_vpad_on(void)
{
    return 1;
}
const uint8_t *gdl_vpad_keys(int *nkeys)
{
    *nkeys = SDL_NUM_SCANCODES;
    return keys;
}
void gdl_vpad_init(void)
{
}
void gdl_vpad_frame(void)
{
}

static const Uint8 *keyboard(int *n)
{
    if (n)
        *n = SDL_NUM_SCANCODES;
    return keys;
}

/* The keyboard through the bindings, and the controller with it. */
static void pad_and_keys(GdlNetPad *p)
{
    gdl_pad_local_state(p);
    p->buttons |= pad.buttons;
    for (int i = 0; i < 8; i++)
        if (pad.analog[i] > p->analog[i])
            p->analog[i] = pad.analog[i];
    if (pad.ly)
        p->ly = pad.ly;
}

/* The text a key press types, one entry for each press sent and not read
 * yet, 0 for none. It isn't pushed as an event of its own: sdl2-compat (SDL 3
 * under SDL 2's name) crashes on a pushed SDL_TEXTINPUT. */
static char typed[256];
static unsigned typed_in, typed_out;
static char typed_now; /* the next event's */

/* SDL_PollEvent, with each press's text after it. */
static int next_event(SDL_Event *ev)
{
    if (typed_now) {
        SDL_zerop(ev);
        ev->type = SDL_TEXTINPUT;
        ev->text.text[0] = typed_now;
        typed_now = 0;
        return 1;
    }
    if (!SDL_PollEvent(ev))
        return 0;
    if (ev->type == SDL_KEYDOWN && typed_out != typed_in)
        typed_now = typed[typed_out++ % sizeof typed];
    return 1;
}

static void key_event(Uint32 type, SDL_Scancode sc, Uint16 mod, int repeat)
{
    SDL_Event e;

    SDL_zero(e);
    e.type = type;
    e.key.state = type == SDL_KEYDOWN ? SDL_PRESSED : SDL_RELEASED;
    e.key.repeat = (Uint8)repeat;
    e.key.keysym.scancode = sc;
    e.key.keysym.sym = SDL_GetKeyFromScancode(sc);
    e.key.keysym.mod = mod;
    /* A key that types also sends its text, where text is asked for. */
    if (type == SDL_KEYDOWN)
        typed[typed_in++ % sizeof typed] =
            !(mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) && e.key.keysym.sym >= ' ' && e.key.keysym.sym < 0x7F &&
                    SDL_IsTextInputActive()
                ? (char)e.key.keysym.sym
                : 0;
    SDL_PushEvent(&e);
}

static const struct {
    const char *name;
    unsigned bit;
    int analog; /* or -1 */
} pad_names[] = {{"Up", 0x0001, -1},    {"Down", 0x0002, -1}, {"Left", 0x0004, -1}, {"Right", 0x0008, -1},
                 {"Start", 0x0010, -1}, {"Back", 0x0020, -1}, {"A", 0, 0},          {"B", 0, 1},
                 {"X", 0, 2},           {"Y", 0, 3}};

static void pad_button(const char *name, int down)
{
    for (size_t i = 0; i < sizeof pad_names / sizeof pad_names[0]; i++) {
        if (strcmp(name, pad_names[i].name) != 0)
            continue;
        if (pad_names[i].analog >= 0)
            pad.analog[pad_names[i].analog] = down ? 255 : 0;
        else if (down)
            pad.buttons |= (uint16_t)pad_names[i].bit;
        else
            pad.buttons &= (uint16_t)~pad_names[i].bit;
        return;
    }
    fprintf(stderr, "test: no pad button %s\n", name);
    failures++;
}

/* What the player does, a word a pass:
 *
 *   T Return Keypad_5 that key (SDL's name for it), up again a pass later
 *   +T   -T           held down; let go
 *   ^V @V !Return $Return   the key with Ctrl, Cmd, Alt or Shift
 *   T&7               both, down and up again within one pass
 *   pad:A pad:+A pad:-A   the controller's button
 *   wait:500          nothing for that many ms
 *   thread            what runs in the background finishes
 *   close             the window is closed
 *
 * With no words left the player only watches. */
static const char *todo;
static uint64_t wait_until, held_since;
static SDL_Scancode tapped, held;
static Uint16 tapped_mod;
static char pad_tapped[8];

static SDL_Scancode key_named(const char *word)
{
    char name[24];
    SDL_Scancode sc;

    snprintf(name, sizeof name, "%s", word);
    for (char *p = name; *p; p++)
        if (*p == '_')
            *p = ' ';
    sc = SDL_GetScancodeFromName(name);
    if (sc == SDL_SCANCODE_UNKNOWN) {
        fprintf(stderr, "test: no key %s\n", name);
        failures++;
    }
    return sc;
}

static void modifier(Uint16 mod, int down)
{
    SDL_Scancode sc = mod & KMOD_CTRL  ? SDL_SCANCODE_LCTRL
                      : mod & KMOD_GUI ? SDL_SCANCODE_LGUI
                      : mod & KMOD_ALT ? SDL_SCANCODE_LALT
                                       : SDL_SCANCODE_LSHIFT;

    if (!mod)
        return;
    keys[sc] = (Uint8)down;
    SDL_SetModState(down ? (SDL_Keymod)mod : KMOD_NONE);
    key_event(down ? SDL_KEYDOWN : SDL_KEYUP, sc, down ? mod : 0, 0);
}

static void tap(const char *name, Uint16 mod)
{
    tapped = key_named(name);
    tapped_mod = mod;
    modifier(mod, 1);
    keys[tapped] = 1;
    key_event(SDL_KEYDOWN, tapped, mod, 0);
}

static void run_thread(void);

static void act(const char *w)
{
    if (!strcmp(w, "thread")) {
        run_thread();
    } else if (!strcmp(w, "close")) {
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_QUIT;
        SDL_PushEvent(&e);
    } else if (!strncmp(w, "wait:", 5)) {
        wait_until = clock_ms + (uint64_t)atoi(w + 5);
    } else if (!strncmp(w, "pad:+", 5)) {
        pad_button(w + 5, 1);
    } else if (!strncmp(w, "pad:-", 5)) {
        pad_button(w + 5, 0);
    } else if (!strncmp(w, "pad:", 4)) {
        snprintf(pad_tapped, sizeof pad_tapped, "%s", w + 4);
        pad_button(pad_tapped, 1);
    } else if (w[0] == '+' && w[1]) {
        held = key_named(w + 1);
        held_since = clock_ms;
        keys[held] = 1;
        key_event(SDL_KEYDOWN, held, 0, 0);
    } else if (w[0] == '-' && w[1]) {
        SDL_Scancode sc = key_named(w + 1);
        keys[sc] = 0;
        key_event(SDL_KEYUP, sc, 0, 0);
        held = SDL_SCANCODE_UNKNOWN;
    } else if (w[0] == '^' && w[1]) {
        tap(w + 1, KMOD_LCTRL);
    } else if (w[0] == '@' && w[1]) {
        tap(w + 1, KMOD_LGUI);
    } else if (w[0] == '!' && w[1]) {
        tap(w + 1, KMOD_LALT);
    } else if (w[0] == '$' && w[1]) {
        tap(w + 1, KMOD_LSHIFT);
    } else if (strchr(w, '&')) {
        /* Faster than a pass: only the events tell. */
        for (; *w; w += *w == '&') {
            char one[24];
            size_t n = strcspn(w, "&");
            snprintf(one, sizeof one, "%.*s", (int)n, w);
            key_event(SDL_KEYDOWN, key_named(one), 0, 0);
            key_event(SDL_KEYUP, key_named(one), 0, 0);
            w += n;
        }
    } else {
        tap(w, 0);
    }
}

static void player(void)
{
    char w[32];
    size_t n;

    /* The page shows before anyone presses anything on it. */
    if (passes == 1)
        return;
    /* A key held goes on typing by itself after half a second. */
    if (held && clock_ms - held_since >= 500)
        key_event(SDL_KEYDOWN, held, 0, 1);
    if (tapped) {
        keys[tapped] = 0;
        key_event(SDL_KEYUP, tapped, tapped_mod, 0);
        modifier(tapped_mod, 0);
        tapped = SDL_SCANCODE_UNKNOWN;
        return;
    }
    if (pad_tapped[0]) {
        pad_button(pad_tapped, 0);
        pad_tapped[0] = 0;
        return;
    }
    if (clock_ms < wait_until)
        return;
    todo += strspn(todo, " ");
    n = strcspn(todo, " ");
    if (!n)
        return;
    snprintf(w, sizeof w, "%.*s", (int)n, todo);
    todo += n;
    act(w);
}

/* Keys the pages left for the platform (its fullscreen keys among them). */
static int passed_on[SDL_NUM_SCANCODES];

/* As gdl_platform_poll: the events, each to the page's hook first. */
static int poll_pass(void)
{
    SDL_Event ev;

    if (++passes > 3000) {
        fprintf(stderr, "test: (%s) the page never ended\n", part);
        failures++;
        leave_run(STUCK);
    }
    clock_ms += pass_ms;
    player();
    while (next_event(&ev)) {
        if (ev.type == SDL_QUIT)
            return 0;
        if (gdl_event_hook && gdl_event_hook(&ev))
            continue;
        if (ev.type == SDL_KEYDOWN)
            passed_on[ev.key.keysym.scancode]++;
    }
    return 1;
}

/* ---- the pages as drawn ---- */

static UiNet shown; /* the page last drawn */
static int draws;
static char film[4096]; /* each picture that differs from the one before, a word each */
static char film_last[64];
static char code_note[256]; /* what the code page said last, under its boxes */
static char refusal[512];   /* and the page that says why there is no game */
static char words[8192]; /* the text on the page, a line each (page_words) */

static void add_words(const char *s)
{
    size_t n = strlen(words);
    snprintf(words + n, sizeof words - n, "%s\n", s);
}

/* The drawing's text, kept instead of drawn (launcher/ui_font.c). */
void ui_font_flush(void)
{
}
int ui_font_init(void)
{
    return 0;
}
float ui_text_width(UiCanvas *c, int face, float size, const char *s)
{
    (void)c;
    (void)face;
    return size * 0.5f * (float)strlen(s);
}
float ui_text_width_tracked(UiCanvas *c, int face, float size, float track, const char *s)
{
    (void)track;
    return ui_text_width(c, face, size, s);
}
void ui_text_log_page(const char *name)
{
    (void)name;
}
float ui_text(UiCanvas *c, int face, float size, float x, float y, uint32_t color, const char *s)
{
    (void)y;
    (void)color;
    add_words(s);
    return x + ui_text_width(c, face, size, s);
}
float ui_text_tracked(UiCanvas *c, int face, float size, float track, float x, float y, uint32_t color, const char *s)
{
    (void)track;
    return ui_text(c, face, size, x, y, color, s);
}
float ui_text_wrap(UiCanvas *c, int face, float size, float x, float y, float w, float lh, uint32_t color, const char *s)
{
    (void)w;
    ui_text(c, face, size, x, y, color, s);
    return lh;
}
const char *ui_fit_end(UiCanvas *c, int face, float size, float w, const char *s, char *to, int n)
{
    (void)c;
    (void)face;
    (void)size;
    (void)w;
    snprintf(to, (size_t)n, "%s", s);
    return to;
}
const char *ui_fit_mid(UiCanvas *c, int face, float size, float w, const char *s, char *to, int n)
{
    return ui_fit_end(c, face, size, w, s, to, n);
}
void ui_center_text(UiCanvas *c, int face, float size, float x, float y, float w, float h, uint32_t color,
                    const char *s)
{
    (void)w;
    (void)h;
    ui_text(c, face, size, x, y, color, s);
}

static uint32_t tiny[96 * 54];
static const UiReport *shown_report;

/* The words on the page last drawn, drawn again a tenth the size. */
static const char *page_words(void)
{
    UiCanvas c;

    words[0] = 0;
    ui_canvas_init(&c, tiny, 96, 54, 0.1f);
    if (shown_report)
        ui_report_draw(&c, shown_report, UI_NET_W, UI_NET_H);
    else
        ui_net_draw(&c, &shown);
    return words;
}

static int says(const char *s)
{
    return strstr(page_words(), s) != NULL;
}

static void film_word(const char *fmt, ...)
{
    char w[64];
    size_t n = strlen(film);
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(w, sizeof w, fmt, ap);
    va_end(ap);
    if (!strcmp(w, film_last))
        return;
    snprintf(film_last, sizeof film_last, "%s", w);
    snprintf(film + n, sizeof film - n, "%s%s", n ? " " : "", w);
}

static void picture(UiCanvas *c, const UiNet *s)
{
    char code[8];

    (void)c;
    shown = *s;
    shown_report = NULL;
    draws++;
    switch (s->page) {
    case UI_NET_MENU:
        film_word("menu%d", s->sel);
        break;
    case UI_NET_CODE:
        for (int i = 0; i < 6; i++)
            code[i] = s->code[i] ? s->code[i] : '.';
        code[6] = 0;
        film_word("%s", code);
        snprintf(code_note, sizeof code_note, "%s", s->note ? s->note : "");
        break;
    case UI_NET_LOBBY:
        film_word("lobby");
        break;
    case UI_NET_ENDED:
        film_word("ended");
        break;
    case UI_NET_REFUSED:
        film_word("refused");
        snprintf(refusal, sizeof refusal, "%s: %s", s->end_title, s->end_line ? s->end_line : "");
        break;
    case UI_NET_DESYNC:
        film_word("desync");
        break;
    case UI_NET_FIND:
        film_word("find%d", s->find_sel);
        break;
    default:
        film_word("update%d", s->update_step);
        break;
    }
}

static void picture_report(UiCanvas *c, const UiReport *s, float w, float h)
{
    (void)c;
    (void)w;
    (void)h;
    shown_report = s;
    draws++;
    film_word("report%d", s->step);
}

static void picture_saves(UiCanvas *c, const UiSaves *s, float w, float h)
{
    (void)c;
    (void)w;
    (void)h;
    draws++;
    film_word("saves%d", s->step);
}

static void picture_disc(UiCanvas *c, const UiDisc *s, float w, float h)
{
    (void)c;
    (void)s;
    (void)w;
    (void)h;
    draws++;
    film_word("disc");
}

/* ---- the window ---- */

static int a_window;
static int win_w = 1280, win_h = 720;
/* The last picture: its size, where it went in the window, and how. */
static struct {
    int w, h, x0, y0, x1, y1, sx, sy;
    GLenum filter;
} sent;
static SDL_Window *window_now(void)
{
    return (SDL_Window *)(void *)&a_window;
}
static void window_size(SDL_Window *win, int *w, int *h)
{
    (void)win;
    *w = win_w;
    *h = win_h;
}
static void window_swap(SDL_Window *win)
{
    (void)win;
}
static int gl_ready(void)
{
    return 1;
}
static int no_url(const char *url)
{
    (void)url;
    return 0;
}

static void GDL_GLAPI gl_names(GLsizei n, GLuint *t)
{
    for (GLsizei i = 0; i < n; i++)
        t[i] = 1;
}
static void GDL_GLAPI gl_drop(GLsizei n, const GLuint *t)
{
    (void)n;
    (void)t;
}
static void GDL_GLAPI gl_bind(GLenum target, GLuint t)
{
    (void)target;
    (void)t;
}
static void GDL_GLAPI gl_param(GLenum target, GLenum p, GLint v)
{
    (void)target;
    (void)p;
    (void)v;
}
static void GDL_GLAPI gl_image(GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum fmt,
                               GLenum type, const void *p)
{
    (void)target;
    (void)level;
    (void)ifmt;
    sent.w = w;
    sent.h = h;
    (void)b;
    (void)fmt;
    (void)type;
    (void)p;
}
static void GDL_GLAPI gl_attach(GLenum target, GLenum att, GLenum textarget, GLuint t, GLint level)
{
    (void)target;
    (void)att;
    (void)textarget;
    (void)t;
    (void)level;
}
static void GDL_GLAPI gl_disable(GLenum cap)
{
    (void)cap;
}
static void GDL_GLAPI gl_viewport(GLint x, GLint y, GLsizei w, GLsizei h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
static void GDL_GLAPI gl_color(GLfloat r, GLfloat gr, GLfloat b, GLfloat a)
{
    (void)r;
    (void)gr;
    (void)b;
    (void)a;
}
static void GDL_GLAPI gl_clear(GLbitfield mask)
{
    (void)mask;
}
static void GDL_GLAPI gl_blit(GLint sx0, GLint sy0, GLint sx1, GLint sy1, GLint dx0, GLint dy0, GLint dx1, GLint dy1,
                              GLbitfield mask, GLenum filter)
{
    (void)sx0;
    (void)sy0;
    sent.sx = sx1;
    sent.sy = sy1;
    sent.x0 = dx0;
    sent.y0 = dy1; /* the picture's first row is the top */
    sent.x1 = dx1;
    sent.y1 = dy0;
    (void)mask;
    sent.filter = filter;
}
static const GLubyte *GDL_GLAPI gl_string(GLenum name)
{
    (void)name;
    return (const GLubyte *)"a test's GPU";
}

/* ---- threads: run when waited for, or when the test says so ---- */

static SDL_ThreadFunction thread_fn;
static void *thread_data;
static int a_thread;

static void run_thread(void)
{
    SDL_ThreadFunction fn = thread_fn;

    thread_fn = NULL;
    if (fn)
        fn(thread_data);
}
static SDL_Thread *start_thread(SDL_ThreadFunction fn, const char *name, void *data)
{
    (void)name;
    run_thread();
    thread_fn = fn;
    thread_data = data;
    return (SDL_Thread *)(void *)&a_thread;
}
static void wait_thread(SDL_Thread *t, int *status)
{
    (void)t;
    (void)status;
    run_thread();
}

/* ---- the network (net.c) ---- */

static GdlNetLobby lobby;      /* as net.c would show it */
static char net_log[1024];     /* what the screen asked of the network, in order */
static int session;            /* a game started */
static int lobby_ends;         /* the lobby ends by itself after this many passes: 0 never */
static const char *refused_title, *refused_line;
static int refused_times;      /* how many joins are turned away */
static const char *net_fails;  /* why the next one fails without a refusal, as its last note says */
static int net_no_room;        /* no room has the next join's code */
static int no_room;            /* ... nor the last one's: net.c refuses it, and says which refusal it is */
static int net_none;           /* and it does so before any lobby: no network at all */
static const char *last_code = "";

static void net_say(const char *fmt, ...)
{
    size_t n = strlen(net_log);
    va_list ap;

    if (n && n + 1 < sizeof net_log) {
        net_log[n++] = ' ';
        net_log[n] = 0;
    }
    va_start(ap, fmt);
    vsnprintf(net_log + n, sizeof net_log - n, fmt, ap);
    va_end(ap);
}

static void net_configure(int mode)
{
    lobby.mode = mode;
    net_say("%s", mode == 1 ? "host" : "join");
}
static void net_set_online(const char *room)
{
    lobby.online = room != NULL;
    net_say("%s", !room ? "lan" : *room ? room : "new-room");
}
/* As net.c's lobby loop: a pass, the hook (none without a start screen),
 * what it asks for. */
static int net_start(void)
{
    session = 0;
    if (refused_times > 0) {
        refused_times--;
        snprintf(lobby.note, sizeof lobby.note, "the host said no");
        poll_pass();
        if (gdl_net_lobby_hook)
            gdl_net_lobby_hook(&lobby);
        return 0;
    }
    no_room = 0;
    if (net_no_room) {
        net_no_room = 0;
        no_room = 1;
        poll_pass();
        gdl_net_lobby_hook(&lobby);
        snprintf(lobby.note, sizeof lobby.note, "the server: no room has that code");
        return 0;
    }
    if (net_fails) {
        /* The reason comes after the lobby's last picture. */
        if (!net_none) {
            poll_pass();
            gdl_net_lobby_hook(&lobby);
        }
        snprintf(lobby.note, sizeof lobby.note, "%s", net_fails);
        net_fails = NULL;
        return 0;
    }
    for (int n = 1;; n++) {
        int r;
        if (!poll_pass())
            leave_run(0);
        r = gdl_net_lobby_hook ? gdl_net_lobby_hook(&lobby) : GDL_NET_KEEP;
        if (r == GDL_NET_CANCEL) {
            net_say("left");
            snprintf(lobby.note, sizeof lobby.note, "left the lobby");
            return 1;
        }
        if (r == GDL_NET_BEGIN || (lobby_ends && n >= lobby_ends)) {
            net_say("begin");
            session = 1;
            return 0;
        }
    }
}
static int net_active(void)
{
    return session;
}
static int net_code_unknown(void)
{
    return no_room;
}
static const char *net_refused(const char **line)
{
    const char *t = refused_title;

    if (no_room) {
        if (line)
            *line = "Its host may have closed it.";
        return "That room isn't open";
    }
    if (!line || !t)
        return t;
    *line = refused_line;
    if (!refused_times)
        refused_title = NULL; /* said once a join, as the next gdl_net_start clears it */
    return t;
}
static const char *net_room_code(void)
{
    return last_code;
}
static const char *net_note(void)
{
    return lobby.note;
}
static void net_close(int keep)
{
    net_say("close%d", keep);
}
static void net_lobby_ready(int ready)
{
    lobby.ready = ready;
    net_say(ready ? "ready" : "not-ready");
}
static void net_lobby_remove(int port)
{
    lobby.in_mask &= ~(1u << port);
    net_say("remove%d", port);
}
static int room_sets;
static void net_lobby_set(const GdlNetRoom *r)
{
    lobby.room = *r;
    room_sets++;
}
static GdlNetBrowse listed; /* the server's answer */
static int browse_asks, browse_stops;
static int browse_turns; /* after this many passes, twice, the last game listed comes first: 0 never */
static int browse_ends;  /* after this many passes the last game listed is gone: 0 never */
static void net_browse(GdlNetBrowse *b, int refresh)
{
    browse_asks += refresh != 0;
    if (browse_turns && passes > 1 && passes % browse_turns == 0 && passes <= 2 * browse_turns) {
        GdlNetListed last = listed.rooms[listed.n - 1];
        memmove(&listed.rooms[1], &listed.rooms[0], sizeof listed.rooms[0] * (size_t)(listed.n - 1));
        listed.rooms[0] = last;
    }
    if (browse_ends && passes == browse_ends)
        listed.n--;
    *b = listed;
}
static void net_browse_stop(void)
{
    browse_stops++;
}

/* ---- the updater ---- */

static int update_result; /* the download's, 0 fine */
static int feed_down, feed_newer, feed_assets; /* what a look for a newer version finds */
static int update_fetch(const char *url, const char *token, GdlRelease *r, int *newer, char *err, int errsz)
{
    (void)url;
    (void)token;
    memset(r, 0, sizeof *r);
    snprintf(r->version, sizeof r->version, "9.9");
    r->nassets = feed_assets;
#ifdef __linux__
    snprintf(r->assets[0].name, sizeof r->assets[0].name, "%s", GDL_UPDATE_LINUX_ASSET);
    snprintf(r->assets[1].name, sizeof r->assets[1].name, "SHA256SUMS");
#endif
    *newer = feed_newer;
    snprintf(err, (size_t)errsz, "%s", feed_down ? "no answer" : "");
    return feed_down ? -1 : 0;
}
#ifdef __linux__
static int released; /* this build is a release, which looks for a newer one */
static int version_is_release(const char *v)
{
    (void)v;
    return released;
}
static void update_cleanup(const char *dir)
{
    (void)dir;
}
#endif
static int cleanups;
static int no_http, http_there;
static int http_available(void)
{
    return http_there && !no_http;
}
static void http_cleanup(void)
{
    cleanups++;
}
static int update_self_download(const GdlRelease *r, const char *name, const char *self, const char *token,
                                GdlHttpProgress progress, void *user, char *err, int errsz)
{
    (void)r;
    (void)name;
    (void)self;
    (void)token;
    progress(user, 50, 100);
    snprintf(err, (size_t)errsz, "%s", update_result ? "The download was cut off." : "");
    return update_result;
}
#ifdef __linux__
static int update_linux_apply(const GdlRelease *r, const char *dir, const char *token, GdlHttpProgress progress,
                              void *user, char *applied, int appliedsz, char *err, int errsz)
{
    (void)r;
    (void)dir;
    (void)token;
    (void)applied;
    (void)appliedsz;
    progress(user, 50, 100);
    snprintf(err, (size_t)errsz, "%s", update_result ? "The download was cut off." : "");
    return update_result;
}
#endif

/* ---- cross-save, the Saves pages, the crash prompt ---- */

static const char *sync_key = "";
static SavesSync sync_ran; /* what the last sync was asked */
static int sync_runs, sync_result, sync_frees;
static const char *sync_key_now(void)
{
    return sync_key;
}
static int sync_run(SavesSync *r)
{
    sync_ran = *r;
    sync_runs++;
    r->result = sync_result;
    if (sync_result == SAVES_SYNC_FAILED)
        snprintf(r->err, sizeof r->err, "The server didn't answer.");
    return sync_result;
}
static const char *sync_text(const SavesSync *r)
{
    (void)r;
    return "synced";
}
static void sync_free(SavesSync *r)
{
    (void)r;
    sync_frees++;
}
static const char *user_dir_now(void)
{
    return "a test's user folder";
}

static UiSaves *saves_open_page;
static int saves_step;         /* the page the Saves pages show */
static char saves_typed[64];   /* the letters typed into it */
static unsigned saves_buttons; /* every button it got */
static int saves_asked, saves_closed;
static void saves_open(UiSaves *s, const char *user, const GdlSaveIo *io, int item)
{
    (void)user;
    (void)io;
    (void)item;
    s->step = saves_step;
    saves_open_page = s;
}
static void saves_open_ask(UiSaves *s, const char *user, const GdlSaveIo *io, SavesSync *r)
{
    (void)r;
    saves_open(s, user, io, 0);
    saves_asked++;
}
static void saves_close(UiSaves *s)
{
    (void)s;
    saves_closed++;
}
static int saves_input(UiSaves *s, unsigned b)
{
    (void)s;
    saves_buttons |= b;
    return b & UI_SAVES_B_BACK ? UI_SAVES_CLOSE : UI_SAVES_KEEP;
}
static void saves_type(UiSaves *s, int c)
{
    size_t n = strlen(saves_typed);

    (void)s;
    if (n + 2 < sizeof saves_typed) {
        saves_typed[n] = c == '\b' ? '<' : (char)c;
        saves_typed[n + 1] = 0;
    }
}
static void saves_poll(UiSaves *s)
{
    (void)s;
}

static int crashed, crash_seen;
static int crash_pending(const char *dir, char *key, size_t n)
{
    (void)dir;
    snprintf(key, n, "crash-1");
    return crashed;
}
static void crash_was_seen(const char *dir, const char *key)
{
    (void)dir;
    (void)key;
    crashed = 0;
    crash_seen++;
}
const char *gdl_run_dir(void)
{
    return "gdl-test-no-such-folder";
}

/* ---- the game files ---- */

static char disc_used[8][1024]; /* each folder or image the game was given */
static int disc_uses;
static int disc_good;         /* the files in use are the game's */
static const char *disc_picks; /* what an A on the page picks */
static char disc_note[1400], disc_was[1024], disc_refused[128];
static int disc_first_time;
static char disc_moves[256]; /* the page's rows down, by the ms */
static char saved_name[64], saved_value[1024];

const char *gdl_game_disc_base(void)
{
    return "";
}
/* The files a launch option or env.txt names win over the player's pick. */
static const char *disc_env;
const char *gdl_game_disc_env(void)
{
    return disc_env;
}
void gdl_game_disc_use(const char *path)
{
    if (disc_uses < 8)
        snprintf(disc_used[disc_uses++], sizeof disc_used[0], "%s", path);
    disc_good = !strcmp(path, "good.iso");
}
int gdl_game_data_ok(void)
{
    return disc_good;
}
int gdl_disc_check(const char *path)
{
    return strcmp(path, "good.iso") != 0;
}
const char *gdl_disc_check_text(int r)
{
    return r ? "it isn't there any more." : "";
}
const char *gdl_disc_name(const char *path, char *to, size_t n)
{
    snprintf(to, n, "%s", path);
    return to;
}
static void disc_open(UiDisc *s, const char *base, const char *now, const char *note)
{
    (void)base;
    snprintf(disc_was, sizeof disc_was, "%s", now);
    snprintf(disc_note, sizeof disc_note, "%s", note ? note : "");
    disc_first_time = s->quits;
}
static void disc_close(UiDisc *s)
{
    (void)s;
}
static int disc_input(UiDisc *s, unsigned b)
{
    if (b & UI_DISC_B_DOWN) {
        size_t n = strlen(disc_moves);
        snprintf(disc_moves + n, sizeof disc_moves - n, "%s%u", n ? " " : "", (unsigned)clock_ms);
    }
    if (b & UI_DISC_B_BACK)
        return UI_DISC_CLOSE;
    if (!(b & UI_DISC_B_OK))
        return UI_DISC_KEEP;
    snprintf(s->picked, sizeof s->picked, "%s", disc_picks);
    disc_picks = "good.iso"; /* the next pick is the right one */
    return UI_DISC_PICKED;
}
static void disc_refuse(UiDisc *s, const char *why)
{
    (void)s;
    snprintf(disc_refused, sizeof disc_refused, "%s", why);
}
static int save_setting(const char *name, const char *value)
{
    snprintf(saved_name, sizeof saved_name, "%s", name);
    snprintf(saved_value, sizeof saved_value, "%s", value);
    return 0;
}

/* net_title.c's: test_title_restart.c has it. */
static char restarted[32];
void gdl_title_restart(int code, const char *next)
{
    snprintf(restarted, sizeof restarted, "%d %s", code, next ? next : "-");
    leave_run(code);
}
void (*gdl_disc_failed_hook)(void);
void (*gdl_fatal_hook)(int code);
static int was_lost; /* the last run stopped over a disc file */
static char stopped_by[32];
void gdl_title_disc_lost(void)
{
    snprintf(stopped_by, sizeof stopped_by, "disc");
}
void gdl_title_fatal(int code)
{
    snprintf(stopped_by, sizeof stopped_by, "%d", code);
}
int gdl_title_was_lost(void)
{
    int r = was_lost;

    was_lost = 0;
    return r;
}

/* The Controls page (test_controls_help.c) and Restart now
 * (test_game_restart.c) have tests of their own: seen already, and this
 * run can't. */
void (*gdl_gfx_restart_hook)(void);
int gdl_game_restart_can(void)
{
    return 0;
}
void gdl_game_restart(void)
{
}
int gdl_controls_help_due(void)
{
    return 0;
}
void gdl_controls_help_shown(void)
{
}
int gdl_controls_help(int keys, GdlControlsHelp *out, int max)
{
    (void)keys, (void)out, (void)max;
    return 0;
}
void gdl_controls_help_key(int which, char *out, int n)
{
    (void)which;
    snprintf(out, (size_t)n, "%s", "");
}

/* The canvas a tenth the size: its pixels go to the window each picture, and
 * nothing here looks at them, only at how many there are (drawn_sharp). */
#undef UI_NET_W
#undef UI_NET_H
#define UI_NET_W 96.0f
#define UI_NET_H 54.0f

#define SDL_GetTicks64 ticks
#define SDL_Delay no_delay
#define SDL_GetKeyboardState keyboard
#define SDL_GL_GetCurrentWindow window_now
#define SDL_GL_GetDrawableSize window_size
#define SDL_GL_SwapWindow window_swap
#define SDL_OpenURL no_url
#undef SDL_CreateThread
#define SDL_CreateThread start_thread
#define SDL_WaitThread wait_thread
#define exit leave_run
#define atexit keep_at_exit
#define gdl_gl_ready gl_ready
#define gdl_platform_poll poll_pass
#define gdl_pad_local_state pad_and_keys
#define gdl_net_configure net_configure
#define gdl_net_set_online net_set_online
#define gdl_net_start net_start
#define gdl_net_active net_active
#define gdl_net_refused net_refused
#define gdl_net_room_code net_room_code
#define gdl_net_note net_note
#define gdl_net_no_room net_code_unknown
#define gdl_net_close net_close
#define gdl_net_lobby_ready net_lobby_ready
#define gdl_net_lobby_remove net_lobby_remove
#define gdl_net_lobby_set net_lobby_set
#define gdl_net_browse net_browse
#define gdl_net_browse_stop net_browse_stop
#define gdl_http_available http_available
#define gdl_http_cleanup http_cleanup
#define gdl_version_is_release version_is_release
#define gdl_update_fetch update_fetch
#define gdl_update_linux_cleanup update_cleanup
#define gdl_update_self_download update_self_download
#define gdl_update_linux_apply update_linux_apply
#define saves_sync_key sync_key_now
#define saves_sync_run sync_run
#define saves_sync_text sync_text
#define saves_sync_free sync_free
#define gdl_xapi_user_dir user_dir_now
#define ui_saves_open saves_open
#define ui_saves_open_ask saves_open_ask
#define ui_saves_close saves_close
#define ui_saves_input saves_input
#define ui_saves_type saves_type
#define ui_saves_poll saves_poll
#define ui_saves_draw picture_saves
#define ui_disc_open disc_open
#define ui_disc_close disc_close
#define ui_disc_input disc_input
#define ui_disc_refuse disc_refuse
#define ui_disc_draw picture_disc
#define ui_net_draw picture
#define ui_report_draw picture_report
#define gdl_report_crash_pending crash_pending
#define gdl_report_crash_seen crash_was_seen
#define gdl_setting_save save_setting

/* net_screen.c isn't built with these warnings itself. */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wenum-compare"
#pragma GCC diagnostic ignored "-Wunused-function" /* the updater's, where there is none */
#if !defined(__clang__)
#pragma GCC diagnostic ignored "-Wformat-truncation"
#endif
#endif
#include "../net_screen.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#undef exit
#undef atexit

/* ---- running a page ---- */

/* A new player at a new screen; the words are what they do. */
static void begin(const char *name, const char *what_they_do)
{
    SDL_Event ev;

    part = name;
    todo = what_they_do;
    memset(keys, 0, sizeof keys);
    memset(&pad, 0, sizeof pad);
    tapped = held = SDL_SCANCODE_UNKNOWN;
    pad_tapped[0] = 0;
    wait_until = 0;
    SDL_SetModState(KMOD_NONE);
    while (SDL_PollEvent(&ev))
        ;
    typed_in = typed_out = 0;
    typed_now = 0;
    memset(passed_on, 0, sizeof passed_on);
    clock_ms += 10000;
    pass_ms = 40;
    passes = 0;
    draws = 0;
    film[0] = film_last[0] = 0;
    net_log[0] = 0;
    memset(&shown, 0, sizeof shown);
    shown_report = NULL;
    gdl_event_hook = NULL;
    memset(&lobby, 0, sizeof lobby);
    lobby.stage = GDL_NET_WAITING;
    lobby.room.max_players = 4;
    lobby.room_known = 1;
    for (int i = 0; i < 4; i++)
        lobby.ping[i] = lobby.loss[i] = -1;
    session = lobby_ends = 0;
    refused_title = refused_line = NULL;
    refused_times = 0;
    net_fails = NULL;
    net_none = net_no_room = no_room = 0;
    code_note[0] = refusal[0] = 0;
    last_code = "";
    restarted[0] = 0;
    gdl_config.net = 0;
    memset(&g, 0, sizeof g);
}

static int page_answer;
static char page_code[7 + 160];
static void (*page_fn)(void);

/* The page until it returns, or the game leaves: NOT_LEFT or exit's. */
static int run(void (*page)(void))
{
    left = NOT_LEFT;
    page_fn = page;
    page_answer = -1;
    if (setjmp(out) == 0)
        page_fn();
    if (g.px) {
        free(g.px);
        free(g.rgba);
        g.px = g.rgba = NULL;
    }
    return left;
}

static void join_page(void)
{
    screen_open();
    page_answer = code_entry(page_code);
}

/* Join online: what the player does, whether it joins, with which code,
 * and every picture of the six boxes on the way. */
static void join(int line, const char *what_they_do, int joins, const char *code, const char *pictures)
{
    begin(what_they_do, what_they_do);
    page_code[0] = 0;
    CHECK(run(join_page) == NOT_LEFT);
    if (page_answer != joins) {
        fprintf(stderr, "%s:%d: CHECK failed: \"%s\" %s\n", __FILE__, line, what_they_do,
                joins ? "didn't join" : "joined");
        failures++;
    }
    same(line, page_code, joins ? code : "");
    if (pictures)
        same(line, film, pictures);
    CHECK(gdl_event_hook == NULL);
}
#define JOIN(what, joins, code, pictures) join(__LINE__, what, joins, code, pictures)

static void code_typed(void)
{
    /* Each letter once, and Enter joins. */
    JOIN("T 7 Q X 2 M Return", 1, "T7QX2M", "...... T..... T7.... T7Q... T7QX.. T7QX2. T7QX2M");
    /* The pad's own letters: Up, Down, Left, Right, A and B (which would
     * leave), then Y, X, White, Black and the triggers. */
    JOIN("T G F H Z X Return", 1, "TGFHZX", "...... T..... TG.... TGF... TGFH.. TGFHZ. TGFHZX");
    JOIN("V C A S Q E Return", 1, "VCASQE", "...... V..... VC.... VCA... VCAS.. VCASQ. VCASQE");
    /* Two in one pass, up again before it ends (a slow frame). */
    JOIN("T&7 Q&X&2 M Return", 1, "T7QX2M", "...... T7.... T7QX2. T7QX2M");
    /* A key held types one letter however long. */
    JOIN("+T wait:3000 -T 7 Q X 2 M Return", 1, "T7QX2M", "...... T..... T7.... T7Q... T7QX.. T7QX2. T7QX2M");
    /* What isn't in a code: I, L, O, 0, 1 and marks do nothing, so five
     * letters are still five. Enter waits for the sixth. */
    JOIN("I L O 0 1 Space - Tab T 7 Q X 2 O Return Return M Return", 1, "T7QX2M",
         "...... T..... T7.... T7Q... T7QX.. T7QX2. T7QX2M");
    /* A seventh letter goes over the sixth. */
    JOIN("T 7 Q X 2 M K Return", 1, "T7QX2K", "...... T..... T7.... T7Q... T7QX.. T7QX2. T7QX2M T7QX2K");
    JOIN("Keypad_5 Return Escape", 0, "", NULL);
}

static void code_rubbed_out(void)
{
    /* Backspace is also the pad's Back, which leaves: here it rubs out, in
     * an empty box too. */
    JOIN("Backspace T Backspace Backspace Backspace 7 Q X 2 M K Return", 1, "7QX2MK", NULL);
    JOIN("T 7 Q X 2 M Backspace K Return", 1, "T7QX2K",
         "...... T..... T7.... T7Q... T7QX.. T7QX2. T7QX2M T7QX2. T7QX2K");
    JOIN("T 7 Q Backspace Backspace X 2 M K 3 Return", 1, "TX2MK3", NULL);
}

static void code_left(void)
{
    JOIN("T 7 Escape", 0, "", "...... T..... T7....");
    JOIN("pad:B", 0, "", NULL);
    JOIN("pad:Back", 0, "", NULL);
    /* With all six there, Escape still leaves. */
    JOIN("T 7 Q X 2 M Escape", 0, "", NULL);
    /* The window closed: the game ends, and the keys are the pads' again. */
    begin("closed on Join online", "T close");
    CHECK(run(join_page) == 0);
    CHECK(gdl_event_hook == NULL);
}

static void code_with_the_pad(void)
{
    /* Up from an empty box is A, down is 9; right moves on once there is a
     * letter, left goes back; A moves on, and joins from six. */
    JOIN("pad:Right pad:Up pad:Up pad:Right pad:Down pad:A pad:Up pad:Right pad:Up pad:Right pad:Up pad:Right "
         "pad:Up pad:Left pad:Up pad:A pad:A",
         1, "B9AABA", NULL);
    /* The alphabet goes round: 9, up, A; and I, L and O aren't in it. */
    JOIN("pad:Down pad:Up pad:Down pad:B", 0, "", "...... 9..... A..... 9.....");
    JOIN("H pad:Left pad:Up pad:B", 0, "", "...... H..... J.....");
    JOIN("K pad:Left pad:Up pad:B", 0, "", "...... K..... M.....");
    JOIN("N pad:Left pad:Up pad:B", 0, "", "...... N..... P.....");
    /* START joins too, and not from five. */
    JOIN("T 7 Q X 2 pad:Start M pad:Start", 1, "T7QX2M", NULL);
}

static void code_pasted(void)
{
    static const char *const good[] = {
        "K7QX2M", " k7qx2m\r\n", "https://legacy-unbound.duckdns.org/join/K7QX2M\n", "legacy-unbound://join/k7qx2m/",
    };
    static const char *const junk[] = {"hello there", "K7QX2MM", "https://example.com/join/K7QX2M", "K7QX2O"};

    for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) {
        SDL_SetClipboardText(good[i]);
        /* V is a code letter and the pad's Y: neither counts here. */
        JOIN("^V Return", 1, "K7QX2M", "...... K7QX2M");
        CHECK(says("Pasted. Press Enter to join."));
        JOIN("T 7 @V Return", 1, "K7QX2M", "...... T..... T7.... K7QX2M");
    }
    for (size_t i = 0; i < sizeof junk / sizeof junk[0]; i++) {
        SDL_SetClipboardText(junk[i]);
        JOIN("T 7 ^V Q Escape", 0, "", "...... T..... T7.... T7Q...");
        CHECK(says("The clipboard holds no room code or invite link."));
    }
    /* Pasting over a pasted code, then the last letter put right. */
    SDL_SetClipboardText("K7QX2M");
    JOIN("^V Backspace 3 Return", 1, "K7QX23", NULL);
}

static void code_window_keys(void)
{
    /* Alt+Enter is the window's: it goes on to the platform, and doesn't
     * join with the code complete. */
    JOIN("T 7 Q X 2 M !Return wait:200 Escape", 0, "", NULL);
    CHECK(passed_on[SDL_SCANCODE_RETURN] == 1);
    JOIN("T F11 Escape", 0, "", "...... T.....");
    CHECK(passed_on[SDL_SCANCODE_F11] == 1);
    CHECK(passed_on[SDL_SCANCODE_T] == 0);
}

static void code_filled_in(void)
{
    /* The last room's code is there, and Enter held from the menu isn't
     * this page's: only the next press joins. */
    env("GDL_NET_LAST_ROOM", "K7QX2M");
    begin("the last room", "wait:2000 -Return wait:200 Return");
    page_code[0] = 0;
    act("+Return"); /* it went down in the menu, whose events are read */
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    typed_out = typed_in;
    typed_now = 0;
    CHECK(run(join_page) == NOT_LEFT);
    CHECK(page_answer == 1);
    SAME(page_code, "K7QX2M");
    SAME(film, "K7QX2M");
    CHECK(says("The last room's code is filled in."));
    CHECK(passes * 40 > 2000);
    /* Another room's code, typed: that one, not the last one's with a new
     * end. */
    JOIN("T 7 Q X 2 N Return", 1, "T7QX2N", "K7QX2M T..... T7.... T7Q... T7QX.. T7QX2. T7QX2N");
    SAME(code_note, "");
    /* Given up, the last room's is there again, and gives way again. */
    begin("the last room's, given up", "T Backspace Backspace 7 Escape");
    page_code[0] = 0;
    CHECK(run(join_page) == NOT_LEFT);
    CHECK(page_answer == 0);
    SAME(film, "K7QX2M T..... ...... 7.....");
    begin("the last room's, offered again", "T 7 Q X 2 N Return");
    CHECK(run(join_page) == NOT_LEFT);
    SAME(page_code, "T7QX2N");
    SDL_SetClipboardText("T7QX2M");
    JOIN("^V Return", 1, "T7QX2M", "K7QX2M T7QX2M");
    /* One that is wrong at the end, or in the middle, can still be put
     * right. A letter that is in no code changes nothing. */
    JOIN("Backspace N Return", 1, "K7QX2N", "K7QX2M K7QX2. K7QX2N");
    JOIN("Left Left Z Return", 1, "K7QZ2M", "K7QX2M K7QZ2M");
    JOIN("O Return", 1, "K7QX2M", "K7QX2M");
    /* Not one that isn't a code. */
    env("GDL_NET_LAST_ROOM", "K7QX2O");
    JOIN("wait:100 Escape", 0, "", "......");
    env("GDL_NET_LAST_ROOM", "K7QX2");
    JOIN("wait:100 Escape", 0, "", "......");
    env("GDL_NET_LAST_ROOM", NULL);
}

/* ---- the menu ---- */

static void at_the_menu(void)
{
    gdl_start_screen();
}

static void menu_to_a_game(void)
{
    /* Down to Join online, the code, the lobby: a joiner in that room. */
    begin("join online from the menu", "Down Down Down Down Return T G F H Z X Return");
    lobby_ends = 10;
    gdl_net_title_hook = NULL;
    gdl_net_end_hook = NULL;
    gdl_net_desync_hook = NULL;
    CHECK(run(at_the_menu) == NOT_LEFT);
    /* The game that starts says how it ended, then comes back here. */
    CHECK(gdl_net_title_hook == gdl_title_restart && gdl_net_end_hook == end_hook &&
          gdl_net_desync_hook == desync_hook);
    SAME(net_log, "TGFHZX join begin");
    SAME(film, "menu0 menu1 menu2 menu3 menu4 ...... T..... TG.... TGF... TGFH.. TGFHZ. TGFHZX lobby");
    /* Escape from the code: the menu, on the same item, and no game. The
     * Escape itself, held, does nothing there. */
    begin("back from the code", "Up Up Up Up Up Return Backspace +Escape wait:900 -Escape Down Up close");
    CHECK(run(at_the_menu) == 0);
    SAME(net_log, "");
    SAME(film, "menu0 menu8 menu7 menu6 menu5 menu4 TGFHZX TGFHZ. menu4 menu5 menu4");
    /* Play, at the top; Up from there is the last item. */
    begin("play", "Up Down Return");
    CHECK(run(at_the_menu) == NOT_LEFT);
    SAME(net_log, "");
    SAME(film, "menu0 menu8 menu0");
    /* The others: what each asks of the network. */
    begin("host a LAN game", "Down Return");
    lobby_ends = 3;
    CHECK(run(at_the_menu) == NOT_LEFT);
    SAME(net_log, "lan host begin");
    begin("join a LAN game", "Down Down Z");
    lobby_ends = 3;
    CHECK(run(at_the_menu) == NOT_LEFT);
    SAME(net_log, "lan join begin");
    begin("host online", "Down Down Down pad:A");
    lobby_ends = 3;
    CHECK(run(at_the_menu) == NOT_LEFT);
    SAME(net_log, "new-room host begin");
}

static void menu_without_a_server(void)
{
    env("GDL_NET_SERVER", "off");
    begin("online play is off", "Down Down Down Return Down Return Down Return close");
    CHECK(run(at_the_menu) == 0);
    SAME(net_log, "");
    SAME(film, "menu0 menu1 menu2 menu3 menu4 menu5");
    CHECK(says("Needs the online server's address"));
    env("GDL_NET_SERVER", NULL);
}

/* Turned away: the page says why until a press of its own, then the menu;
 * Join online has the code, without the reason again. */
static void menu_turned_away(void)
{
    begin("turned away", "Down Down Down Down Return Backspace Backspace Backspace Backspace Backspace Backspace "
                         "T 7 Q X 2 M +Return wait:800 -Return Return Return wait:100 Escape close");
    refused_title = "The game is full";
    refused_line = "It takes up to 2 players.";
    refused_times = 1;
    CHECK(run(at_the_menu) == 0);
    SAME(net_log, "T7QX2M join");
    CHECK(strstr(film, "T7QX2M lobby refused menu4 T7QX2M menu4") != NULL);
    CHECK(shown.note == NULL);
    CHECK(gdl_net_lobby_hook == NULL);
    /* Straight into a lobby ([net] mode, an invite link): the same page
     * first, then the menu, not a game alone. */
    begin("an invite turned away", "wait:300 pad:A Down close");
    gdl_config.net = 2;
    refused_title = "That room is closed";
    refused_line = "Ask the host.";
    refused_times = 1;
    CHECK(run(at_the_menu) == 0);
    SAME(film, "lobby refused menu0 menu1");
    CHECK(gdl_config.net == 0);
}

/* No room has the code (a letter wrong, or an old one): the code page again,
 * which says so, and the letter can be put right there. */
static void menu_wrong_code(void)
{
    begin("a wrong code", "Down Down Down Down Return Backspace Backspace Backspace Backspace Backspace Backspace "
                          "T 7 Q X 2 M +Return wait:800 -Return wait:100 N Return");
    net_no_room = 1;
    lobby_ends = 3;
    CHECK(run(at_the_menu) == NOT_LEFT);
    CHECK(strstr(film, "T7QX2M lobby T7QX2M T7QX2N lobby") != NULL);
    SAME(net_log, "T7QX2M join T7QX2N join begin");
    begin("a wrong code, given up", "Down Down Down Down Return Return wait:200 Escape wait:100 close");
    net_no_room = 1;
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0 menu1 menu2 menu3 menu4 T7QX2N lobby T7QX2N menu4");
    SAME(code_note, "No room has that code. Check it with the host.");
    /* An invite link to a room that is gone. */
    env("GDL_NET", "join-online");
    env("GDL_NET_ROOM", "K7QX2M");
    begin("an old invite", "wait:300 Escape wait:100 close");
    gdl_config.net = 2;
    net_no_room = 1;
    CHECK(run(at_the_menu) == 0);
    SAME(film, "lobby K7QX2M menu4");
    SAME(code_note, "No room has that code. Check it with the host.");
    env("GDL_NET", NULL);
    env("GDL_NET_ROOM", NULL);
    /* Leaving the lobby is no failure: the menu. Nor does a LAN game, which
     * has no code, ask for one. */
    begin("the lobby left", "Down Down Down Down Return Return wait:200 Escape wait:100 close");
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0 menu1 menu2 menu3 menu4 K7QX2M lobby menu4");
    begin("a LAN game that fails", "Down Down Return wait:100 pad:A wait:100 close");
    net_fails = "the host stopped answering";
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0 menu1 menu2 lobby refused menu2");
    SAME(refusal, "The game couldn't start: the host stopped answering");
}

static void add_room(const char *code, int players, int max_players, int in_game, int locked);

/* No network, or no server: hosting and a game found say why on a page of
 * their own, Join online on the code page. */
static void menu_no_network(void)
{
    begin("hosting, no server", "Down Down Down Return wait:200 pad:B wait:100 close");
    net_fails = "the server doesn't answer";
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0 menu1 menu2 menu3 lobby refused menu3");
    SAME(refusal, "The game couldn't start: the server doesn't answer");
    begin("hosting, no network", "Down Down Down +Return wait:700 -Return wait:200 pad:B wait:100 close");
    net_fails = "the server can't be found";
    net_none = 1;
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0 menu1 menu2 menu3 refused menu3");
    SAME(refusal, "The game couldn't start: the server can't be found");
    begin("joining, no network", "Down Down Down Down Return Return wait:200 Escape wait:100 close");
    net_fails = "the server can't be found";
    net_none = 1;
    CHECK(run(at_the_menu) == 0);
    SAME(code_note, "the server can't be found");
    CHECK(refusal[0] == 0);
    memset(&listed, 0, sizeof listed);
    add_room("AAAAAA", 1, 4, 0, 0);
    begin("a game found, gone by then", "Down Down Down Down Down Return wait:100 Return wait:200 pad:A wait:100 close");
    net_no_room = 1;
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0 menu1 menu2 menu3 menu4 menu5 find0 lobby refused menu5");
    SAME(refusal, "That room isn't open: Its host may have closed it.");
    /* Left by the player: no page. */
    begin("hosting, left", "Down Down Down Return wait:200 Escape wait:100 close");
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0 menu1 menu2 menu3 lobby menu3");
}

/* [net] start_screen = 0: straight to the game, or into the lobby; still a
 * player, who is asked for game files when there are none and told why a
 * host turned them away. */
static void menu_left_out(void)
{
    env("GDL_START_SCREEN", "0");
    begin("no start screen", "");
    CHECK(run(at_the_menu) == NOT_LEFT);
    SAME(film, "");
    CHECK(gdl_net_title_hook == gdl_title_restart);
    begin("no start screen, turned away", "wait:300 pad:A");
    gdl_config.net = 2;
    refused_title = "That room is closed";
    refused_line = "Ask the host.";
    refused_times = 1;
    CHECK(run(at_the_menu) == 5);
    SAME(film, "refused");
    CHECK(says("Ask the host."));
    gdl_config.net = 0;
    refused_title = refused_line = NULL;
    begin("no start screen, no files", "wait:100 pad:B");
    env("GDL_DISC_IMAGE", NULL);
    CHECK(run(at_the_menu) == 0);
    SAME(film, "disc");
    env("GDL_DISC_IMAGE", "good.iso");
    env("GDL_START_SCREEN", NULL);
}

/* The last run crashed: the report comes up by itself, once. */
static void menu_after_a_crash(void)
{
    crashed = 1;
    crash_seen = 0;
    begin("after a crash", "wait:200 Escape wait:200 close");
    CHECK(run(at_the_menu) == 0);
    SAME(film, "report0 menu0");
    CHECK(crash_seen == 1);
    begin("the start after that", "wait:200 close");
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0");
    crashed = 1;
    env("GDL_REPORT_PROMPT", "0");
    begin("not asked for", "wait:200 close");
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0");
    env("GDL_REPORT_PROMPT", NULL);
    crashed = 0;
}

/* ---- the lobby ---- */

/* One pass of the lobby: what the player does this time. */
static int lobby_pass(const char *word)
{
    if (word)
        todo = word;
    poll_pass();
    return lobby_hook(&lobby);
}

/* A press and its letting go; what the lobby answered to the press. */
static int lobby_press(const char *word)
{
    int r = lobby_pass(word);

    CHECK(lobby_pass("") == GDL_NET_KEEP);
    return r;
}

static void lobby_open(const char *name, int mode, int online, unsigned in_mask)
{
    begin(name, "");
    screen_open();
    g.held = ~0u;
    lobby.mode = mode;
    lobby.online = online;
    lobby.in_mask = in_mask;
    lobby.players = 0;
    for (int i = 0; i < 4; i++)
        lobby.players += (int)(in_mask >> i) & 1;
    if (online)
        snprintf(lobby.code, sizeof lobby.code, "K7QX2M");
    if (online)
        snprintf(lobby.where, sizeof lobby.where, "K7QX2M");
    lobby_pass("");
}

static void lobby_close(void)
{
    free(g.px);
    free(g.rgba);
    g.px = g.rgba = NULL;
}

/* The host's settings: every row round its own choices, never outside. */
static void lobby_settings(void)
{
    int most[4], n = 0;

    lobby_open("room settings", 1, 1, 0x3);
    CHECK(!shown.settings_open);
    lobby_press("pad:X");
    CHECK(shown.settings_open && says("Room settings") && says("Friends with the room code"));
    room_sets = 0;
    lobby_press("pad:Right"); /* who can join: the first row */
    CHECK(lobby.room.listed == 1 && says("Anyone: listed in Find a game"));
    lobby_press("pad:Down"); /* players, 4: right goes to 2, 3 and 4 */
    for (int i = 0; i < 4; i++) {
        lobby_press("pad:Right");
        most[n++] = lobby.room.max_players;
    }
    CHECK(most[0] == 2 && most[1] == 3 && most[2] == 4 && most[3] == 2);
    lobby_press("pad:Left");
    CHECK(lobby.room.max_players == 4);
    lobby_press("pad:Left");
    CHECK(lobby.room.max_players == 3 && says("Up to 3, you included"));
    lobby_press("pad:Down"); /* new players */
    lobby_press("pad:Right");
    CHECK(lobby.room.locked == 1 && says("Closed (players who left can come back)"));
    lobby_press("pad:Left");
    CHECK(lobby.room.locked == 0);
    lobby_press("pad:Down"); /* difficulty: easy, back round to hard, on to easy */
    lobby_press("pad:Left");
    CHECK(lobby.room.difficulty == 2 && says("Hard"));
    lobby_press("pad:Right");
    CHECK(lobby.room.difficulty == 0);
    lobby_press("pad:Right");
    CHECK(lobby.room.difficulty == 1);
    lobby_press("pad:Down"); /* shots */
    lobby_press("pad:Right");
    CHECK(lobby.room.mp_mode == 1 && says("Stun other players"));
    lobby_press("pad:Left");
    lobby_press("pad:Left");
    CHECK(lobby.room.mp_mode == 2 && says("Hurt other players"));
    CHECK(lobby.room.difficulty == 1 && lobby.room.max_players == 3 && lobby.room.listed == 1);
    /* The rows go round, and B closes the panel without leaving. */
    lobby_press("pad:Down"); /* the name: a listed room's */
    CHECK(shown.settings_row == UI_NET_ROW_NAME);
    room_sets = 0;
    lobby_press("pad:A");
    CHECK(room_sets == 1);
    lobby_press("pad:Down");
    lobby_press("pad:Down");
    CHECK(shown.settings_row == UI_NET_ROW_DETAILS);
    lobby_press("pad:Right");
    CHECK(shown.details == 1);
    lobby_press("pad:Down");
    CHECK(shown.settings_row == UI_NET_ROW_WHO);
    lobby_press("pad:Up");
    CHECK(shown.settings_row == UI_NET_ROW_DETAILS);
    CHECK(lobby_press("pad:B") == GDL_NET_KEEP);
    CHECK(!shown.settings_open);
    /* A changes nothing but the name, and doesn't start the game from the
     * panel; START does. */
    room_sets = 0;
    lobby_press("pad:X");
    CHECK(shown.settings_open);
    CHECK(lobby_press("pad:A") == GDL_NET_KEEP && room_sets == 0);
    CHECK(lobby_press("pad:Start") == GDL_NET_BEGIN);
    /* The panel goes away as the game starts. */
    lobby.stage = GDL_NET_STARTING;
    lobby_pass("");
    CHECK(!shown.settings_open);
    lobby_close();
    /* On a LAN nothing about the online list. */
    lobby_open("room settings on a LAN", 1, 0, 0x1);
    lobby_press("pad:X");
    CHECK(shown.settings_row == UI_NET_ROW_PLAYERS && !says("Who can join") && !says("Room name"));
    lobby_close();
}

/* Removing a player: only one that is in, never the host, asked first. */
static void lobby_remove(void)
{
    lobby_open("remove a player", 1, 0, 0x1);
    CHECK(shown.sel_player < 1);
    lobby_press("pad:Y"); /* nobody in: nothing to ask */
    CHECK(shown.kick_confirm == 0);
    lobby.in_mask = 0xB; /* players 2 and 4 */
    lobby.players = 3;
    lobby_pass("");
    CHECK(shown.sel_player == 1 || shown.sel_player == 3);
    for (int i = 0; i < 6; i++) { /* right and right again: 2, 4, 2, 4 */
        int was = shown.sel_player;
        lobby_press(i < 4 ? "pad:Right" : "pad:Left");
        CHECK(shown.sel_player == 4 - was);
    }
    while (shown.sel_player != 3 && passes < 2000)
        lobby_press("pad:Right");
    lobby_press("pad:Y");
    CHECK(shown.kick_confirm == 4 && says("Remove player 4?"));
    /* START doesn't begin the game while it asks; B keeps the player, and
     * doesn't leave the lobby. */
    CHECK(lobby_press("pad:Start") == GDL_NET_KEEP);
    CHECK(shown.kick_confirm == 4);
    CHECK(lobby_press("pad:B") == GDL_NET_KEEP);
    CHECK(shown.kick_confirm == 0);
    SAME(net_log, "");
    /* A removes that one, and doesn't begin the game. */
    lobby_press("pad:Y");
    CHECK(lobby_press("pad:A") == GDL_NET_KEEP);
    SAME(net_log, "remove3");
    CHECK(shown.kick_confirm == 0 && shown.sel_player == 1);
    /* They leave while it asks: the question goes too, and A isn't an
     * answer to it any more. */
    lobby.in_mask = 0x5; /* only player 3 */
    lobby_pass("");
    CHECK(shown.sel_player == 2);
    lobby_press("pad:Y");
    CHECK(shown.kick_confirm == 3);
    lobby.in_mask = 0x1;
    lobby_pass("");
    CHECK(shown.kick_confirm == 0 && shown.sel_player < 1);
    SAME(net_log, "remove3");
    lobby_close();
}

static void lobby_starts(void)
{
    /* The host: START or A begins, B leaves. */
    lobby_open("the host begins", 1, 1, 0x3);
    CHECK(lobby_press("pad:Start") == GDL_NET_BEGIN);
    CHECK(lobby_press("pad:A") == GDL_NET_BEGIN);
    CHECK(lobby_press("Return") == GDL_NET_BEGIN);
    CHECK(lobby_press("pad:B") == GDL_NET_CANCEL);
    lobby.players = 2;
    lobby_pass("");
    CHECK(says("Waiting for everyone to be ready."));
    lobby.all_ready = 1;
    lobby_pass("wait:80");
    CHECK(says("Everyone is ready: press START (Enter) to begin."));
    lobby_close();
    /* A joiner: A says ready and takes it back, START does neither. */
    lobby_open("a joiner's ready", 2, 1, 0x3);
    lobby.you = 2;
    CHECK(lobby_press("pad:A") == GDL_NET_KEEP);
    SAME(net_log, "ready");
    CHECK(says("You're ready. Waiting for the host to start."));
    CHECK(lobby_press("pad:Start") == GDL_NET_KEEP);
    SAME(net_log, "ready");
    CHECK(lobby_press("pad:A") == GDL_NET_KEEP);
    SAME(net_log, "ready not-ready");
    /* X shows the details, not the host's settings; Y removes nobody. */
    lobby_press("pad:X");
    CHECK(shown.details == 1 && !shown.settings_open);
    lobby_press("pad:Y");
    CHECK(shown.kick_confirm == 0);
    CHECK(lobby_press("pad:B") == GDL_NET_CANCEL);
    lobby_close();
    /* The A that chose Join a LAN game, still down: not a ready. */
    begin("A held into the lobby", "Down Down pad:+A wait:600 pad:-A wait:100 pad:A");
    lobby_ends = 30;
    CHECK(run(at_the_menu) == NOT_LEFT);
    SAME(net_log, "lan join ready begin");
}

/* Ctrl+C: what goes on the clipboard, and what the lobby says. */
static void lobby_copies(void)
{
    char *t;

    SDL_SetClipboardText("before");
    lobby_open("the invite link", 1, 1, 0x1);
    CHECK(says("Ctrl+C copies an invite link"));
    lobby_press("^C");
    t = SDL_GetClipboardText();
    SAME(t, "https://legacy-unbound.duckdns.org/join/K7QX2M");
    SDL_free(t);
    CHECK(shown.toast && !strcmp(shown.toast, "Invite link copied"));
    CHECK(!shown.settings_open); /* C alone is X, the room settings */
    /* With the settings open it copies as well, and they stay. */
    lobby_press("C");
    CHECK(shown.settings_open);
    SDL_SetClipboardText("before");
    lobby_press("^C");
    CHECK(shown.settings_open);
    t = SDL_GetClipboardText();
    SAME(t, "https://legacy-unbound.duckdns.org/join/K7QX2M");
    SDL_free(t);
    /* Who can join is the row picked. F is the pad's Left, but not with Cmd,
     * as in the Mac's Cmd+Ctrl+F: the room isn't made public by it. */
    lobby_press("@F");
    CHECK(shown.settings_open && !lobby.room.listed);
    lobby_press("F");
    CHECK(lobby.room.listed);
    /* The friend's Join online takes just that. */
    lobby_close();
    JOIN("^V Return", 1, "K7QX2M", "...... K7QX2M");

    /* Another server: the code alone, as the link's page means the build's
     * own server. The note goes after two seconds. */
    env("GDL_NET_SERVER", "relay.example:47475");
    lobby_open("the room code", 1, 1, 0x1);
    CHECK(says("Ctrl+C copies the code"));
    lobby_press("@C");
    CHECK(!shown.settings_open);
    t = SDL_GetClipboardText();
    SAME(t, "K7QX2M");
    SDL_free(t);
    CHECK(says("Room code copied"));
    lobby_pass("wait:1800");
    while (clock_ms < wait_until)
        lobby_pass(NULL);
    CHECK(shown.toast != NULL);
    for (int i = 0; i < 8; i++)
        lobby_pass("");
    CHECK(shown.toast == NULL && !says("Room code copied"));
    /* Still held, it copies no more: what else is copied meanwhile stays. */
    lobby_pass("+Left_Ctrl");
    lobby_pass("+C");
    CHECK(shown.toast != NULL);
    SDL_SetClipboardText("another program's");
    for (int i = 0; i < 60; i++)
        lobby_pass("");
    CHECK(shown.toast == NULL);
    t = SDL_GetClipboardText();
    SAME(t, "another program's");
    SDL_free(t);
    lobby_pass("-C");
    lobby_pass("-Left_Ctrl");
    lobby_close();
    env("GDL_NET_SERVER", NULL);

    /* C alone, a joiner, a LAN game: the clipboard is left alone. */
    SDL_SetClipboardText("before");
    lobby_open("C alone", 1, 1, 0x1);
    lobby_press("C");
    lobby_close();
    lobby_open("a joiner's copy", 2, 1, 0x3);
    lobby_press("^C");
    CHECK(shown.toast == NULL);
    lobby_close();
    lobby_open("a LAN host's copy", 1, 0, 0x1);
    lobby.code[0] = 0;
    lobby_press("^C");
    lobby_close();
    t = SDL_GetClipboardText();
    SAME(t, "before");
    SDL_free(t);
}

/* ---- the pages that wait for a press ---- */

static void ended_page(void)
{
    end_hook("The host ended the game", "Thanks for playing.");
}
static void desync_page(void)
{
    desync_hook(1200, "desync-1200-join.txt");
}
static void refusal_page(void)
{
    screen_open();
    refused_title = "The game is full";
    refused_line = "It takes up to 2 players.";
    page_answer = refused_page(1, NULL);
}

static void pages_that_wait(void)
{
    static void (*const page[3])(void) = {ended_page, refusal_page, desync_page};
    static const char *const title[3] = {"The host ended the game", "The game is full", "The two games came apart"};
    static const char *const name[3] = {"the session's end", "a refusal", "a desync"};

    for (int i = 0; i < 3; i++) {
        /* START is down as the page comes up (the player was in the game):
         * it stays until they press something after. */
        begin(name[i], "wait:3000 pad:-Start wait:200 pad:A");
        pad_button("Start", 1);
        CHECK(run(page[i]) == NOT_LEFT);
        CHECK(passes * 40 > 3200);
        CHECK(says(title[i]));
        /* B and START leave it as well; up and down don't. */
        begin(name[i], "pad:Up pad:Down pad:X wait:1000 pad:B");
        CHECK(run(page[i]) == NOT_LEFT);
        CHECK(passes * 40 > 1000);
        begin(name[i], "pad:Start");
        CHECK(run(page[i]) == NOT_LEFT);
        /* The window closed ends it too. */
        begin(name[i], "close");
        CHECK(run(page[i]) == NOT_LEFT);
    }
    /* Nobody there: GDL_NET_PAGE_SECS goes on after that long, no sooner. */
    for (int i = 0; i < 2; i++) {
        env("GDL_NET_PAGE_SECS", "7");
        begin(name[i], "");
        CHECK(run(page[i]) == NOT_LEFT);
        CHECK(passes * 40 >= 7000 && passes * 40 <= 7200);
        env("GDL_NET_PAGE_SECS", NULL);
        /* Unset, it waits: still there two minutes on. */
        begin(name[i], "wait:119000 pad:A");
        CHECK(run(page[i]) == NOT_LEFT);
        CHECK(passes * 40 >= 119000);
    }
    /* Online or LAN, as the game was. */
    begin("an online game's end", "pad:A");
    last_code = "K7QX2M";
    run(ended_page);
    CHECK(says("ONLINE GAME") && says("Thanks for playing."));
    begin("a LAN game's end", "pad:A");
    run(ended_page);
    CHECK(says("LAN GAME") && !says("ONLINE GAME"));
}

/* ---- find a game ---- */

static void add_room(const char *code, int players, int max_players, int in_game, int locked)
{
    GdlNetListed *l = &listed.rooms[listed.n++];

    memset(l, 0, sizeof *l);
    snprintf(l->code, sizeof l->code, "%s", code);
    l->players = players;
    l->max_players = max_players;
    l->in_game = in_game;
    l->locked = locked;
    listed.state = GDL_NET_BROWSE_LISTED;
    listed.total = listed.n;
}

static void finding(void)
{
    screen_open();
    page_answer = find_page(page_code);
}

static int find(const char *name, const char *what_they_do)
{
    begin(name, what_they_do);
    page_code[0] = 0;
    browse_stops = browse_asks = 0;
    CHECK(run(finding) == NOT_LEFT);
    CHECK(browse_stops >= 1); /* it doesn't go on asking behind the lobby */
    return page_answer;
}

static void find_a_game(void)
{
    memset(&listed, 0, sizeof listed);
    add_room("AAAAAA", 1, 4, 0, 0);
    add_room("BBBBBB", 2, 2, 0, 0); /* full */
    add_room("CCCCCC", 1, 4, 1, 0); /* playing */
    add_room("DDDDDD", 1, 4, 0, 1); /* closed */
    add_room("EEEEEE", 3, 4, 0, 0);
    CHECK(find("the one picked", "Down Down Down Down Return") == 1);
    SAME(page_code, "EEEEEE");
    SAME(film, "find0 find1 find2 find3 find4");
    /* Up and down stop at the ends. */
    CHECK(find("past the ends", "Up Down Down Down Down Down Down Up Down Return") == 1);
    SAME(page_code, "EEEEEE");
    SAME(film, "find0 find1 find2 find3 find4 find3 find4");
    /* One that can't be joined says why for a while, and joins nothing. */
    CHECK(find("a full one", "Down pad:A wait:2300 pad:B") == 0);
    SAME(page_code, "");
    CHECK(says("That game is full."));
    CHECK(find("a full one, later", "Down pad:A wait:2700 pad:B") == 0);
    CHECK(!says("That game is full."));
    CHECK(find("one in a game", "Down Down pad:A pad:B") == 0);
    CHECK(says("That game has started"));
    CHECK(find("a closed one", "Down Down Down pad:A pad:B") == 0);
    CHECK(says("That game is closed to new players."));
    /* Y: the first open one. X asks again. */
    listed.rooms[0].locked = 1;
    CHECK(find("quick join", "pad:X pad:Y") == 1);
    SAME(page_code, "EEEEEE");
    CHECK(browse_asks == 1);
    listed.rooms[4].players = 4;
    CHECK(find("quick join, none open", "pad:Y wait:200 pad:B") == 0);
    CHECK(says("No open game right now."));
    /* The A that opened the page isn't a pick. */
    listed.rooms[0].locked = 0;
    begin("A held into Find a game", "wait:500 pad:-A wait:100 pad:B");
    pad_button("A", 1);
    page_code[0] = 0;
    CHECK(run(finding) == NOT_LEFT);
    CHECK(page_answer == 0);
    /* No list: X tries again, A has nothing to join. */
    memset(&listed, 0, sizeof listed);
    listed.state = GDL_NET_BROWSE_FAILED;
    snprintf(listed.note, sizeof listed.note, "The server didn't answer.");
    CHECK(find("no answer", "pad:A pad:Y pad:X wait:100 pad:B") == 0);
    CHECK(says("The server didn't answer.") && browse_stops == 2);
}

/* The list comes in a new order each few seconds: the pick stays on its
 * room, so A joins the one the player was looking at. */
static void find_reorders(void)
{
    memset(&listed, 0, sizeof listed);
    add_room("AAAAAA", 1, 4, 0, 0);
    add_room("BBBBBB", 1, 4, 0, 0);
    add_room("CCCCCC", 1, 4, 0, 0);
    begin("the list reorders", "Down wait:400 pad:A");
    page_code[0] = 0;
    browse_turns = 6;
    CHECK(run(finding) == NOT_LEFT);
    SAME(page_code, "BBBBBB");
    SAME(film, "find0 find1 find2 find0");
    browse_turns = 0;
    /* The game picked is gone: the last one left is, or none. */
    browse_ends = 8;
    add_room("DDDDDD", 1, 4, 0, 0);
    CHECK(find("the pick is gone", "Down Down Down wait:400 pad:A") == 1);
    CHECK(listed.n == 3);
    SAME(page_code, listed.rooms[2].code);
    SAME(film, "find0 find1 find2 find3 find2");
    listed.n = 1;
    CHECK(find("the only one is gone", "wait:400 pad:A pad:Down pad:A wait:100 pad:B") == 0);
    CHECK(listed.n == 0);
    SAME(page_code, "");
    browse_ends = 0;
}

/* ---- the report's page ---- */

static void reporting(void)
{
    screen_open();
    report_page(0);
}

static void report_typed(void)
{
    /* The keys are the box's alone: Z, X and C (the pad's A, B and X) and
     * Backspace (its Back) type. Shift isn't pressed here, so lower case.
     * Enter goes on to what will be sent; Escape there goes back. */
    begin("a report typed", "Z X Space C T Backspace wait:80 Return wait:80 Escape wait:80 Escape Escape");
    CHECK(run(reporting) == NOT_LEFT);
    SAME(report_state.text, "zx c");
    SAME(film, "report1 report2 report1");
    CHECK(gdl_event_hook == NULL && g.report == NULL);
    CHECK(!SDL_IsTextInputActive());
    /* Escape ends the typing first and keeps the words; a key types on. */
    begin("a report kept", "Z Escape wait:200 X C Escape wait:200 Escape");
    CHECK(run(reporting) == NOT_LEFT);
    SAME(report_state.text, "zc");
    /* Shift+Enter is a new line; Enter alone goes on. */
    begin("a report of two lines", "Z $Return X wait:80 Return wait:80 Escape wait:80 Escape Escape");
    CHECK(run(reporting) == NOT_LEFT);
    SAME(report_state.text, "z\nx");
    SAME(film, "report1 report2 report1");
    /* The X that opened the page types nothing when it is the pad's. */
    begin("a report with a pad", "wait:400 pad:-X wait:100 Z close");
    pad_button("X", 1);
    CHECK(run(reporting) == 0);
    SAME(report_state.text, "z");
    SDL_StopTextInput();
}

/* ---- the Saves pages: typing a code ---- */

static void saving(void)
{
    screen_open();
    saves_page(NULL);
}

static void saves_code_typed(void)
{
    saves_step = UI_SAVES_ENTRY;
    saves_typed[0] = 0;
    saves_buttons = 0;
    /* Z and X are the pad's A and B: on the entry page they type, and 0
     * and 1 are typed too (the page reads 0 as O's). */
    begin("a code for the saves", "Z X 0 1 T Backspace wait:100 pad:B");
    CHECK(run(saving) == NOT_LEFT);
    SAME(saves_typed, "ZX01T<");
    CHECK(saves_buttons == UI_SAVES_B_BACK);
    /* Ctrl+V isn't a V. */
    saves_typed[0] = 0;
    begin("Ctrl in a code", "^V 7 pad:B");
    CHECK(run(saving) == NOT_LEFT);
    SAME(saves_typed, "7");
    /* Elsewhere the same keys are the game's buttons, as in the menu. */
    saves_step = UI_SAVES_MENU;
    saves_typed[0] = 0;
    saves_buttons = 0;
    begin("the Saves menu", "Z X");
    CHECK(run(saving) == NOT_LEFT);
    SAME(saves_typed, "");
    CHECK(saves_buttons == (UI_SAVES_B_OK | UI_SAVES_B_BACK));
    CHECK(g.saves == NULL);
}

/* ---- the game files ---- */

static void disc_changing(void)
{
    screen_open();
    disc_change();
}
static void disc_starting(void)
{
    screen_open();
    disc_first();
}

static void disc_new(const char *name, const char *what_they_do, const char *in_use, const char *picks)
{
    begin(name, what_they_do);
    env("GDL_DISC_IMAGE", in_use);
    env("GDL_DISC_DIR", NULL);
    disc_uses = 0;
    disc_picks = picks;
    disc_refused[0] = disc_note[0] = disc_moves[0] = saved_name[0] = saved_value[0] = 0;
    disc_first_time = -1;
}

static void game_files(void)
{
    /* A pick the game takes is used at once and kept for the next start. */
    disc_new("a new disc", "wait:100 pad:A", "old.iso", "good.iso");
    CHECK(run(disc_changing) == NOT_LEFT);
    SAME(disc_was, "old.iso");
    CHECK(disc_uses == 1 && !strcmp(disc_used[0], "good.iso"));
    SAME(saved_name, "GDL_DISC_PATH");
    SAME(saved_value, "good.iso");
    /* One it doesn't: said so, the old files stay in use, nothing saved. */
    disc_new("a changed disc", "wait:100 pad:A wait:100 pad:B", "old.iso", "bad.iso");
    CHECK(run(disc_changing) == NOT_LEFT);
    CHECK(disc_uses == 2 && !strcmp(disc_used[0], "bad.iso") && !strcmp(disc_used[1], "old.iso"));
    CHECK(strstr(disc_refused, "isn't the US Xbox release's") != NULL);
    SAME(saved_name, "");
    /* Down held: a row, then after 0.4 s a row every 70 ms; let go, none. */
    disc_new("down held", "wait:200 pad:+Down wait:600 pad:-Down wait:600 pad:B", "old.iso", "good.iso");
    pass_ms = 10;
    CHECK(run(disc_changing) == NOT_LEFT);
    {
        int rows = 1;
        for (const char *p = disc_moves; *p; p++)
            rows += *p == ' ';
        CHECK(rows == 4); /* at 0, 400, 470 and 540 ms */
    }
    /* At the start, with files the game takes: no page at all. */
    disc_new("files there", "", "good.iso", "good.iso");
    disc_good = 1;
    CHECK(run(disc_starting) == NOT_LEFT);
    CHECK(disc_first_time == -1 && passes == 0);
    /* The last run stopped over one of them: it says so, once, and backing
     * out goes on with them. */
    was_lost = 1;
    disc_new("a file was lost", "wait:100 pad:B", "good.iso", "good.iso");
    disc_good = 1;
    CHECK(run(disc_starting) == NOT_LEFT);
    CHECK(disc_first_time == 0 && !was_lost);
    CHECK(strstr(disc_note, "one of its files couldn't be read") != NULL);
    /* In the game: only its own thread goes back to the start screen. */
    game_thread = SDL_ThreadID();
    disc_lost();
    SAME(stopped_by, "disc");
    game_fatal(71);
    SAME(stopped_by, "71");
    stopped_by[0] = 0;
    game_thread++;
    disc_lost();
    game_fatal(71);
    SAME(stopped_by, "");
    /* None: the page, and backing out closes the game. */
    disc_new("no files", "wait:100 pad:B", NULL, "good.iso");
    disc_good = 0;
    CHECK(run(disc_starting) == 0);
    CHECK(disc_first_time == 1);
    SAME(disc_was, "");
    SAME(disc_note, "");
    /* The ones picked before are gone: it says which. */
    disc_new("files gone", "wait:100 pad:A", NULL, "good.iso");
    env("GDL_DISC_PATH", "moved.iso");
    CHECK(run(disc_starting) == NOT_LEFT);
    SAME(disc_note, "moved.iso: it isn't there any more.");
    SAME(saved_value, "good.iso");
    env("GDL_DISC_PATH", NULL);
    /* The folder's or the image's, whichever is in use. */
    env("GDL_DISC_DIR", "a folder");
    SAME(disc_now(), "a folder");
    env("GDL_DISC_IMAGE", "an.iso");
    SAME(disc_now(), "an.iso");
    env("GDL_DISC_IMAGE", NULL);
    env("GDL_DISC_DIR", NULL);
}

/* ---- updates ---- */

static void updating(void)
{
    screen_open();
    upd_page(0);
}

static void updates(void)
{
    static char notes[2048];
    float most;

    memset(&upd, 0, sizeof upd);
    snprintf(upd.rel.version, sizeof upd.rel.version, "9.9");
    /* The Y that opened the page (V on a keyboard) answers nothing, and B
     * goes back with nothing downloaded and the offer still there. */
    begin("an update turned down", "wait:300 pad:-Y wait:100 pad:B");
    pad_button("Y", 1);
    upd.state = UPD_AVAILABLE;
    CHECK(run(updating) == NOT_LEFT);
    CHECK(upd.state == UPD_AVAILABLE && thread_fn == NULL);
    SAME(film, "update0");
    CHECK(g.s.page == UI_NET_MENU);
    /* B can't leave a download half way; a failed one says why, and B then
     * leaves with the offer still in the menu. */
    begin("an update that fails", "pad:A wait:100 pad:B wait:100 thread wait:100 pad:B");
    update_result = -1;
    CHECK(run(updating) == NOT_LEFT);
    SAME(film, "update0 update1 update2");
    CHECK(says("The update didn't finish") && says("The download was cut off."));
    CHECK(upd.state == UPD_AVAILABLE);
#ifdef __linux__
    /* The new files are in place: this run can only end. */
    begin("an update", "Return wait:100 thread wait:100 Return");
    update_result = 0;
    CHECK(run(updating) == 0);
    SAME(film, "update0 update1 update3");
    CHECK(says("Updated to v9.9"));
#endif
    /* The release's notes: a line a press, on while it is held, to the end
     * and back to the top and no further. */
    for (int i = 0; i < 40; i++)
        snprintf(notes + strlen(notes), sizeof notes - strlen(notes), "- A change in this version, number %d\n", i);
    snprintf(upd.rel.notes, sizeof upd.rel.notes, "%s", notes);
    upd.state = UPD_AVAILABLE;
    begin("the notes", "Down wait:100 pad:B");
    CHECK(run(updating) == NOT_LEFT);
    most = ui_net_update_scroll_max(&g.c, &shown);
    CHECK(most > 400);
    CHECK(shown.update_scroll >= 22 && shown.update_scroll < 60);
    begin("the notes, held", "+Down wait:9000 -Down wait:100 pad:B");
    CHECK(run(updating) == NOT_LEFT);
    CHECK(shown.update_scroll == most);
    begin("the notes, back up", "Down +Up wait:3000 -Up wait:100 pad:B");
    CHECK(run(updating) == NOT_LEFT);
    CHECK(shown.update_scroll == 0);
}

#ifdef __linux__
/* The menu while a release looks for a newer one, on a thread: nothing is
 * offered until it is found, and Y opens nothing. */
static void newer_looked_for(const char *name, int offers)
{
    begin(name, "V wait:200 thread wait:200 V wait:200 pad:B wait:100 close");
    memset(&upd, 0, sizeof upd);
    CHECK(run(at_the_menu) == 0);
    SAME(film, offers ? "menu0 update0 menu0" : "menu0");
    CHECK(offers ? shown.update_version && !strcmp(shown.update_version, "9.9") : !shown.update_version);
}

static void update_offered(void)
{
    http_there = 1;
    released = 1;
    feed_newer = 1;
    feed_assets = 2;
    newer_looked_for("a newer version", 1);
    CHECK(says("9.9"));
    feed_assets = 1; /* its files aren't all there yet */
    newer_looked_for("a release half made", 0);
    env("GDL_UPDATE_MODE", "notify"); /* only told about, so no matter; the page is its address */
    begin("a newer version, only told", "wait:200 thread wait:200 V wait:200 pad:B wait:100 close");
    memset(&upd, 0, sizeof upd);
    CHECK(run(at_the_menu) == 0);
    SAME(film, "menu0 update4 menu0");
    env("GDL_UPDATE_MODE", NULL);
    feed_assets = 2;
    feed_newer = 0;
    newer_looked_for("the newest there is", 0);
    feed_newer = 1;
    feed_down = 1;
    newer_looked_for("no network", 0);
    feed_down = 0;
    env("GDL_UPDATE_CHECK", "0");
    newer_looked_for("[update] check = 0", 0);
    env("GDL_UPDATE_CHECK", NULL);
    released = 0;
    newer_looked_for("a build of one's own", 0);
    http_there = 0;
}
#endif

/* ---- cross-save at the start and at exit ---- */

static void sync_at_start(void)
{
    static const struct {
        int result;
        const char *note;
    } said[] = {{SAVES_SYNC_TOOK, "Your saves from your other device are here."},
                {SAVES_SYNC_PUSHED, "Your saves are synced."},
                {SAVES_SYNC_GONE, "Sync is off: this key's saves are gone from the server."},
                {SAVES_SYNC_FAILED, "Saves not synced: The server didn't answer."}};

    /* No key: no sync, at the start or at exit. */
    sync_key = "";
    sync_runs = 0;
    begin("no sync key", "wait:200 Return");
    CHECK(run(at_the_menu) == NOT_LEFT);
    CHECK(sync_runs == 0 && at_exits == 0);

    sync_key = "ABCDEFGHJKMNPQRSTVWX";
    http_there = 1;
    for (size_t i = 0; i < sizeof said / sizeof said[0]; i++) {
        sync_result = said[i].result;
        begin(said[i].note, "wait:200 close");
        screen_open();
        boot_begin();
        boot_poll(0);
        CHECK(g.s.sync_note && !strcmp(g.s.sync_note, "Syncing your saves..."));
        run_thread();
        boot_poll(0);
        CHECK(g.s.sync_note && !strcmp(g.s.sync_note, said[i].note));
        CHECK(!sync_ran.push_only);
        SAME(sync_ran.key, sync_key);
        lobby_close();
    }
    /* Play waits for it: the saves may be replaced. */
    sync_runs = 0;
    sync_result = SAVES_SYNC_TOOK;
    begin("play while it syncs", "Return");
    CHECK(run(at_the_menu) == NOT_LEFT);
    CHECK(sync_runs == 1 && thread_fn == NULL);
    /* Both devices changed: the page that asks, not a guess. */
    sync_result = SAVES_SYNC_ASK;
    saves_asked = 0;
    saves_step = UI_SAVES_ASK;
    begin("both changed", "pad:B");
    screen_open();
    boot_begin();
    run_thread();
    boot_poll(0);
    CHECK(saves_asked == 1);
    lobby_close();
    /* At exit it only pushes, once, whatever else ran. */
    CHECK(at_exits == 1 && at_exit[0] == sync_at_exit);
    sync_runs = 0;
    sync_result = SAVES_SYNC_PUSHED;
    at_exit[0]();
    CHECK(sync_runs == 1 && sync_ran.push_only == 1);
    /* Turned off meanwhile: nothing goes. */
    sync_key = "";
    at_exit[0]();
    CHECK(sync_runs == 1);
    http_there = 0;
}

/* ---- the picture's size ---- */

/* The menu in a window of ww x wh: drawn at w x h, shown at x, y in it, bw
 * wide and bh high. A layout here is 96 x 54, a tenth of the real one. */
static void sharp(int ww, int wh, int w, int h, int x, int y, int bw, int bh, GLenum filter)
{
    win_w = ww;
    win_h = wh;
    memset(&sent, 0, sizeof sent);
    clock_ms += 100;
    screen_present();
    if (sent.w != w || sent.h != h)
        fprintf(stderr, "in %d x %d: drawn at %d x %d, not %d x %d\n", ww, wh, sent.w, sent.h, w, h);
    CHECK(sent.w == w && sent.h == h);
    CHECK(sent.sx == w && sent.sy == h); /* all of it goes */
    CHECK(sent.x0 == x && sent.y0 == y && sent.x1 == x + bw && sent.y1 == y + bh);
    CHECK(sent.filter == filter);
}

/* The page has the window's own pixels, one to one, up to 4K; and 960 x 540
 * in a scripted run, so that its pictures compare. */
static void drawn_sharp(void)
{
    begin("the picture's size", "");
    CHECK(screen_open() == 0);
    sharp(96, 54, 96, 54, 0, 0, 96, 54, GL_NEAREST);
    sharp(128, 72, 128, 72, 0, 0, 128, 72, GL_NEAREST);    /* the Switch in the hand */
    sharp(192, 108, 192, 108, 0, 0, 192, 108, GL_NEAREST); /* 1080p */
    sharp(256, 144, 256, 144, 0, 0, 256, 144, GL_NEAREST); /* 1440p */
    sharp(384, 216, 384, 216, 0, 0, 384, 216, GL_NEAREST); /* 4K */
    sharp(512, 288, 384, 216, 0, 0, 512, 288, GL_LINEAR);  /* 5K: scaled up from 4K */
    sharp(64, 36, 96, 54, 0, 0, 64, 36, GL_LINEAR);        /* smaller than the layout */
    /* Other shapes: 16:10 as the Deck's, a wide screen, an upright phone. */
    sharp(128, 80, 128, 72, 0, 4, 128, 72, GL_NEAREST);
    sharp(256, 108, 192, 108, 32, 0, 192, 108, GL_NEAREST);
    sharp(108, 192, 108, 60, 0, 66, 108, 60, GL_NEAREST);
    /* A machine that takes 100 ms for each of eight pictures at 4K: fewer
     * pixels, and no fewer once it keeps up. */
    sharp(384, 216, 384, 216, 0, 0, 384, 216, GL_NEAREST);
    g.pictures = 0;
    for (int i = 0; i < 8; i++)
        canvas_pace(100.0);
    CHECK(scale_most > 2.4f && scale_most < 2.7f);
    clock_ms += 100;
    screen_present();
    CHECK(sent.w >= 192 && sent.w < 256 && sent.x1 == 384 && sent.filter == GL_LINEAR);
    g.pictures = 0;
    for (int i = 0; i < 8; i++)
        canvas_pace(40.0);
    CHECK(scale_most > 2.4f && scale_most < 2.7f);
    scale_most = 4.0f;
    screen_close();

    env("GDL_START_SCREEN_SCRIPT", "ok");
    begin("a scripted run's picture", "");
    CHECK(screen_open() == 0);
    sharp(384, 216, 96, 54, 0, 0, 384, 216, GL_LINEAR);
    screen_close();
    env("GDL_START_SCREEN_SCRIPT", NULL);
    win_w = 1280;
    win_h = 720;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    env("GDL_HEADLESS", "1"); /* no settings file is read or written */
    gdl_config_load();
    env("GDL_HEADLESS", NULL);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "test: SDL: %s\n", SDL_GetError());
        return 1;
    }
    gdl_config.headless = 0; /* a player is there */
    gdl_glf.GetString = gl_string;
    gdl_glf.GenTextures = gl_names;
    gdl_glf.DeleteTextures = gl_drop;
    gdl_glf.BindTexture = gl_bind;
    gdl_glf.TexParameteri = gl_param;
    gdl_glf.TexImage2D = gl_image;
    gdl_glf.GenFramebuffers = gl_names;
    gdl_glf.DeleteFramebuffers = gl_drop;
    gdl_glf.BindFramebuffer = gl_bind;
    gdl_glf.FramebufferTexture2D = gl_attach;
    gdl_glf.Disable = gl_disable;
    gdl_glf.Viewport = gl_viewport;
    gdl_glf.ClearColor = gl_color;
    gdl_glf.Clear = gl_clear;
    gdl_glf.BlitFramebuffer = gl_blit;
    env("GDL_DISC_IMAGE", "good.iso");
    disc_good = 1;

    drawn_sharp();
    code_typed();
    code_rubbed_out();
    code_left();
    code_with_the_pad();
    code_pasted();
    code_window_keys();
    code_filled_in();
    menu_to_a_game();
    menu_without_a_server();
    menu_turned_away();
    menu_wrong_code();
    menu_no_network();
    menu_left_out();
    menu_after_a_crash();
    lobby_settings();
    lobby_remove();
    lobby_starts();
    lobby_copies();
    pages_that_wait();
    find_a_game();
    find_reorders();
    report_typed();
    saves_code_typed();
    sync_at_start();
    updates();
#ifdef __linux__
    update_offered();
#endif
    game_files();

    SDL_Quit();
    if (failures) {
        fprintf(stderr, "start_screen: %d failed\n", failures);
        return 1;
    }
    printf("start_screen: ok\n");
    return 0;
}
