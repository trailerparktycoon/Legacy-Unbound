/* The launcher's window (launcher_gui.c), used as a player uses it: a
 * click goes to the middle of what a page drew, a key to key(), and the
 * checks are what the player then reads (the words on the page), what
 * gdl.ini holds and what was started or opened. Play and its failures, the
 * game files, menus, dialogs, every graphics setting, the controls,
 * dropped files, invite links, updates and their notes, portable mode, the
 * report and saves buttons, and one HD textures build.
 *
 * Settings are the real code, in a gdl.ini of the test's own. Replaced:
 * whatever leaves the program (the game, the file window, the browser,
 * invite links, an update's download and restart, portable mode's copying,
 * the hardware probe) and the HD texture builder. The report, saves and
 * disc pages have tests of their own: here only their opening, their keys
 * and their closing count. launcher_gui_run, the window itself, isn't run:
 * press() and drop() stand for its event loop. */
#include "lc_test.h"

#include <SDL.h>

static int SDLCALL fake_open_url(const char *url);
static SDL_Thread *fake_thread(SDL_ThreadFunction fn, void *data);
#define SDL_OpenURL fake_open_url
#undef SDL_CreateThread
#define SDL_CreateThread(fn, name, data) fake_thread(fn, data)
#define SDL_DetachThread(thread) ((void)(thread))

#include "../launcher_gui.c"

/* ---- what is replaced ---- */

typedef struct Page {
    int opens, closes, item, answer;
    unsigned buttons;
} Page;

/* What the replaced parts were asked, and what they answer. */
static struct {
    int has_disc, video_only, plays, play_fails;
    int picks, pick_answer, disc_sets, disc_answer;
    char pick_path[LT_PATH], disc_set[LT_PATH];
    int invites, invite_fails;
    char invited[16];
    int opens, open_fails;
    char opened[LT_PATH + 100];
    int no_threads;
    int applies, apply_ends, restarts, restart_fails, notify; /* apply_ends: LU_DONE, LU_FAILED or LU_APPLYING */
    int lost; /* gdl_disc_check's answer for a pick that can't be used now */
    int portable, portable_locked, portable_fails, portable_sets;
    int screen_h, hz;
    int upscaler, fetches, builds;
    Page report, saves, disc;
} world;

#define PLAY_ERROR "gdl.exe is missing from the launcher's folder."
#define INVITE_ERROR "The room is full."
#define APPLY_ERROR "the download was cut off; nothing was changed"
#define RESTART_ERROR "Windows couldn't start it. Start it again by hand."
#define PORTABLE_ERROR "The game's folder can't be written to."
#define PORTABLE_DONE "Your files were copied."

static int SDLCALL fake_open_url(const char *url)
{
    world.opens++;
    snprintf(world.opened, sizeof world.opened, "%s", url);
    return world.open_fails ? -1 : 0;
}

/* The job runs at once, or there is no thread to be had. */
static SDL_Thread *fake_thread(SDL_ThreadFunction fn, void *data)
{
    if (world.no_threads)
        return NULL;
    fn(data);
    return (SDL_Thread *)&world;
}

const char *lc_app_bundle(void) { return ""; }
int lc_has_disc(void) { return world.has_disc; }
int lc_disc_video_only(void) { return world.video_only; }
int lc_disc_known(void) { return 1; }
void lc_disc_again(int asked) { (void)asked; }
const char *lc_disc_lost(int *why)
{
    if (why)
        *why = world.lost;
    return world.lost ? "old.iso" : "";
}
const char *lc_disc_help(void) { return "Copy the whole disc, not its video part."; }
const char *lc_disc_where(void) { return "C:/games/game.iso"; }
const char *lc_hd_disc(void) { return world.has_disc ? "C:/games/game.iso" : ""; }
const char *lc_install_dir(void) { return "C:/games/launcher"; }
const char *lc_game_exe(void) { return "C:/games/launcher/gdl.exe"; }
const char *lc_user_dir(void) { return "/games/player/saves"; }
const char *lc_upscaler_dir(void) { return "upscaler"; }
const char *lc_hd_work_dir(void) { return "hd-work"; }
const char *lc_hd_pack(int nx) { return nx ? "/sd/switch-sd/switch/gdl/hd-textures.gtp" : "/user/hd-textures.gtp"; }
double lc_vsync_fps(int hz) { return hz == 75 ? 0.0 : 30.0; }

void lc_hardware(LcHardware *hw, int probe_gpu, int typical)
{
    (void)probe_gpu;
    (void)typical;
    snprintf(hw->renderer, sizeof hw->renderer, "Test Graphics 9000");
    hw->screen_w = world.screen_h * 16 / 9;
    hw->screen_h = world.screen_h;
    hw->hz = world.hz;
}

int lc_disc_set(const char *path)
{
    world.disc_sets++;
    snprintf(world.disc_set, sizeof world.disc_set, "%s", path);
    if (world.disc_answer == GDL_DISC_OK)
        world.has_disc = 1;
    return world.disc_answer;
}

int lc_play(char *err, int errsz, int wait, int *exit_code)
{
    (void)wait;
    (void)exit_code;
    world.plays++;
    if (world.play_fails)
        snprintf(err, (size_t)errsz, "%s", PLAY_ERROR);
    return world.play_fails ? -1 : 0;
}

int lc_pick_disc(SDL_Window *over, char *out, size_t n)
{
    (void)over;
    world.picks++;
    if (world.pick_answer > 0)
        snprintf(out, n, "%s", world.pick_path);
    return world.pick_answer;
}

void lc_path_own(const char *utf8, char *out, size_t n) { snprintf(out, n, "%s", utf8); }

const char *lc_portable_game_dir(void) { return "E:/Legacy Unbound"; }
int lc_portable_on(void) { return world.portable; }
int lc_portable_locked(void) { return world.portable_locked; }

int lc_portable_set(int on, char *msg, int msgsz)
{
    world.portable_sets++;
    snprintf(msg, (size_t)msgsz, "%s", world.portable_fails ? PORTABLE_ERROR : PORTABLE_DONE);
    if (!world.portable_fails)
        world.portable = on;
    return world.portable_fails ? -1 : 0;
}

void lc_links_auto(void) { }

int lc_invite_play(const char *code, char *err, int errsz)
{
    world.invites++;
    snprintf(world.invited, sizeof world.invited, "%s", code);
    if (world.invite_fails)
        snprintf(err, (size_t)errsz, "%s", INVITE_ERROR);
    return world.invite_fails ? -1 : 0;
}

const char *lc_update_off(void) { return "a test"; }
int lc_update_check(LcUpdate *u) { (void)u; return -1; }
int lc_update_notify_only(void) { return world.notify; }
const char *lc_update_page(const LcUpdate *u) { return u->rel.page; }

int lc_update_apply(LcUpdate *u)
{
    world.applies++;
    u->file = 1;
    u->files = 3;
    snprintf(u->err, sizeof u->err, "%s", world.apply_ends == LU_FAILED ? APPLY_ERROR : "");
    u->state = world.apply_ends;
    return 0;
}

int lc_update_restart(char *err, int errsz)
{
    world.restarts++;
    if (world.restart_fails)
        snprintf(err, (size_t)errsz, "%s", RESTART_ERROR);
    return world.restart_fails ? -1 : 0;
}

