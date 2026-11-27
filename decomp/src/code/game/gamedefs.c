/* code\game\gamedefs.c. Covers 0x46350-0x46410 (default_options to
 * SetNumPlayers). load_options and save_options are empty and were folded
 * by /OPT:ICF, so they are left out. */
#include "shared/gamedefs.h"

void init_prefs(void);

void default_options(void)
{
    Options.no_damage = 0;
    Options.unlimited = 0;
    Options.gen_active = 3;
    Options.fly = 0;
    Options.showfps = 1;
    Options.showpos = 0;
    Options.players = 0;
    Options.items = 0;
    Options.showcam = 0;
    Options.startwave = 0x200;
    Options.testai = 0;
    Options.skip = 0;
    init_prefs();
}

void SetNumPlayers(int nplayers, int gameplayers, int liveplayers)
{
    NumActivePlayers = nplayers;
    if (gameplayers < 0)
        NumInGamePlayers = 0;
    else if (gameplayers > 4)
        NumInGamePlayers = 4;
    else
        NumInGamePlayers = gameplayers;
    if (Options.players == 0)
        NumVirtualPlayers = nplayers;
    else
        NumVirtualPlayers = Options.players;
    NumLivePlayers = liveplayers;
}
