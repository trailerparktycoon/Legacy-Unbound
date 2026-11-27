/* code\game\tower.c, third unit: PlayerGiveCrystal to PlayerGiveGargItem
 * (0x860D0-0x86710). */
#include "shared/player.h"

extern int MAX_CRYSTALS[9];
extern int max_garg_items[3];
extern char *player_sumner_desc;
extern int lbl_00BD4C00;            /* current world */

/* Gives crystal idx to player pidx (all four for pidx < 0) and shows it;
 * in the tower (world 13) the saved copy counts it too. */
void PlayerGiveCrystal(int pidx, int idx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state == 1 || pl->state == 4) {
            short *c = &pl->save.stuff[pl->alttype].crystals[idx];
            short n = *c;
            int m = n;
            if (m >= 0 && m < MAX_CRYSTALS[idx]) {
                *c = n + 1;
                if (lbl_00BD4C00 == 13)
                    pl->save_backup.stuff[pl->alttype].crystals[idx]++;
            }
            pl->show_crystal_idx = idx;
            pl->show_crystal_time = 3.0f;
        }
    }
}

/* Player pidx's count of crystal idx for its class (all of them once the
 * count goes negative). */
int PlayerNumCrystals(int pidx, int idx)
{
    struct player *pl = &players[pidx];
    int n;

    n = pl->save.stuff[pl->alttype].crystals[idx];
    if (n < 0)
        n = MAX_CRYSTALS[idx];
    return n;
}

/* Some player in play has every crystal idx (Sumner counts as having
 * them). */
int AnyPlayerHasAllCrystals(int idx)
{
    int max;
    int i;

    max = 0;
    for (i = 0; i < 4; i++) {
        if (players[i].state) {
            struct player *pl = &players[i];
            int n;
            if (pl->hidden == player_sumner_desc)
                return 1;
            n = pl->save.stuff[pl->alttype].crystals[idx];
            if (n < 0 || n == MAX_CRYSTALS[idx])
                return 1;
            if (max <= n)
                max = n;
        }
    }
    return max >= MAX_CRYSTALS[idx];
}

/* As PlayerGiveCrystal, for gargoyle item idx (shown as 0x100 + idx). */
void PlayerGiveGargItem(int pidx, int idx)
{
    int i;
    int first;
    int last;

    if (pidx < 0) {
        first = 0;
        last = 3;
    } else {
        first = pidx;
        last = pidx;
    }
    for (i = first; i <= last; i++) {
        struct player *pl = &players[i];
        if (pl->state == 1 || pl->state == 4) {
            short *c = &pl->save.stuff[pl->alttype].garg_items[idx];
            short n = *c;
            int m = n;
            if (m >= 0 && m < max_garg_items[idx]) {
                *c = n + 1;
                if (lbl_00BD4C00 == 13)
                    pl->save_backup.stuff[pl->alttype].garg_items[idx]++;
            }
            pl->show_crystal_idx = idx + 0x100;
            pl->show_crystal_time = 3.0f;
        }
    }
}