const TpModel tp_models[] = {{"model", "Model", "M"}};
const int tp_nmodels = 1;
const TpStyle tp_styles[] = {{"classic", "Classic", "", NULL}, {"detailed", "Detailed", "", NULL}};
const int tp_nstyles = 2;
int tp_style_index(const char *name) { return SDL_strcasecmp(name, "detailed") == 0; }
const char *tp_upscaler_exe(const char *dir) { return world.upscaler ? dir : ""; }
int tp_has_model(const char *dir, const char *model) { (void)dir, (void)model; return world.upscaler; }
void tp_mkdirs(const char *path) { (void)path; }
int tp_copy_file(const char *from, const char *to) { (void)from, (void)to; return 0; }
void tp_find_sd_card(char *out, int n) { snprintf(out, (size_t)n, "%s", ""); }
int tp_pack_style(const char *path) { (void)path; return 0; }

int tp_pack_info(const char *path, int *count, int *scale, uint64_t *bytes)
{
    (void)path;
    if (!world.builds)
        return -1;
    *count = 100;
    *scale = 4;
    *bytes = 1 << 20;
    return 0;
}

int tp_fetch_upscaler(const char *dir, volatile int *cancel, char *err, int errsz)
{
    (void)dir;
    (void)cancel;
    (void)err;
    (void)errsz;
    world.fetches++;
    world.upscaler = 1;
    return 0;
}

int tp_build(const TpBuildOpts *o, TpProgress *pr)
{
    CHECK_STR(o->disc_dir, lc_hd_disc());
    world.builds++;
    pr->textures = 100;
    pr->bytes = 1 << 20;
    pr->finished = 1;
    return 0;
}

const char *tr_shipped(void) { return ""; }
void tr_choices_load(const char *path, const char *base) { (void)path, (void)base; }
int tr_choices_save(const char *path) { (void)path; return 0; }
const char *tr_choice_get(const char *what) { (void)what; return NULL; }
void tr_choice_set(const char *what, const char *model) { (void)what, (void)model; }
void tr_pick(uint64_t key, const char *dir, const char *model) { (void)key, (void)dir, (void)model; }
int tr_index_ready(void) { return 0; }
int tr_folder_count(void) { return 0; }
const TrFolder *tr_folder_at(int i) { (void)i; return NULL; }
int tr_loaded_folder(void) { return -1; }
int tr_tex_count(void) { return 0; }
const TrTex *tr_tex_at(int i) { (void)i; return NULL; }

const char *tr_choices_target(int dev, int *is_shipped)
{
    *is_shipped = dev;
    return "hd-textures-choices.txt";
}

const char *tr_choice_for(uint64_t key, const char *dir, int *from)
{
    (void)key;
    (void)dir;
    *from = 0;
    return "model";
}

int tr_index_build(const char *disc, const char *work_dir, volatile int *done, volatile int *cancel)
{
    (void)disc, (void)work_dir, (void)done, (void)cancel;
    return -1;
}

int tr_folder_load(int i, const char *disc, const char *work_dir, const char *upscaler_dir, const char *const *models,
                   int nmodels, volatile int *step, volatile int *steps, volatile int *cancel, char *err, int errsz)
{
    (void)i, (void)disc, (void)work_dir, (void)upscaler_dir, (void)models, (void)nmodels;
    (void)step, (void)steps, (void)cancel, (void)err, (void)errsz;
    return -1;
}

const unsigned char *tr_preview(int tex, const char *model, const char *work_dir)
{
    (void)tex, (void)model, (void)work_dir;
    return NULL;
}

/* The pages over the window. */
void ui_report_open(UiReport *s, const char *const *dirs, const char *log, const char *gpu, const char *save_dir,
                    const char *url, int from_crash)
{
    (void)log, (void)gpu, (void)url;
    CHECK(!from_crash);
    CHECK_STR(dirs[0], lc_user_dir());
    CHECK_STR(save_dir, lc_user_dir());
    s->step = UI_REP_TYPE;
    s->github = 0;
    snprintf(s->url_full, sizeof s->url_full, "https://example.com/issues/new?body=code");
    world.report.opens++;
}

void ui_report_close(UiReport *s) { (void)s; world.report.closes++; }
void ui_report_type(UiReport *s, const char *utf8) { (void)s, (void)utf8; }
void ui_report_backspace(UiReport *s) { (void)s; }
void ui_report_set_text(UiReport *s, const char *utf8) { (void)s, (void)utf8; }
void ui_report_keyboard(UiReport *s, int tap, int done) { (void)s, (void)tap, (void)done; }
void ui_report_resume(UiReport *s) { (void)s; }
void ui_report_poll(UiReport *s) { (void)s; }
int ui_report_click(UiReport *s, float x, float y) { (void)s, (void)x, (void)y; return UI_REP_KEEP; }
void ui_report_draw(UiCanvas *c, const UiReport *s, float w, float h) { (void)c, (void)s, (void)w, (void)h; }

int ui_report_input(UiReport *s, unsigned buttons)
{
    (void)s;
    world.report.buttons = buttons;
    return world.report.answer;
}

void ui_saves_open(UiSaves *s, const char *user, const GdlSaveIo *io, int item)
{
    (void)s;
    CHECK_STR(user, lc_user_dir());
    CHECK(!io);
    world.saves.opens++;
    world.saves.item = item;
}

void ui_saves_close(UiSaves *s) { (void)s; world.saves.closes++; }
void ui_saves_type(UiSaves *s, int c) { (void)s, (void)c; }
void ui_saves_poll(UiSaves *s) { (void)s; }
int ui_saves_click(UiSaves *s, float x, float y) { (void)s, (void)x, (void)y; return UI_SAVES_KEEP; }
void ui_saves_draw(UiCanvas *c, const UiSaves *s, float w, float h) { (void)c, (void)s, (void)w, (void)h; }
void ui_saves_sample(UiSaves *s, int step) { (void)s, (void)step; }

int ui_saves_input(UiSaves *s, unsigned buttons)
{
    (void)s;
    world.saves.buttons = buttons;
    return world.saves.answer;
}

void ui_disc_open(UiDisc *s, const char *base, const char *now, const char *note)
{
    (void)s, (void)now, (void)note;
    CHECK_STR(base, lc_install_dir());
    world.disc.opens++;
}

void ui_disc_close(UiDisc *s) { (void)s; world.disc.closes++; }
int ui_disc_click(UiDisc *s, float x, float y) { (void)s, (void)x, (void)y; return UI_DISC_KEEP; }
int ui_disc_mouse(UiDisc *s, float x, float y, int clicks) { (void)clicks; return ui_disc_click(s, x, y); }
int ui_disc_second(UiDisc *s, int clicks) { (void)s, (void)clicks; return 0; }
void ui_disc_scroll(UiDisc *s, int by) { (void)s, (void)by; }
void ui_disc_draw(UiCanvas *c, const UiDisc *s, float w, float h) { (void)c, (void)s, (void)w, (void)h; }
void ui_disc_sample(UiDisc *s, int step) { (void)s, (void)step; }

int ui_disc_input(UiDisc *s, unsigned buttons)
{
    (void)s;
    world.disc.buttons = buttons;
    return world.disc.answer;
}

/* xiso.c's, which launcher_core.c has: no image is read here. */
int gdl_host_seek(FILE *f, int64_t pos)
{
    (void)f, (void)pos;
    return -1;
}

/* The picture behind the pages, the icon, and writing a PNG. */
void ui_scene_draw(UiCanvas *c, float x, float y, float w, float h, double t)
{
    (void)c, (void)x, (void)y, (void)w, (void)h, (void)t;
}

unsigned char *ui_icon_rgba(int size) { (void)size; return NULL; }

