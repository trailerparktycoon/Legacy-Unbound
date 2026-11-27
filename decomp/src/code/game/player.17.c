/* code\game\player.c, seventeenth part: 0x6B330-0x6B46F (_change_player,
 * _PlayerLoadSaveFile). */
#include "game/player.h"
#include "game/glue.h"

extern char *player_sumner_desc;

void player_store_in_save(struct player *p);
void player_get_from_save(struct player *p, int alt);
void LoadPlyrData(int index, int alttype, int doresolve);
void remove_player_geo(int plyr);
void load_player_geo(int plyr);
int XBOX_LoadGauntletPlayer(struct P_SAVE *saveInfo, int saveSlotNum);
int check_prefs_loaded(int port, int slot);
void OptionsSetup(void);

void change_player(int plyr, int alt)
{
    struct player *p = &players[plyr];

    player_store_in_save(p);
    if (alt == 16) {
        p->hidden = player_sumner_desc;
        alt = 2;
    } else {
        p->hidden = 0;
    }
    p->alttype = alt;
    p->type = alt;
    if (alt >= 8)
        p->type = alt - 8;
    LoadPlyrData(plyr, alt, 0);
    player_get_from_save(p, alt);
    if (game_mode == 0x4010 || game_mode == 0x400B) {
        if (players[plyr].objgrp.node) {
            remove_player_geo(plyr);
            load_player_geo(plyr);
        }
    }
}

int PlayerLoadSaveFile(int plyr, int slot)
{
    struct player *p = &players[plyr];
    int r;

    p->save_file = slot;
    r = XBOX_LoadGauntletPlayer(&p->save, slot) != 0;
    if (r && check_prefs_loaded(p->port, p->slot))
        OptionsSetup();
    player_get_from_save(p, -1);
    p->save.saved = 1;
    p->save_backup = p->save;
    {
        int i;
        for (i = 0; i < 256; i++)
            p->save.help_disp[i] &= 0xF0;
    }
    change_player(plyr, p->alttype);
    return r;
}
