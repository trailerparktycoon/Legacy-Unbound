/* session: one console of a netplay session, with a small game in place of
 * the real one, so whole sessions run without the game's files. The
 * network code, the saves and the pads are the game's own (net.c,
 * savestore.c, pad.c). tools/scripts/net_rejoin.py starts several of these,
 * stops some and starts others, and compares what they wrote.
 *
 * The game: each player loads one of its characters (A), plays with it, and
 * saves it (B). Its state takes in every frame's players and pads and all
 * that is read from the saves, so two consoles whose saves differ part at
 * the first read. A new player's saves are read in its first frame.
 *
 * Settings, besides the game's own (GDL_NET, GDL_NET_ADDRESS, ...):
 *   SESSION_NAME    this console's characters' name, made when it has none
 *   SESSION_CHARS   how many of them (3)
 *   SESSION_FRAMES  frames to play (1000)
 *   SESSION_MS      ms a frame takes, once it isn't catching up (3)
 *   SESSION_STATES  the file for the state at every 10th frame
 *   SESSION_LOAD    frame:ms, a load that long before that frame
 *   SESSION_CLOCK   how fast net.c's clock runs, in percent (100): one
 *                   console notices a silent host before the others do */
#undef SDL_GetPerformanceCounter /* session_counter in net.c only (CMakeLists.txt) */
#include "xdk/xapi.h"

#include "../savestore.h"
#include "gdl_net.h"
#include "gdl_platform.h"

#include <SDL.h>

#include "check.h"
#include "testfs.h"

extern int gdl_net_catching_up; /* net.c */

#define SEATS 4
#define PRESSED(pad, k) ((pad).analog[k] > 64) /* 0 A, 1 B */

static uint64_t state = 14695981039346656037ull;
static struct {
    int in, has;
    int here; /* the player is this console's, from this frame on */
    unsigned char body[GDL_CHAR_SIZE];
} pl[SEATS];
static int saved_gold[GDL_CHAR_SLOTS]; /* this console's player's last save by slot, -1 none */
static const char *my_name;
static FILE *states;
static unsigned frames;

/* net.c's clock here: a microsecond later at every look, as it may be at
 * any time, so what counts on two looks agreeing fails every time. */
Uint64 session_counter(void)
{
    static Uint64 start, looks, percent, us;
    Uint64 now = SDL_GetPerformanceCounter();

    if (!start) {
        const char *v = getenv("SESSION_CLOCK");
        start = now;
        percent = v ? (Uint64)atoi(v) : 100;
        us = SDL_GetPerformanceFrequency() / 1000000u;
    }
    return start + (now - start) / 100u * percent + ++looks * (us ? us : 1);
}

static void mix(const void *p, size_t n)
{
    const unsigned char *b = (const unsigned char *)p;
    for (size_t i = 0; i < n; i++)
        state = (state ^ b[i]) * 1099511628211ull;
}

static uint64_t state_hash(void)
{
    return state;
}

static int gold(const unsigned char *s)
{
    return s[0x350 + 0x30] | s[0x350 + 0x31] << 8;
}

static void gold_set(unsigned char *s, int g)
{
    s[0x350 + 0x30] = (unsigned char)g; /* class 0's gold */
    s[0x350 + 0x31] = (unsigned char)(g >> 8);
}

/* The game's saves, as it makes, finds and loads them (test_store.c). */
static void game_save(int slot, const unsigned char *data)
{
    WCHAR name[2] = {(WCHAR)('0' + slot), 0};
    char path[MAX_PATH], file[MAX_PATH];
    XCALCSIG_SIGNATURE sig;
    DWORD put;
    HANDLE h, c;

    XDeleteSaveGame("U:\\", name);
    CHECK_EQ(XCreateSaveGame("U:\\", name, CREATE_NEW, 0, path, MAX_PATH), ERROR_SUCCESS);
    c = XCalculateSignatureBegin(0);
    XCalculateSignatureUpdate(c, data, GDL_CHAR_SIZE);
    XCalculateSignatureEnd(c, &sig);
    snprintf(file, sizeof(file), "%sGame.xsv", path);
    h = CreateFileA(file, GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_ALWAYS, 0x10000080, NULL);
    CHECK(h != INVALID_HANDLE_VALUE);
    CHECK(WriteFile(h, &sig, 20, &put, NULL) && put == 20);
    CHECK(WriteFile(h, data, GDL_CHAR_SIZE, &put, NULL) && put == GDL_CHAR_SIZE);
    CloseHandle(h);
}

