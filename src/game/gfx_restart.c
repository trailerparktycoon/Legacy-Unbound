/* "Restart now" on Options > Graphics (docs/pc-settings.md): Frame Rate
 * and HD Textures apply when the game starts, and this line starts it
 * again, so nobody has to quit and reopen it or, on Android, close the app
 * in Recents (home and back keep the same game running).
 *
 * What the page decides about the line is here, apart from its drawing
 * (gfx_menu.c), so tests/test_gfx_restart.c runs it without the game. The
 * restart itself is net_title.c's gdl_game_restart. */
#include "gfx_restart.h"

#include <stddef.h>
#include <stdlib.h>

#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_video_options.h"

/* The game's font: letters, digits, '/', '.', ',' and brackets. */
const char gdl_gfx_note_applies[] = "Applies when the game restarts";
const char gdl_gfx_note_title[] = "Restart from the title screen to apply";

void (*gdl_gfx_restart_hook)(void);

static int title;

void gdl_gfx_restart_open(int from_title)
{
    title = from_title;
}

/* The title screen's page can start the game again now. A headless run
 * offers it only to its check (GDL_GFX_RESTART_TEST, net_title.c). */
static int can(void)
{
    const char *test = getenv("GDL_GFX_RESTART_TEST");

    return gdl_gfx_restart_hook != NULL && (!gdl_config.headless || (test && *test)) && !gdl_net_active();
}

int gdl_gfx_restart_shown(void)
{
    int i, n = gdl_video_option_count();

    if (!title || !can())
        return 0;
    for (i = 0; i < n; i++)
        if (gdl_video_option_pending(i))
            return 1;
    return 0;
}

int gdl_gfx_restart_choice(int choice, int n, int shown)
{
    int last = n - (shown ? 0 : 1);

    if (choice > last)
        choice = last;
    return choice < 0 ? 0 : choice;
}

int gdl_gfx_restart_press(int res, int choice, int n)
{
    if (choice < n)
        return 0;
    if (res == GDL_GFX_RESTART_ARG && gdl_gfx_restart_shown()) {
        /* Each step is in gdl.ini already; this writes any that couldn't be. */
        gdl_video_options_close();
        gdl_gfx_restart_hook();
        /* Still here: it couldn't, so the line isn't offered again. */
        gdl_gfx_restart_hook = NULL;
    }
    return res == GDL_GFX_RESTART_ARG || res == 3 || res == 4;
}

const char *gdl_gfx_restart_note(void)
{
    /* In a session the title screen's page can't either, but leaving the
     * session starts the game again (net_title.c). */
    return !title && can() ? gdl_gfx_note_title : gdl_gfx_note_applies;
}