int stbi_write_png(char const *filename, int w, int h, int comp, const void *data, ptrdiff_t stride)
{
    (void)filename, (void)w, (void)h, (void)comp, (void)data, (void)stride;
    return 0;
}

/* ---- the player's hands and eyes ---- */

#define SHOT_W 480
#define SHOT_H 300

static uint32_t pixels[SHOT_W * SHOT_H];

/* A page as it stands once the picture above it has slid into place. */
static void frame(void)
{
    UiCanvas c;

    st.hero = hero_target();
    ui_canvas_init(&c, pixels, SHOT_W, SHOT_H, SHOT_W / LW);
    draw(&c);
}

/* The words drawn since the last mark (ui_font.h's text log), one space
 * between two. Read through one handle kept open, unlike lt_words: opening
 * a file just written takes several ms on Windows, a page drawn about one. */
static FILE *words_file;
static long words_from;

static void words_mark(void)
{
    if (!words_file)
        words_file = fopen(lt_log, "rb");
    if (words_file && fseek(words_file, 0, SEEK_END) == 0)
        words_from = ftell(words_file);
}

static const char *words_drawn(void)
{
    static char raw[128 * 1024], out[128 * 1024];
    size_t n = 0, k = 0;
    char *line, *next;

    if (words_file && fseek(words_file, words_from, SEEK_SET) == 0)
        n = fread(raw, 1, sizeof raw - 1, words_file);
    raw[n] = 0;
    for (line = raw; *line && k < sizeof out; line = next) {
        next = strchr(line, '\n');
        if (!next)
            break;
        *next++ = 0;
        if (strncmp(line, "text ", 5) == 0)
            k += (size_t)snprintf(out + k, sizeof out - k, "%s%s", k ? " " : "", line + 5);
    }
    out[k < sizeof out ? k : sizeof out - 1] = 0;
    return out;
}

/* Every word on the page as it is now. */
static const char *page_text(void)
{
    words_mark();
    frame();
    return words_drawn();
}

/* The control on the page as it is now, the topmost with this id; w 0 when
 * there is none. */
static Hit control(int id)
{
    Hit none = {ID_NONE, 0, 0, 0, 0};
    int i;

    frame();
    for (i = nlast_hits - 1; i >= 0; i--)
        if (last_hits[i].id == id)
            return last_hits[i];
    return none;
}

/* A click at a place, pressed and let go there; what was under it. */
static int press_at(float x, float y)
{
    int id = hit_at(x, y);

    st.mx = x;
    st.my = y;
    click(id);
    return id;
}

static int press_on(Hit h)
{
    return h.w > 0 ? press_at(h.x + h.w / 2, h.y + h.h / 2) : ID_NONE;
}

/* The middle of the control with this id, which must be there and must
 * not be covered by another. */
#define PRESS(id) CHECK_INT(press_on(control(id)), id)

/* Something dropped on the window, as its event loop takes it. */
static void drop(const char *what)
{
    if (!disc_dropped(what))
        invite_dropped(what);
}

/* One line of gdl.ini as it is on the disk now. */
static const char *ini(const char *section, const char *name)
{
    static char ring[4][300];
    static int at;
    char line[1400], in[64] = "";
    const char *p = lt_read(lt_path("user/gdl.ini")), *end;
    size_t n = strlen(name);

    at = (at + 1) % 4;
    snprintf(ring[at], sizeof ring[at], "(no %s)", name);
    for (; *p; p = *end ? end + 1 : end) {
        end = p + strcspn(p, "\n");
        snprintf(line, sizeof line, "%.*s", (int)(end - p), p);
        line[strcspn(line, "\r")] = 0;
        if (line[0] == '[')
            snprintf(in, sizeof in, "%.*s", (int)strcspn(line + 1, "]"), line + 1);
        else if (!strcmp(in, section) && !strncmp(line, name, n) && !strncmp(line + n, " = ", 3))
            snprintf(ring[at], sizeof ring[at], "%s", line + n + 3);
    }
    return ring[at];
}

/* The launcher just opened on a new gdl.ini, the game files in place, a
 * 1080p 60 Hz screen. */
static void start(void)
{
    memset(&world, 0, sizeof world);
    world.has_disc = 1;
    world.apply_ends = LU_DONE;
    world.screen_h = 1080;
    world.hz = 60;
    lt_remove(lt_path("user"));
    lt_mkdirs(lt_path("user"));
    gdl_config_load();
    memset(&upd, 0, sizeof upd);
    upd_seen = upd_applying = 0;
    state_init(0);
}

/* Every way to a page leads to that page. */
static void getting_around(void)
{
    static const struct {
        int id, page;
        const char *says;
    } to[] = {{ID_NAV + PAGE_GRAPHICS, PAGE_GRAPHICS, "Picture and sound"},
              {ID_NAV + PAGE_CONTROLS, PAGE_CONTROLS, "Player 1. Click a key, then press the new one"},
              {ID_NAV + PAGE_HD, PAGE_HD, "THIS " LC_HERE_CAPS},
              {ID_NAV + PAGE_HOME, PAGE_HOME, "PLAY"},
              {ID_TO_GRAPHICS, PAGE_GRAPHICS, "Picture and sound"},
              {ID_SIDE_TITLE, PAGE_HOME, "PLAY"},
              {ID_CARD + 2, PAGE_GRAPHICS, "Picture and sound"}};
    int i;

    start();
    for (i = 0; i < N(to); i++) {
        PRESS(to[i].id);
        CHECK_INT(st.page, to[i].page);
        CHECK_HAS(page_text(), to[i].says);
    }
}

/* ---- Play ---- */

static void play_starts_the_game_once(void)
{
    start();
    PRESS(ID_PLAY);
    CHECK_INT(world.plays, 1);
    CHECK(st.launched && st.quit);

    /* Enter on the home page plays, on another it doesn't. */
    start();
    key(SDLK_RETURN);
    CHECK_INT(world.plays, 1);
    CHECK(st.quit);
    start();
    PRESS(ID_NAV + PAGE_CONTROLS);
    key(SDLK_RETURN);
    CHECK_INT(world.plays, 0);
    CHECK(!st.quit);
}

static void play_that_fails_says_why(void)
{
    start();
    world.play_fails = 1;
    PRESS(ID_PLAY);
    CHECK_HAS(page_text(), PLAY_ERROR);
    CHECK(!st.quit && !st.launched);
    PRESS(ID_MODAL_NO);
    CHECK(!st.modal);
    CHECK_INT(world.plays, 1);
    world.play_fails = 0;
    PRESS(ID_PLAY);
    CHECK_INT(world.plays, 2);
    CHECK(st.quit);
}

/* ---- the game files ---- */

static void play_asks_for_the_disc(void)
{
    start();
    world.has_disc = 0;
    world.pick_answer = 0; /* closed without a choice */
    PRESS(ID_PLAY);
    CHECK_INT(world.picks, 1);
    CHECK_INT(world.disc_sets, 0);
    CHECK(!st.modal && !st.toast[0] && !st.disc_on && !st.quit);

    snprintf(world.pick_path, sizeof world.pick_path, "%s", lt_path("My Dark Legacy.iso"));
    world.pick_answer = 1;
    PRESS(ID_PLAY);
    CHECK_INT(world.disc_sets, 1);
    CHECK_STR(world.disc_set, world.pick_path);
    CHECK_HAS(page_text(), "Your game files are set. Press Play.");
    CHECK_INT(world.plays, 0);
    st.t += 10; /* the note goes by itself */
    CHECK(!strstr(page_text(), "Your game files are set."));
    PRESS(ID_PLAY);
    CHECK_INT(world.plays, 1);
    CHECK_INT(world.picks, 2);
}

