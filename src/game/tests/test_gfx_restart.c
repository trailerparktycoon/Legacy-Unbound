/* gfx_restart.c: when Options > Graphics has its Restart now line, what a
 * press on it does and where the highlight goes when it leaves. The page
 * here is gfx_menu.c's and do_optmenu's part of that (the entries' count,
 * the highlight, a press) over stubs: three settings, the first and the
 * last applying only when the game starts. */
#include <stdio.h>
#include <string.h>

#include "../gfx_restart.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_video_options.h"

#define N 3

GdlConfig gdl_config;
static int net, value[N], closes, restarts, closed_first;

int gdl_net_active(void)
{
    return net;
}
int gdl_video_option_count(void)
{
    return N;
}
int gdl_video_option_pending(int i)
{
    return (i == 0 || i == N - 1) && value[i];
}
int gdl_video_options_close(void)
{
    closes++;
    return 1;
}
/* The real one doesn't come back; this one is a restart that couldn't. */
static void restart(void)
{
    restarts++;
    closed_first = closes > 0;
}

static int fails;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                                        \
            fails++;                                                                                                   \
        }                                                                                                              \
    } while (0)

/* The page: its highlight and its lines (gfx_menu.c's restart_line). */
static int choice, lines;

static void settle(void)
{
    int shown = gdl_gfx_restart_shown();

    lines = N + shown;
    choice = gdl_gfx_restart_choice(choice, N, shown);
    CHECK(choice >= 0 && choice < lines);
}

static void open_page(int from_title)
{
    gdl_gfx_restart_open(from_title);
    choice = 0;
    settle();
}

enum { UP, DOWN, LEFT, RIGHT, A };

static void press(int b)
{
    int res = b == LEFT ? 3 : b == RIGHT ? 4 : b == A ? (choice < N ? 61 + choice : GDL_GFX_RESTART_ARG) : 1;

    if (b == UP)
        choice = choice ? choice - 1 : lines - 1;
    else if (b == DOWN)
        choice = choice + 1 < lines ? choice + 1 : 0;
    if (!gdl_gfx_restart_press(res, choice, N) && res != 1)
        value[choice] = !value[choice];
    settle();
}

int main(void)
{
    gdl_gfx_restart_hook = restart;

    /* Nothing changed: no line, the note says when a setting applies. */
    open_page(1);
    CHECK(lines == N && !gdl_gfx_restart_shown());
    CHECK(gdl_gfx_restart_note() == gdl_gfx_note_applies);
    /* A setting that applies at once brings none either. */
    press(DOWN);
    press(A);
    CHECK(value[1] && lines == N && choice == 1);

    /* One that needs a restart does; stepped back, the line goes and the
     * highlight stays on the setting. */
    press(UP);
    press(RIGHT);
    CHECK(value[0] && lines == N + 1 && choice == 0);
    press(LEFT);
    CHECK(!value[0] && lines == N && choice == 0);

    /* Two changed: undoing one leaves the line for the other. */
    press(A);
    press(UP);
    CHECK(choice == N); /* up from the first setting: the line, the last */
    press(UP);
    press(RIGHT);
    CHECK(value[0] && value[2] && lines == N + 1 && choice == N - 1);
    press(RIGHT);
    CHECK(value[0] && !value[2] && lines == N + 1);

    /* On the line left and right do nothing, and A saves what isn't yet,
     * then starts the game again. */
    press(DOWN);
    CHECK(choice == N);
    press(LEFT);
    press(RIGHT);
    CHECK(choice == N && value[0] && !value[2] && !closes && !restarts);
    press(A);
    CHECK(closes == 1 && restarts == 1 && closed_first && value[0]);
    /* It came back: it couldn't. The line isn't offered again, and the
     * highlight, which was on it, is on the last setting. */
    CHECK(lines == N && choice == N - 1 && !gdl_gfx_restart_shown());
    CHECK(gdl_gfx_restart_note() == gdl_gfx_note_applies);
    gdl_gfx_restart_hook = restart;

    /* The change is still waiting when the page opens again. */
    open_page(1);
    CHECK(lines == N + 1 && choice == 0);
    /* It can go away under the highlight too (a session began). */
    press(UP);
    CHECK(choice == N);
    net = 1;
    settle();
    CHECK(lines == N && choice == N - 1);
    CHECK(!gdl_gfx_restart_press(GDL_GFX_RESTART_ARG, choice, N) && restarts == 1);
    /* Pressed in the same frame it went: nothing. */
    CHECK(gdl_gfx_restart_press(GDL_GFX_RESTART_ARG, N, N) && restarts == 1);
    /* In a session no page has it; the session's end starts the game again. */
    open_page(1);
    CHECK(lines == N && gdl_gfx_restart_note() == gdl_gfx_note_applies);
    open_page(0);
    CHECK(lines == N && gdl_gfx_restart_note() == gdl_gfx_note_applies);
    net = 0;

    /* In the Tower and in a level the note says where to go instead. */
    open_page(0);
    CHECK(lines == N && gdl_gfx_restart_note() == gdl_gfx_note_title);
    CHECK(gdl_gfx_restart_press(GDL_GFX_RESTART_ARG, N, N) && restarts == 1);

    /* Headless, or where the game can't be started again: never. */
    gdl_config.headless = 1;
    open_page(1);
    CHECK(lines == N);
    open_page(0);
    CHECK(gdl_gfx_restart_note() == gdl_gfx_note_applies);
    gdl_config.headless = 0;
    gdl_gfx_restart_hook = NULL;
    open_page(1);
    CHECK(lines == N);
    open_page(0);
    CHECK(lines == N && gdl_gfx_restart_note() == gdl_gfx_note_applies);

    /* Leaving the page is the page's, from the line too. */
    CHECK(!gdl_gfx_restart_press(-1, N, N) && !gdl_gfx_restart_press(-2, N, N) && !gdl_gfx_restart_press(1, N, N));
    CHECK(gdl_gfx_restart_choice(-1, N, 1) == 0 && gdl_gfx_restart_choice(9, N, 1) == N);

    /* Only what the game's font has (letters and spaces here). */
    {
        const char *notes[] = {gdl_gfx_note_applies, gdl_gfx_note_title};
        int i;
        for (i = 0; i < 2; i++)
            CHECK(strspn(notes[i], "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz ") == strlen(notes[i]));
    }

    printf(fails ? "gfx_restart: %d FAILED\n" : "gfx_restart: ok\n", fails);
    return fails ? 1 : 0;
}