static int game_list(void)
{
    XGAME_FIND_DATA fd;
    HANDLE find = XFindFirstSaveGame("U:\\", &fd);
    int mask = 0;

    if (find == INVALID_HANDLE_VALUE)
        return 0;
    do {
        size_t n = strlen(fd.szSaveGameDirectory);
        int slot = fd.szSaveGameDirectory[n - 2] - '0';
        if (fd.szSaveGameDirectory[n - 3] == '3' && slot >= 0 && slot < GDL_CHAR_SLOTS)
            mask |= 1 << slot;
    } while (XFindNextSaveGame(find, &fd));
    XFindClose(find);
    return mask;
}

static int game_load(int slot, unsigned char *data)
{
    char file[64];
    DWORD got;
    HANDLE h;
    int ok;

    snprintf(file, sizeof(file), "U:\\0000000000%X\\Game.xsv", slot + '0');
    h = CreateFileA(file, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0x08000080, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    ok = SetFilePointer(h, 20, NULL, FILE_BEGIN) == 20 && ReadFile(h, data, GDL_CHAR_SIZE, &got, NULL) &&
         got == GDL_CHAR_SIZE;
    CloseHandle(h);
    return ok;
}

/* This console's disk against what its player saved, and no one else's
 * character on it. */
static void disk_check(void)
{
    static unsigned char xsv[20 + GDL_CHAR_SIZE];
    const char *dir = getenv("GDL_USER_DIR");
    char path[GDL_PATH_MAX];

    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        FILE *f;
        int have;
        snprintf(path, sizeof(path), "%s/U/0000000000%X/Game.xsv", dir ? dir : ".", s + '0');
        f = fopen(path, "rb");
        have = f && fread(xsv, 1, sizeof(xsv), f) == sizeof(xsv);
        if (f)
            fclose(f);
        if (have && strncmp((const char *)xsv + 20, my_name, strlen(my_name)) != 0)
            printf("session: disk BAD: slot %d holds another player's character %.8s\n", s, (const char *)xsv + 20);
        else if (saved_gold[s] >= 0 && (!have || gold(xsv + 20) != saved_gold[s]))
            printf("session: disk BAD: slot %d was saved with %d gold, the disk has %d\n", s, saved_gold[s],
                   have ? gold(xsv + 20) : -1);
        else if (have)
            printf("session: disk ok: slot %d %.8s %d%s\n", s, (const char *)xsv + 20, gold(xsv + 20),
                   saved_gold[s] >= 0 ? " (saved in this session)" : "");
    }
}

static void on_title(int code, const char *next)
{
    printf("session: over at frame %u, code %d, next %s\n", (unsigned)gdl_clock_frame(), code, next ? next : "-");
    disk_check();
    if (states)
        fclose(states);
    states = NULL;
    fflush(stdout);
    exit(code);
}

static void on_end(const char *title, const char *line)
{
    printf("session: shows \"%s\": %s\n", title, line);
}

/* A press now and then, on whatever seat this console has. */
static void pads(void)
{
    static char text[1 << 19];
    size_t at = 0;
    unsigned r = 5381;

    for (const char *c = my_name; *c; c++)
        r = r * 33u + (unsigned char)*c;
    for (unsigned f = 4; f < 20000 && at + 256 < sizeof(text); f += 4) {
        const char *what;
        r = r * 1103515245u + 12345u;
        what = (r >> 16) % 3 == 0 ? "A" : (r >> 16) % 3 == 1 ? "B" : "NONE";
        for (int p = 0; p < SEATS; p++)
            at += (size_t)snprintf(text + at, sizeof(text) - at, "%u %d %s\n", f, p, what);
    }
    CHECK_EQ(gdl_pad_script_load(text, "session"), 0);
}