static void a_wrong_disc_is_explained(void)
{
    const char *text;

    start();
    world.has_disc = 0;
    world.pick_answer = 1;
    world.disc_answer = GDL_DISC_OTHER_GAME;
    snprintf(world.pick_path, sizeof world.pick_path, "%s", lt_path("Some Racing Game.iso"));
    PRESS(ID_PLAY);
    text = page_text();
    CHECK_HAS(text, "Some Racing Game.iso: It's an Xbox disc, but of another game");
    CHECK_HAS(text, "Choose another");
    PRESS(ID_MODAL_YES);
    CHECK_INT(world.picks, 2);
    CHECK(st.modal); /* wrong again: asked again */
    world.pick_answer = 0;
    PRESS(ID_MODAL_YES);
    CHECK_INT(world.picks, 3);
    CHECK(!st.modal);
    CHECK_INT(world.plays, 0);

    /* A folder without the game in it says what to choose. */
    lt_mkdirs(lt_path("Extracted"));
    world.pick_answer = 1;
    world.disc_answer = GDL_DISC_NOT_XBOX;
    snprintf(world.pick_path, sizeof world.pick_path, "%s", lt_path("Extracted"));
    PRESS(ID_CARD + 0);
    CHECK_HAS(page_text(), "There's no default.xbe in this folder.");

    /* The right one, but gdl.ini can't keep it. */
    st.modal = 0;
    world.disc_answer = -1;
    PRESS(ID_CARD + 0);
    CHECK_HAS(page_text(), "Your choice couldn't be saved");
    CHECK(!strstr(page_text(), "Your game files are set"));
}

/* Only the video part of the disc is there: told first, then asked. */
static void the_video_part_is_no_game(void)
{
    start();
    world.has_disc = 0;
    world.video_only = 1;
    PRESS(ID_PLAY);
    CHECK_INT(world.picks, 0);
    CHECK_HAS(page_text(), lc_disc_help());
    PRESS(ID_MODAL_NO);
    CHECK_INT(world.picks, 0);
    PRESS(ID_CARD + 0);
    PRESS(ID_MODAL_YES);
    CHECK_INT(world.picks, 1);
}

/* A system with no file window has the game's own page. */
static void no_file_window(void)
{
    start();
    world.has_disc = 0;
    world.pick_answer = -1;
    PRESS(ID_PLAY);
    CHECK_INT(world.disc.opens, 1);
    CHECK(st.disc_on);
    disc_key(SDLK_DOWN);
    CHECK_INT(world.disc.buttons, UI_DISC_B_DOWN);
    CHECK(st.disc_on);
    world.disc.answer = UI_DISC_CLOSE;
    disc_key(SDLK_ESCAPE);
    CHECK_INT(world.disc.buttons, UI_DISC_B_BACK);
    CHECK_INT(world.disc.closes, 1);
    CHECK(!st.disc_on);
    CHECK_INT(world.disc_sets, 0);

    PRESS(ID_PLAY);
    world.disc.answer = UI_DISC_PICKED;
    snprintf(disc_page.picked, sizeof disc_page.picked, "%s", "/media/disc.iso");
    disc_key(SDLK_RETURN);
    CHECK(!st.disc_on);
    CHECK_STR(world.disc_set, "/media/disc.iso");
    CHECK(world.has_disc);
}

/* ---- dropped on the window ---- */

static void dropping_game_files(void)
{
    start();
    world.has_disc = 0;
    drop(lt_path("Dark Legacy.ISO"));
    CHECK_INT(world.disc_sets, 1);
    CHECK_STR(world.disc_set, lt_path("Dark Legacy.ISO"));
    CHECK_HAS(page_text(), "Your game files are set. Press Play.");
    lt_mkdirs(lt_path("Extracted"));
    drop(lt_path("Extracted"));
    CHECK_INT(world.disc_sets, 2);
    CHECK_STR(world.disc_set, lt_path("Extracted"));

    /* Anything else is left alone. */
    start();
    lt_write(lt_path("notes.txt"), "not a disc");
    drop(lt_path("notes.txt"));
    drop(lt_path("gone.zip"));
    CHECK_INT(world.disc_sets, 0);
    CHECK_INT(world.invites, 0);
    CHECK(!st.modal && !st.toast[0] && !st.quit);

    /* Not while a report is being written or the saves page is open. */
    st.report_on = 1;
    drop(lt_path("Dark Legacy.iso"));
    st.report_on = 0;
    st.saves_on = 1;
    drop(lt_path("Dark Legacy.iso"));
    CHECK_INT(world.disc_sets, 0);
    CHECK_INT(world.invites, 0);

    /* Over the page for choosing game files it is the choice. */
    start();
    world.has_disc = 0;
    world.pick_answer = -1;
    PRESS(ID_PLAY);
    drop(lt_path("Dark Legacy.iso"));
    CHECK_INT(world.disc.closes, 1);
    CHECK(!st.disc_on);
    CHECK_INT(world.disc_sets, 1);
}

static void invite_links_open_their_room(void)
{
    start();
    drop("legacy-unbound://join/k7qx2m/");
    CHECK_INT(world.invites, 1);
    CHECK_STR(world.invited, "K7QX2M");
    CHECK(st.quit && st.launched);
    CHECK_INT(world.disc_sets, 0);

    start();
    world.invite_fails = 1;
    drop("legacy-unbound://join/K7QX2M");
    CHECK_HAS(page_text(), INVITE_ERROR);
    CHECK(!st.quit);

    start();
    drop("legacy-unbound://join/K7QX2M&GDL_NET=off");
    drop("legacy-unbound://join/K7QX2");
    drop("https://example.com/join/K7QX2M");
    CHECK_INT(world.invites, 0);
    CHECK(!st.modal && !st.quit);
}

/* ---- menus, dialogs, Enter and Escape ---- */

static void escape_goes_back_and_never_says_yes(void)
{
    start();
    world.has_disc = 0;
    world.pick_answer = 1;
    world.disc_answer = GDL_DISC_GONE;
    PRESS(ID_NAV + PAGE_GRAPHICS);
    PRESS(ID_DROP + ROW_VOLUME);
    CHECK_INT(st.drop_row, ROW_VOLUME);
    key(SDLK_ESCAPE);
    CHECK(st.drop_row < 0);
    CHECK_INT(st.page, PAGE_GRAPHICS);
    CHECK_STR(ini("audio", "volume"), "100");
    key(SDLK_ESCAPE);
    CHECK_INT(st.page, PAGE_HOME);

    /* A question: Escape is no, Enter is yes. */
    PRESS(ID_PLAY);
    CHECK(st.modal);
    key(SDLK_ESCAPE);
    CHECK(!st.modal);
    CHECK_INT(world.picks, 1);
    PRESS(ID_PLAY);
    key(SDLK_RETURN);
    CHECK_INT(world.picks, 3);
    CHECK(st.modal); /* still the wrong file */

    /* A message: Enter only puts it away. */
    st.modal = 0;
    PRESS(ID_CARD + 1);
    CHECK(st.modal);
    key(SDLK_KP_ENTER);
    CHECK(!st.modal);
    CHECK_INT(world.plays, 0);
    CHECK_INT(world.picks, 3);
}

