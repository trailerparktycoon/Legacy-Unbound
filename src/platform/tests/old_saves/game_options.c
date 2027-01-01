/* The game's writing of its options (MemCardCreateGaunt), as game_saves.c.
 * The PS2 memory card calls in the same unit do nothing on the Xbox: they
 * are src/game/fakelib_folded.c, as in the game. */
#include "xapi_names.h"

#include "src/code/game/memcard.8.c"
#undef printf

#include "game_saves.h"

PREFS GamePrefs;
int lbl_00BEAD90[2];
unsigned char bBackPollPending;
int iBackPollCountdown, iBackPollPort, iBackPollSlot;
void (*pfnIdle)(void);
int backpollCheck_type, backpollCheck_format;
char lbl_0011FB04[1], lbl_0011FB28[1], lbl_0011FB48[1];

int game_save_options(const void *prefs)
{
    memcpy(&GamePrefs, prefs, sizeof GamePrefs);
    return MemCardCreateGaunt(0, 0);
}
