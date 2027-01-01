/* The game's reading of its options at its start (check_prefs_loaded), as
 * game_saves.c. */
#include <string.h> /* first: MSVC refuses it after memcard.h's own strncpy */

#include "xapi_names.h"

#include "src/code/game/memcard.10.c"

#include "game_saves.h"

int lbl_00136294;
char lbl_0011F858[] = "T:\\GameOptions.opt";

/* src/game/prefs_save.c watches the options from here on. */
void gdl_game_prefs_loaded(void)
{
}

void game_load_options(void *prefs)
{
    check_prefs_loaded(0, 0);
    memcpy(prefs, &GamePrefs, sizeof GamePrefs);
}