static void a_click_beside_a_menu_only_closes_it(void)
{
    Hit folder;

    start();
    PRESS(ID_NAV + PAGE_GRAPHICS);
    folder = control(ID_OPEN_FOLDER);
    PRESS(ID_DROP + ROW_VOLUME);
    frame();
    press_on(folder);
    CHECK(st.drop_row < 0);
    CHECK_INT(world.opens, 0);
    CHECK_STR(ini("audio", "volume"), "100");
    PRESS(ID_OPEN_FOLDER);
    CHECK_INT(world.opens, 1);
}

static void a_dialog_holds_the_page_behind_it(void)
{
    static const int behind[] = {ID_PLAY, ID_REPORT, ID_SAVES_EXPORT, ID_CARD + 0, ID_NAV + PAGE_GRAPHICS};
    Hit at[N(behind)];
    int i;

    start();
    world.has_disc = 0;
    for (i = 0; i < N(behind); i++)
        at[i] = control(behind[i]);
    PRESS(ID_CARD + 1);
    CHECK_HAS(page_text(), "Game build");
    for (i = 0; i < N(behind); i++)
        press_on(at[i]);
    CHECK(st.modal);
    CHECK_INT(st.page, PAGE_HOME);
    CHECK_INT(world.plays + world.picks + world.report.opens + world.saves.opens, 0);
    PRESS(ID_MODAL_NO);
    CHECK(!st.modal);
}

/* ---- Graphics ---- */

/* Which line of gdl.ini each row is, and one of its choices as
 * docs/pc-settings.md writes it. */
static const struct {
    const char *title, *section, *name, *choice, *value;
} settings_of[] = {
    {"Display", "video", "fullscreen", "Fullscreen", "1"},
    {"Window size", "video", "width", "1280 x 960", "1280"},
    {"Picture shape", "video", "aspect", "16:9 widescreen", "16:9"},
    {"Vsync", "video", "vsync", "On", "1"},
    {"Volume", "audio", "volume", "Muted", "0"},
    {"Frame rate", "video", "interpolate", "30 fps", "0"},
    {"Resolution", "video", "scale", "1280x960", "2"}, /* 4:3 */
    {"Filter", "video", "filter", "Sharp pixels", "nearest"},
    {"Textures", "video", "anisotropy", "Off", "1"},
    {"Anti-aliasing", "video", "msaa", "2x MSAA", "2"},
};

static int row_titled(const char *title)
{
    int r;

    for (r = 0; r < NROWS; r++)
        if (!strcmp(rows[r].title, title))
            return r;
    fprintf(stderr, "CHECK failed: no row is called %s\n", title);
    lt_failures++;
    return 0;
}

/* Opens a row's menu and picks its i-th choice, as two clicks. */
static void choose(int row, int i)
{
    PRESS(ID_DROP + row);
    PRESS(ID_OPTION + i);
    CHECK(st.drop_row < 0);
}

/* Every choice of every row, through its menu: gdl.ini has it at once, the
 * page shows it, and a new start reads it back. */
static void every_graphics_choice_is_kept(void)
{
    char want[128], had[64];
    int last[N(settings_of)], k, i, r;
    const char *seen;

    start();
    gdl_setting_save("GDL_ASPECT", "4:3"); /* the Resolution row's sizes are 4:3 ones */
    PRESS(ID_NAV + PAGE_GRAPHICS);
    for (k = 0; k < N(settings_of); k++) {
        r = row_titled(settings_of[k].title);
        frame();
        CHECK(rows[r].n >= 2);
        words_mark();
        for (i = 0; i < rows[r].n; i++) {
            choose(r, i);
            snprintf(had, sizeof had, "%s", ini(settings_of[k].section, settings_of[k].name));
            if (r == ROW_SIZE) /* two lines: "1280x960" */
                snprintf(had, sizeof had, "%sx%s", ini("video", "width"), ini("video", "height"));
            CHECK_STR(had, rows[r].choices[i].value);
            if (!strcmp(rows[r].choices[i].label, settings_of[k].choice))
                CHECK_STR(ini(settings_of[k].section, settings_of[k].name), settings_of[k].value);
        }
        frame();
        /* Each choice in turn, drawn after the row's title. */
        for (i = 0, seen = words_drawn(); i < rows[r].n && seen; i++) {
            snprintf(want, sizeof want, "%s %s", rows[r].title, rows[r].choices[i].label);
            CHECK_HAS(seen, want);
            seen = strstr(seen, want);
        }
        last[k] = rows[r].n - 1;
        if (r == ROW_DISPLAY || r == ROW_ASPECT) /* a window's size and a 4:3 picture's are next */
            choose(r, last[k] = r == ROW_ASPECT);
    }
    gdl_config_load(); /* as the next start, and the game, read it */
    state_init(0);
    go(PAGE_GRAPHICS);
    seen = page_text();
    for (k = 0; k < N(settings_of); k++) {
        r = row_titled(settings_of[k].title);
        snprintf(want, sizeof want, "%s %s", rows[r].title, rows[r].choices[last[k]].label);
        CHECK_HAS(seen, want);
    }
}

/* A row that can't matter now says why and opens nothing. */
static void rows_that_do_not_matter(void)
{
    start();
    world.hz = 75;
    state_init(0);
    PRESS(ID_NAV + PAGE_GRAPHICS);
    CHECK_HAS(page_text(), "No vsync rate on a 75 Hz screen is near the game's 29.4 fps.");
    PRESS(ID_DROP + ROW_VSYNC);
    CHECK(st.drop_row < 0);
    PRESS(ID_DROP + ROW_SIZE);
    CHECK_INT(st.drop_row, ROW_SIZE);
    key(SDLK_ESCAPE);
    choose(ROW_DISPLAY, 1);
    CHECK_HAS(page_text(), "Fullscreen uses the whole screen.");
    PRESS(ID_DROP + ROW_SIZE);
    CHECK(st.drop_row < 0);
    CHECK_STR(ini("video", "vsync"), gdl_setting_default("GDL_VSYNC"));
}

/* Up to twice the screen's height, and a gdl.ini over that is lowered. */
static void resolutions_suit_the_screen(void)
{
    int n;

    start();
    gdl_setting_save("GDL_SCALE", "8");
    state_init(0);
    CHECK_STR(ini("video", "scale"), "4");
    PRESS(ID_NAV + PAGE_GRAPHICS);
    n = rows[ROW_SCALE].n;
    choose(ROW_SCALE, n - 1);
    CHECK_STR(ini("video", "scale"), "4");
    world.screen_h = 2160;
    state_init(0);
    PRESS(ID_NAV + PAGE_GRAPHICS);
    choose(ROW_SCALE, rows[ROW_SCALE].n - 1);
    CHECK_STR(ini("video", "scale"), "8");
}

