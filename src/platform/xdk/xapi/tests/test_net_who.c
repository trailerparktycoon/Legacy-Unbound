/* net_who: one console of a LAN session, with nothing but its pads in place
 * of the game, that prints what the game would show: who a frame waits for
 * (gdl_net_notice_hook) and who left or came (gdl_net_player_hook).
 * tests/net_who.py starts several of these and checks what each one says.
 *
 * Settings, besides the game's own (GDL_NET, GDL_NET_ADDRESS, ...):
 *   WHO_STUCK=frame:ms  this console does nothing for that long at that frame
 *   WHO_LIVE=ms         one joining mid-game does nothing for that long once it
 *                       has caught up, before the others get its first pads
 *   WHO_GONE=frame      it is gone at that frame without a word (a power cut)
 *   WHO_MENU=1          a frame waits as out of play with rollback on: not in
 *                       gdl_net_frame but in gdl_net_wait_final */
#include "gdl_net.h"
#include "gdl_platform.h"

#include <SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int gdl_net_catching_up;      /* net.c */
extern int gdl_net_run_ahead;        /* net.c, set by src/game/rollback.c */
void gdl_net_wait_final(uint32_t f); /* net.c, called by it */

static uint64_t state = 1;

/* The machine's own clock, the same in every console here. */
static double secs(void)
{
    return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
}

/* A line of this console's, with the time, so that a failed case's logs side
 * by side show which console stood still, and when. */
static void who(const char *fmt, ...)
{
    char text[200];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    printf("who: %.3f %s\n", secs(), text);
}

static uint64_t state_hash(void)
{
    return state;
}

static void on_notice(const char *text, const char *line)
{
    static char was[160];
    char now[160];

    snprintf(now, sizeof(now), "%s|%s", text, line);
    if (strcmp(now, was) != 0)
        who("shows %s", now);
    memcpy(was, now, sizeof(was));
}

static void on_player(int port, int what)
{
    const char *words = gdl_net_player_words(what);
    who("player %d %s", port + 1, words ? words : "?");
}

static void on_title(int code, const char *next)
{
    who("over, code %d, next %s", code, next ? next : "-");
    fflush(stdout);
    exit(code);
}

int main(void)
{
    unsigned stuck_at = 0, stuck_ms = 0, gone_at = 0, live_ms = 0;
    int menu, behind = 0;
    const char *v;

    setvbuf(stdout, NULL, _IONBF, 0);
    if ((v = getenv("WHO_STUCK")) != NULL && sscanf(v, "%u:%u", &stuck_at, &stuck_ms) != 2)
        return 2;
    if ((v = getenv("WHO_GONE")) != NULL)
        gone_at = (unsigned)atoi(v);
    if ((v = getenv("WHO_LIVE")) != NULL)
        live_ms = (unsigned)atoi(v);
    if ((menu = getenv("WHO_MENU") != NULL) != 0)
        gdl_net_run_ahead = 4;
    gdl_config_load();
    gdl_clock_init(1);
    gdl_net_hash = state_hash;
    gdl_net_notice_hook = on_notice;
    gdl_net_player_hook = on_player;
    gdl_net_title_hook = on_title;
    if (gdl_net_start() != 0 || !gdl_net_active()) {
        who("no session");
        return 2;
    }
    for (unsigned n = 0;; n++) {
        double from = secs(), done;
        if (stuck_at && n == stuck_at)
            SDL_Delay(stuck_ms);
        if (gone_at && n == gone_at)
            _Exit(0); /* no goodbye: atexit's would send one */
        if (n % 50 == 0)
            who("frame %u", n);
        if (behind && !gdl_net_catching_up)
            SDL_Delay(live_ms);
        behind = gdl_net_catching_up;
        gdl_net_frame();
        if (menu)
            gdl_net_wait_final(n);
        done = secs();
        if (done - from > 0.25)
            who("frame %u took %.0f ms", n, (done - from) * 1000);
        for (int i = 0; i < 4; i++) {
            GdlNetPad pad;
            int in = gdl_net_port_connected(i) != 0;
            memset(&pad, 0, sizeof(pad));
            gdl_net_port_state(i, &pad);
            state = (state ^ (unsigned)in ^ pad.buttons) * 1099511628211ull;
        }
        gdl_clock_advance_frame();
        if (!gdl_net_catching_up) /* as the game does: at the same pace it hardly ever would catch up */
            SDL_Delay(3);
        if (secs() - done > 0.25)
            who("this console stood still for %.0f ms after frame %u", (secs() - done) * 1000, n);
    }
}
