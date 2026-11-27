/* code\game\player.c, eighth part, second unit: 0x66190-0x66200
 * (_player_save_controls). _clear_player (0x66200) is non-matching
 * (player.8d.c compiles it, this unit drops it): the compiler
 * hoists the constant-3 and constant-2 potion stores above the zero stores
 * (the original stores zeros through esi first) whatever order the source
 * writes them in. */
#include "game/player.h"

extern int lbl_00136240;                         /* all exits open */

void set_player_default_atts(struct player *pp);
void *memset(void *p, int c, unsigned int n);

void player_save_controls(int plyr)
{
    struct player *pp = &players[plyr];

    pp->save.control_scheme = PlayerControl[plyr].scheme;
    pp->save.control_rumble = PlayerControl[plyr].rumble;
    pp->save.control_autoattack = PlayerControl[plyr].autoattack;
    pp->save.control_autoaim = PlayerControl[plyr].autoaim;
    pp->save_backup.control_scheme = pp->save.control_scheme;
    pp->save_backup.control_rumble = pp->save.control_rumble;
    pp->save_backup.control_autoattack = pp->save.control_autoattack;
    pp->save_backup.control_autoaim = pp->save.control_autoaim;
}


void clear_player(int plyr, int full)
{
    struct player *pp = &players[plyr];

    pp->numpotions = 0;
    pp->potion_type[0] = 0;
    pp->potion_type[1] = 1;
    pp->potion_type[4] = 0;
    pp->potion_type[5] = 1;
    pp->potion_type[8] = 0;
    pp->potion_type[3] = 3;
    pp->potion_type[7] = 3;
    pp->gold = lbl_00136240 ? 0x9C4 : 0;
    pp->potion_type[2] = 2;
    pp->potion_type[6] = 2;
    pp->health = 500.0f;
    pp->shards = 0;
    pp->runes = 0;
    pp->port = 0;
    pp->slot = 0;
    pp->cur_file = 0;
    pp->save_file = -1;
    pp->hidden = 0;
    memset(pp->powerups, 0, sizeof(pp->powerups));
    pp->type = 6;
    pp->alttype = 6;
    pp->npowerups = 0;
    pp->atts.special = 0;
    pp->lv = 1;
    pp->exp = 0;
    pp->keys = 0;
    pp->power = 0;
    pp->powcur = 0;
    pp->getname_index = 0;
    pp->has_played = 0;
    if (full) {
        memset(&pp->save, 0, sizeof(pp->save));
        memset(&pp->save_backup, 0, sizeof(pp->save_backup));
        pp->state = 0;
        pp->mstate = 0;
        pp->pmstate = 0;
    }
    set_player_default_atts(pp);
}