static void settings_for_this_pc(void)
{
    start();
    gdl_setting_save("GDL_FULLSCREEN", "1");
    gdl_setting_save("GDL_WIDTH", "640");
    gdl_setting_save("GDL_HEIGHT", "480");
    gdl_setting_save("GDL_ASPECT", "stretch");
    gdl_setting_save("GDL_VSYNC", "0");
    gdl_setting_save("GDL_INTERPOLATE", "0");
    gdl_setting_save("GDL_SCALE", "1");
    gdl_setting_save("GDL_FILTER", "nearest");
    gdl_setting_save("GDL_ANISOTROPY", "1");
    gdl_setting_save("GDL_MSAA", "0");
    gdl_setting_save("GDL_KEY_B", "K");
    PRESS(ID_NAV + PAGE_GRAPHICS);
    PRESS(ID_RECOMMEND);
    CHECK_HAS(page_text(), "Graphics are set for this");
    CHECK_STR(ini("video", "fullscreen"), "0");
    CHECK_STR(ini("video", "width"), "0");
    CHECK_STR(ini("video", "height"), "0");
    CHECK_STR(ini("video", "aspect"), "auto");
    CHECK_STR(ini("video", "vsync"), "1"); /* 60 Hz */
    CHECK_STR(ini("video", "interpolate"), "1");
#ifdef __APPLE__
    CHECK_STR(ini("video", "scale"), "3"); /* docs/macos.md: no time for 4x */
#else
    CHECK_STR(ini("video", "scale"), "0");
#endif
    CHECK_STR(ini("video", "filter"), "linear");
    CHECK_STR(ini("video", "anisotropy"), "16");
    CHECK_STR(ini("video", "msaa"), "4");
    CHECK_STR(ini("keyboard", "b"), "K"); /* the controls stay */
    PRESS(ID_DROP + ROW_ANISO); /* the menu marks the same choice */
    CHECK_HAS(page_text(), "16x FOR THIS " LC_HERE_CAPS);

    /* No vsync on a screen where it can't keep the game's time. */
    world.hz = 75;
    state_init(0);
    PRESS(ID_NAV + PAGE_GRAPHICS);
    PRESS(ID_RECOMMEND);
    CHECK_STR(ini("video", "vsync"), "0");
}

/* The line that says what they suit: the card's name without its driver's
 * details, and the screen's size always whole (on the Steam Deck it was cut
 * off). */
static void the_card_leaves_room_for_the_screen(void)
{
    static const struct {
        const char *gl, *shown;
    } cards[] = {
        {"AMD Custom GPU 0405 (radeonsi, vangogh, LLVM 17.0.6, DRM 3.57, 6.11.11-valve19-1-neptune-611)",
         "AMD Custom GPU 0405, on a 1280x800 60 Hz screen."},
        {"NVIDIA GeForce RTX 4070 Laptop GPU/PCIe/SSE2",
         "NVIDIA GeForce RTX 4070 Laptop GPU, on a 1280x800 60 Hz screen."},
        {"Mesa Intel(R) UHD Graphics 620 (KBL GT2)",
         "Mesa Intel(R) UHD Graphics 620, on a 1280x800 60 Hz screen."},
        {"Apple M2", "Apple M2, on a 1280x800 60 Hz screen."},
        {"", "your graphics card, on a 1280x800 60 Hz screen."},
        {"A Graphics Card With A Name Longer Than Any Page Has Room For Even If It Were The Only Thing On The Whole "
         "Line Of Text",
         "..., on a 1280x800 60 Hz screen."},
    };
    int i;

    start();
    PRESS(ID_NAV + PAGE_GRAPHICS);
    st.hw.screen_w = 1280;
    st.hw.screen_h = 800;
    st.hw.hz = 60;
    for (i = 0; i < N(cards); i++) {
        snprintf(st.hw.renderer, sizeof st.hw.renderer, "%s", cards[i].gl);
        CHECK_HAS(page_text(), cards[i].shown);
    }
}

/* ---- Controls ---- */

/* The binding of one control on the open tab, by its gdl.ini name. */
static int binding(const char *name)
{
    int i;

    frame();
    for (i = 0; i < st.nbinds; i++)
        if (!strcmp(st.binds[i]->key, name))
            return ID_BIND + i;
    fprintf(stderr, "CHECK failed: no binding for %s\n", name);
    lt_failures++;
    return ID_NONE;
}

static void a_key_takes_the_next_one_pressed(void)
{
    start();
    PRESS(ID_NAV + PAGE_CONTROLS);
    PRESS(binding("b"));
    CHECK_HAS(page_text(), "B Press a");
    key(SDLK_k);
    CHECK_STR(ini("keyboard", "b"), "K");
    CHECK_HAS(page_text(), "B K");
    key(SDLK_m); /* pressed after: not taken */
    CHECK_STR(ini("keyboard", "a"), "Z");
    CHECK_STR(ini("keyboard", "b"), "K");
    PRESS(binding("dpad_up"));
    key(SDLK_LSHIFT);
    CHECK_STR(ini("keyboard", "dpad_up"), "Left Shift");
    PRESS(binding("y"));
    key(SDLK_RETURN); /* Enter too is a key to pick */
    CHECK_STR(ini("keyboard", "y"), "Return");

    /* Escape, or a click elsewhere, leaves it as it was. */
    PRESS(binding("x"));
    key(SDLK_ESCAPE);
    CHECK_STR(ini("keyboard", "x"), "C");
    CHECK_INT(st.page, PAGE_CONTROLS);
    CHECK_HAS(page_text(), "X C");
    PRESS(binding("x"));
    PRESS(ID_TAB_KEYS);
    key(SDLK_n);
    CHECK_STR(ini("keyboard", "x"), "C");
}

/* The menu's choice, by what it says. */
static int pad_choice(const char *label)
{
    int i;

    for (i = 0; i < N(c_pad); i++)
        if (!strcmp(c_pad[i].label, label))
            return ID_OPTION + i;
    return ID_NONE;
}

static void a_pad_button_takes_a_choice(void)
{
    start();
    PRESS(ID_NAV + PAGE_CONTROLS);
    PRESS(ID_TAB_PAD);
    PRESS(binding("a"));
    PRESS(pad_choice("RB"));
    CHECK_STR(ini("controller", "a"), "rightshoulder");
    CHECK_HAS(page_text(), "A RB");
    PRESS(binding("a"));
    key(SDLK_ESCAPE);
    CHECK_STR(ini("controller", "a"), "rightshoulder");
    PRESS(binding("start"));
    PRESS(pad_choice("(none)"));
    CHECK_STR(ini("controller", "start"), "");
    CHECK_HAS(page_text(), "Start (none)");
    CHECK_STR(ini("keyboard", "a"), "Z");
}

/* Reset asks first, and only its own tab goes back. */
static void reset_puts_one_tab_back(void)
{
    start();
    gdl_setting_save("GDL_KEY_B", "K");
    gdl_setting_save("GDL_KEY_START", "Space");
    gdl_setting_save("GDL_BUTTON_A", "b");
    PRESS(ID_NAV + PAGE_CONTROLS);
    PRESS(ID_RESET_BINDS);
    CHECK_HAS(page_text(), "Reset the keys?");
    CHECK_STR(ini("keyboard", "b"), "K");
    PRESS(ID_MODAL_NO);
    CHECK_STR(ini("keyboard", "b"), "K");
    PRESS(ID_RESET_BINDS);
    PRESS(ID_MODAL_YES);
    CHECK_STR(ini("keyboard", "b"), "X");
    CHECK_STR(ini("keyboard", "start"), "Return");
    CHECK_STR(ini("controller", "a"), "b");
    CHECK_HAS(page_text(), "Keys are back to their defaults.");
    gdl_setting_save("GDL_KEY_B", "K");
    PRESS(ID_TAB_PAD);
    PRESS(ID_RESET_BINDS);
    CHECK_HAS(page_text(), "Reset the controller?");
    PRESS(ID_MODAL_YES);
    CHECK_STR(ini("controller", "a"), "a");
    CHECK_STR(ini("keyboard", "b"), "K");
}

/* ---- the settings file and the folders ---- */

