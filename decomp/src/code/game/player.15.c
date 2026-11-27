/* code\game\player.c, fifteenth part: 0x6A030-0x6A187 (_activate_player). */
#include "game/player.h"
#include "game/glue.h"
#include "game/gamemain.h"
#include "shared/enemy.h"
#include "shared/gdl_int.h"

extern int ExitState;

int other_players_next_level(int me);
void del_player_blits(int plyr);
void LoadPlyrData(int index, int alttype, int doresolve);
void load_player_geo(int plyr);
void PlayerAddPowerup(struct player *pp, int type, float value, int properties,
                      float duration);
void add_target(struct OBJGRP *objgrp);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

int activate_player(int plyr)
{
    struct player *p = &players[plyr];
    int *q;
    int eos;
    struct enemy *e;
    int i;

    p->state = 1;
    p->next_level = other_players_next_level(plyr);
    del_player_blits(plyr);
    LoadPlyrData(plyr, players[plyr].alttype, 1);
    if (game_mode != 0x4010)
        return 1;
    load_player_geo(plyr);
    if (!start_of_stage)
        PlayerAddPowerup(p, 9, 0, 4, 5.0f);
    i = NumEnemies;
    if (i > 0) {
        e = enemies;
        do {
            e->skip_itemcol = 0;
            e++;
        } while (--i);
    }
    eos = end_of_stage;
    if (eos || ExitState >= 10 || game_mode == 0x4016) {
        for (q = &players[0].next_level; (intptr_t)q < (intptr_t)&players[4].next_level;
             q = (int *)((char *)q + sizeof(struct player))) {
            int st = *(int *)((char *)q - 0x8AC);
            if (eos || st == 5) {
                if (st == 4 || st == 5)
                    p->next_level = *q;
                p->state = 5;
            }
        }
    }
    if (ExitState >= 10 || game_mode == 0x400B || game_mode == 0x400D)
        MBTreeSetFlags(players[plyr].objgrp.node, 2, 0);
    else
        add_target(&p->objgrp);
    PlayerControl[plyr].edges &= ~0x40000;
    return 1;
}
