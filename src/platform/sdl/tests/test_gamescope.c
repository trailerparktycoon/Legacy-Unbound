/* gdl_gamescope_from (src/platform/sdl/gamescope.c): Game Mode and the
 * Steam Deck found from the session's variables, Desktop Mode's KDE and a
 * PC not. */
#include "gdl_gamescope.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void check(const char *got, const char *want, const char *what)
{
    int ok = want ? got && strcmp(got, want) == 0 : got == NULL;
    printf("%s: %s (%s)\n", ok ? "ok" : "FAIL", what, got ? got : "none");
    if (!ok)
        failures++;
}

int main(void)
{
    check(gdl_gamescope_from("gamescope", NULL), "gamescope", "Game Mode");
    check(gdl_gamescope_from("gamescope", "1"), "gamescope", "Game Mode on the Deck");
    check(gdl_gamescope_from("KDE", "1"), "Steam Deck", "Desktop Mode, started by Steam on the Deck");
    check(gdl_gamescope_from("KDE", NULL), NULL, "Desktop Mode from a terminal");
    check(gdl_gamescope_from("ubuntu:GNOME", "0"), NULL, "a Linux PC");
    check(gdl_gamescope_from("X-Generic:gamescope", NULL), "gamescope", "gamescope later in the list");
    check(gdl_gamescope_from("gamescope-ish", NULL), NULL, "only the whole word");
    check(gdl_gamescope_from(NULL, NULL), NULL, "nothing set");
    printf(failures ? "platform_gamescope: FAIL\n" : "platform_gamescope: PASS\n");
    return failures != 0;
}