static void a_settings_file_that_cannot_be_written(void)
{
    start();
    PRESS(ID_NAV + PAGE_GRAPHICS);
    /* What gdl.ini is written through can't be made. */
    lt_mkdirs(lt_path("user/gdl.ini.tmp"));
    choose(ROW_VOLUME, 5);
    CHECK_HAS(page_text(), "The settings file couldn't be written.");
    CHECK_STR(ini("audio", "volume"), "100");
    PRESS(ID_MODAL_NO);
    PRESS(ID_NAV + PAGE_CONTROLS);
    PRESS(binding("b"));
    key(SDLK_k);
    CHECK_HAS(page_text(), "The settings file couldn't be written.");
    lt_remove(lt_path("user/gdl.ini.tmp"));
    PRESS(ID_MODAL_NO);
    PRESS(binding("b"));
    key(SDLK_k);
    CHECK(!st.modal);
    CHECK_STR(ini("keyboard", "b"), "K");
}

static void folders_open(void)
{
    size_t n;

    start();
    PRESS(ID_NAV + PAGE_GRAPHICS);
    PRESS(ID_OPEN_FOLDER);
    CHECK_HAS(world.opened, "file:///");
    CHECK_HAS(world.opened, lt_path("user/"));
    n = strlen(world.opened);
    CHECK(n > 0 && world.opened[n - 1] == '/'); /* the folder, not the file */
    world.open_fails = 1;
    PRESS(ID_OPEN_FOLDER);
    CHECK_HAS(page_text(), "The settings folder couldn't be opened.");

    start();
    PRESS(ID_SAVES_FOLDER);
    CHECK_STR(world.opened, "file:///games/player/saves");
    world.open_fails = 1;
    PRESS(ID_SAVES_FOLDER);
    CHECK_HAS(page_text(), "The saves folder couldn't be opened.");
}

static void portable_mode(void)
{
    const char *text;

    start();
    PRESS(ID_NAV + PAGE_GRAPHICS);
    CHECK_HAS(page_text(), "Keep files with the game");
    PRESS(ID_PORTABLE);
    text = page_text();
    CHECK_HAS(text, "move to a user-data folder next to the game, in E:/Legacy Unbound");
    CHECK_INT(world.portable_sets, 0);
    PRESS(ID_MODAL_NO);
    CHECK_INT(world.portable_sets, 0);
    PRESS(ID_PORTABLE);
    PRESS(ID_MODAL_YES);
    CHECK_INT(world.portable_sets, 1);
    CHECK_INT(world.portable, 1);
    CHECK_HAS(page_text(), "Portable mode is on " PORTABLE_DONE);
    PRESS(ID_MODAL_NO);
    CHECK_HAS(page_text(), "Use the user folder");
    PRESS(ID_PORTABLE);
    CHECK_HAS(page_text(), "go back to your user folder");
    PRESS(ID_MODAL_YES);
    CHECK_INT(world.portable, 0);
    CHECK_HAS(page_text(), "Portable mode is off " PORTABLE_DONE);

    PRESS(ID_MODAL_NO);
    world.portable_fails = 1;
    PRESS(ID_PORTABLE);
    PRESS(ID_MODAL_YES);
    CHECK_HAS(page_text(), "Nothing was changed " PORTABLE_ERROR);
    CHECK_INT(world.portable, 0);

    /* GDL_USER_DIR from outside wins: nothing to switch. */
    start();
    world.portable_locked = 1;
    PRESS(ID_NAV + PAGE_GRAPHICS);
    PRESS(ID_PORTABLE);
    CHECK_HAS(page_text(), "GDL_USER_DIR is set");
    key(SDLK_RETURN);
    CHECK_INT(world.portable_sets, 0);
}

/* ---- updates ---- */

/* The check at start found v1.2.0, with these notes (Markdown). */
static void offer(const char *notes)
{
    start();
    upd.state = LU_AVAILABLE;
    snprintf(upd.version, sizeof upd.version, "1.2.0");
    snprintf(upd.rel.page, sizeof upd.rel.page, "https://example.com/releases/v1.2.0");
    if (notes)
        gdl_release_notes(notes, upd.rel.notes, sizeof upd.rel.notes);
    upd_poll();
}

#define NOTES "- **Online:** rooms keep their code.\n"

static void an_update_is_a_choice(void)
{
    const char *text;

    offer(NOTES);
    CHECK_HAS(page_text(), "Update available: v1.2.0");
    PRESS(ID_UPDATE);
    text = page_text();
    CHECK_HAS(text, "Update to v1.2.0?");
    CHECK_HAS(text, "Online: rooms keep their code.");
    CHECK_HAS(text, "Your saves and settings are not touched.");
    PRESS(ID_MODAL_NO);
    CHECK(!st.modal);
    upd_poll();
    CHECK_INT(world.applies + world.restarts + world.opens, 0);
    CHECK_HAS(page_text(), "Update available: v1.2.0");
    PRESS(ID_UPDATE);
    PRESS(ID_MODAL_ALT); /* the release page */
    CHECK_STR(world.opened, "https://example.com/releases/v1.2.0");
    CHECK_INT(world.applies, 0);

    /* Update: once, then the new launcher starts and this one closes. */
    world.apply_ends = LU_APPLYING;
    PRESS(ID_UPDATE);
    PRESS(ID_MODAL_YES);
    CHECK_INT(world.applies, 1);
    upd_poll();
    CHECK_HAS(page_text(), "Updating to v1.2.0 File 1 of 3");
    CHECK_INT(control(ID_UPDATE).id, ID_NONE);
    CHECK(!st.quit);
    upd.state = LU_DONE;
    upd_poll();
    CHECK_INT(world.restarts, 1);
    CHECK(st.quit);
    upd_poll();
    CHECK_INT(world.restarts, 1);
    CHECK_INT(world.applies, 1);

    /* Without notes the question is plain. */
    offer(NULL);
    PRESS(ID_UPDATE);
    CHECK_HAS(page_text(), "Update the launcher?");
    key(SDLK_ESCAPE);
    CHECK_INT(world.applies, 0);
    PRESS(ID_UPDATE);
    key(SDLK_RETURN);
    CHECK_INT(world.applies, 1);
    upd_poll();
    CHECK(st.quit);
}

static void a_failed_update_says_why(void)
{
    offer(NOTES);
    world.apply_ends = LU_FAILED;
    PRESS(ID_UPDATE);
    PRESS(ID_MODAL_YES);
    upd_poll();
    CHECK_HAS(page_text(), "The update didn't finish " APPLY_ERROR);
    CHECK(!st.quit);
    PRESS(ID_MODAL_NO);
    upd_poll();
    CHECK(!st.modal);
    world.apply_ends = LU_DONE;
    world.restart_fails = 1;
    PRESS(ID_UPDATE); /* offered again */
    PRESS(ID_MODAL_YES);
    CHECK_INT(world.applies, 2);
    upd_poll();
    CHECK_HAS(page_text(), RESTART_ERROR);
    CHECK(!st.quit);

    /* No thread for it: nothing started, and the offer is still there. */
    offer(NULL);
    world.no_threads = 1;
    PRESS(ID_UPDATE);
    PRESS(ID_MODAL_YES);
    upd_poll();
    CHECK_INT(world.applies, 0);
    CHECK_HAS(page_text(), "Update available: v1.2.0");

    /* The look at start: no news, and no complaint when it fails. */
    start();
    upd.state = LU_NONE;
    upd_poll();
    CHECK(!strstr(page_text(), "Update"));
    snprintf(upd.err, sizeof upd.err, "no connection");
    upd.state = LU_FAILED;
    upd_poll();
    CHECK(!st.modal);
    CHECK(!strstr(page_text(), "no connection"));
}