static void player_frame(int i, unsigned n)
{
    GdlNetPad pad;
    int now = gdl_net_port_connected(i) != 0, slot;

    if (!now && !pl[i].in)
        return;
    gdl_store_view(i);
    if (now && !pl[i].in) {
        int list = game_list();
        pl[i].has = 0;
        pl[i].here = i == gdl_net_local_port() && !gdl_net_catching_up;
        mix(&list, sizeof(list));
        for (int s = 0; s < GDL_CHAR_SLOTS; s++)
            if (game_load(s, pl[i].body))
                mix(pl[i].body, GDL_CHAR_SIZE);
        printf("session: frame %u: player %d starts, saves %02X%s\n", n, i + 1, (unsigned)list,
               pl[i].here ? ", this console's" : "");
    } else if (!now) {
        printf("session: frame %u: player %d is out\n", n, i + 1);
        pl[i].here = 0;
    }
    pl[i].in = now;
    mix(&now, sizeof(now));
    gdl_net_port_state(i, &pad);
    mix(&pad, sizeof(pad));
    slot = (int)(state >> 20 & 7);
    if (now && PRESSED(pad, 0)) {
        static unsigned char got[GDL_CHAR_SIZE];
        if (game_load(slot, got)) {
            memcpy(pl[i].body, got, sizeof(got));
            pl[i].has = 1;
            mix(got, sizeof(got));
        }
    } else if (now && PRESSED(pad, 1) && pl[i].has) {
        gold_set(pl[i].body, (gold(pl[i].body) + 1 + (int)(state & 63)) & 0xFFFF);
        game_save(slot, pl[i].body);
        if (pl[i].here)
            saved_gold[slot] = gold(pl[i].body);
        mix(&slot, sizeof(slot));
    }
    gdl_store_view(-1);
}

int main(void)
{
    const char *v = getenv("SESSION_LOAD");
    unsigned ms, load_at = 0, load_ms = 0;

#ifdef _WIN32
    setvbuf(stdout, NULL, _IONBF, 0); /* no line buffering there; net_rejoin.py waits for lines */
#else
    setvbuf(stdout, NULL, _IOLBF, 0);
#endif
    gdl_config_load();
    gdl_clock_init(1);
    my_name = getenv("SESSION_NAME") ? getenv("SESSION_NAME") : "PLAYER";
    frames = (unsigned)atoi(getenv("SESSION_FRAMES") ? getenv("SESSION_FRAMES") : "1000");
    ms = (unsigned)atoi(getenv("SESSION_MS") ? getenv("SESSION_MS") : "3");
    if (v && sscanf(v, "%u:%u", &load_at, &load_ms) != 2)
        load_at = 0;
    if (!game_list())
        for (int s = 0; s < atoi(getenv("SESSION_CHARS") ? getenv("SESSION_CHARS") : "3"); s++) {
            static unsigned char c[GDL_CHAR_SIZE];
            memcpy(c, my_name, strlen(my_name) < 8 ? strlen(my_name) : 8);
            gold_set(c, 100 * (s + 1));
            game_save(s, c);
        }
    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        saved_gold[s] = -1;
    pads();
    gdl_net_hash = state_hash;
    gdl_net_title_hook = on_title;
    gdl_net_end_hook = on_end;
    if (gdl_net_start() != 0 || !gdl_net_active()) {
        printf("session: none\n");
        return 2;
    }
    if (getenv("SESSION_STATES"))
        states = fopen(getenv("SESSION_STATES"), "w");
    for (unsigned n = 0;; n++) {
        if (load_at && n == load_at)
            SDL_Delay(load_ms);
        gdl_net_frame();
        for (int i = 0; i < SEATS; i++)
            player_frame(i, n);
        if (states && n % 10 == 0 && n <= frames)
            fprintf(states, "%u %016llx\n", n, (unsigned long long)state);
        /* The others may still need this console's last pads. */
        if (n == frames) {
            printf("session: played %u frames\n", n);
            disk_check();
            if (states)
                fflush(states);
        }
        if (n == frames + 100)
            break;
        gdl_clock_advance_frame();
        if (!gdl_net_catching_up)
            SDL_Delay(ms);
    }
    return check_result("xapi_session");
}