/* A build that can't install by itself points at the release page. */
static void updates_elsewhere(void)
{
    offer(NOTES);
    world.notify = 1;
    PRESS(ID_UPDATE);
    CHECK_INT(world.opens, 0);
    CHECK_HAS(page_text(), "Online: rooms keep their code.");
    PRESS(ID_MODAL_YES);
    CHECK_STR(world.opened, "https://example.com/releases/v1.2.0");
    CHECK_INT(world.applies, 0);

    offer(NULL);
    world.notify = 1;
    PRESS(ID_UPDATE);
    CHECK_INT(world.opens, 1);
    CHECK(!st.modal);

    /* Never a page that isn't https, with notes or without. */
    snprintf(upd.rel.page, sizeof upd.rel.page, "http://example.com/releases/v1.2.0");
    world.opens = 0;
    PRESS(ID_UPDATE);
    CHECK_INT(world.opens, 0);
    CHECK_HAS(page_text(), "Get it from the project's releases");
    offer(NOTES);
    snprintf(upd.rel.page, sizeof upd.rel.page, "file:///C:/Windows/notepad.exe");
    PRESS(ID_UPDATE);
    PRESS(ID_MODAL_ALT);
    CHECK_INT(world.opens, 0);
    CHECK_HAS(page_text(), "The release page couldn't be opened.");
}

static void long_notes_scroll(void)
{
    char md[4000];
    size_t n = 0;
    int i;

    for (i = 1; i <= 40; i++)
        n += (size_t)snprintf(md + n, sizeof md - n, "- Change number%d of this release\n", i);
    offer(md);
    PRESS(ID_UPDATE);
    CHECK_HAS(page_text(), "number1 ");
    CHECK(!strstr(page_text(), "number40 "));
    key(SDLK_DOWN);
    CHECK(st.modal_scroll > 0);
    for (i = 0; i < 40; i++)
        key(SDLK_PAGEDOWN);
    CHECK_HAS(page_text(), "number40 ");
    CHECK(!strstr(page_text(), "number1 "));
    CHECK(st.modal_scroll == st.modal_scroll_max && st.modal_scroll_max > 0);
    for (i = 0; i < 40; i++)
        key(SDLK_PAGEUP);
    key(SDLK_UP);
    CHECK_HAS(page_text(), "number1 ");
    key(SDLK_DOWN); /* moves at once, not after 40 more */
    CHECK(!strstr(page_text(), "number1 "));
    CHECK(st.modal && world.applies == 0);

    /* Short ones stay put. */
    offer(NOTES);
    PRESS(ID_UPDATE);
    frame();
    key(SDLK_PAGEDOWN);
    frame();
    CHECK(st.modal_scroll == 0);
}

/* ---- the report, saves and HD textures pages ---- */

static void report_a_problem(void)
{
    SDL_KeyboardEvent k;

    start();
    PRESS(ID_REPORT);
    CHECK_INT(world.report.opens, 1);
    CHECK(st.report_on);
    report_poll();
    CHECK_INT(world.opens, 0);
    /* Sent with the issue form: it opens in the browser, once. */
    report.step = UI_REP_SENT;
    report.github = 1;
    report_poll();
    CHECK_INT(world.opens, 1);
    CHECK_STR(world.opened, report.url_full);
    report_poll();
    CHECK_INT(world.opens, 1);
    memset(&k, 0, sizeof k);
    k.keysym.sym = SDLK_ESCAPE;
    world.report.answer = UI_REP_CLOSE;
    report_key(&k);
    CHECK_INT(world.report.buttons, UI_REP_B_BACK);
    CHECK_INT(world.report.closes, 1);
    CHECK(!st.report_on);

    /* Sent without GitHub, nothing opens. */
    start();
    PRESS(ID_REPORT);
    report.step = UI_REP_SENT;
    report_poll();
    CHECK_INT(world.opens, 0);
    world.report.answer = UI_REP_OPEN_URL;
    world.open_fails = 1;
    k.keysym.sym = SDLK_RETURN;
    report_key(&k);
    CHECK_HAS(page_text(), "No browser opened. The link is on the page.");
    report_end();
}

static void saves_pages(void)
{
    static const struct {
        int id, item;
    } b[] = {{ID_SAVES_EXPORT, UI_SAVES_EXPORT}, {ID_SAVES_IMPORT, UI_SAVES_IMPORT},
             {ID_SAVES_RESTORE, UI_SAVES_RESTORE}};
    SDL_Keysym esc = {SDL_SCANCODE_ESCAPE, SDLK_ESCAPE};
    int i;

    for (i = 0; i < N(b); i++) {
        start();
        PRESS(b[i].id);
        CHECK_INT(world.saves.opens, 1);
        CHECK_INT(world.saves.item, b[i].item);
        CHECK(st.saves_on);
        world.saves.answer = UI_SAVES_CLOSE;
        saves_key(&esc);
        CHECK_INT(world.saves.buttons, UI_SAVES_B_BACK);
        CHECK_INT(world.saves.closes, 1);
        CHECK(!st.saves_on);
    }
}

/* One click on Make HD textures: the upscaler first, then the pack, then
 * the game uses it. */
static void hd_textures_in_one_click(void)
{
    start();
    world.has_disc = 0;
    PRESS(ID_NAV + PAGE_HD);
    PRESS(ID_HD_BUILD_PC);
    CHECK_INT(world.picks, 1);
    CHECK_INT(world.fetches + world.builds, 0);

    start();
    gdl_setting_save("GDL_HD_TEXTURES", "off");
    PRESS(ID_NAV + PAGE_HD);
    PRESS(ID_HD_BUILD_PC);
    CHECK_INT(world.fetches, 1);
    CHECK_INT(world.builds, 0);
    frame();
    CHECK_INT(world.builds, 1);
    CHECK_HAS(page_text(), "100 textures at 4x");
    CHECK_STR(ini("video", "hd_textures"), "auto");
    PRESS(ID_MODAL_NO);
    PRESS(ID_HD_USE);
    PRESS(ID_OPTION + 1);
    CHECK_STR(ini("video", "hd_textures"), "off");
    PRESS(ID_HD_STYLE);
    PRESS(ID_OPTION + 1);
    CHECK_STR(ini("video", "hd_style"), "detailed");
    CHECK_HAS(page_text(), "Detailed applies after you build again.");
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "launcher_gui");
    lt_words_init();
    lt_setenv("GDL_HEADLESS", "0");
    lt_setenv("GDL_CONFIG", NULL);
    lt_setenv("GDL_UPDATE_TEST_APPLY", NULL);
    lt_setenv("GDL_USER_DIR", lt_path("user"));
    CHECK(ui_font_init() == 0);
    getting_around();
    play_starts_the_game_once();
    play_that_fails_says_why();
    play_asks_for_the_disc();
    a_wrong_disc_is_explained();
    the_video_part_is_no_game();
    no_file_window();
    dropping_game_files();
    invite_links_open_their_room();
    escape_goes_back_and_never_says_yes();
    a_click_beside_a_menu_only_closes_it();
    a_dialog_holds_the_page_behind_it();
    every_graphics_choice_is_kept();
    rows_that_do_not_matter();
    resolutions_suit_the_screen();
    settings_for_this_pc();
    the_card_leaves_room_for_the_screen();
    a_key_takes_the_next_one_pressed();
    a_pad_button_takes_a_choice();
    reset_puts_one_tab_back();
    a_settings_file_that_cannot_be_written();
    folders_open();
    portable_mode();
    an_update_is_a_choice();
    a_failed_update_says_why();
    updates_elsewhere();
    long_notes_scroll();
    report_a_problem();
    saves_pages();
    hd_textures_in_one_click();
    return lt_end("launcher_gui");
}
