/* code\game\tower.c, fourth unit: PlayerNumGargItems to
 * PlayersSetWaveFinished (0x86710-0x86C40). */
#include "shared/player.h"
#include "shared/gauntworld.h"

extern int LastFinishedWorld;
extern int LastFinishedLevel;
void LoadWorldData(int wave);

extern int max_garg_items[3];
extern char *player_sumner_desc;

int WorldNumLevels(int wld);

int PlayerNumGargItems(int pidx, int idx)
{
    struct player *pl = &players[pidx];

    return pl->save.stuff[pl->alttype].garg_items[idx];
}

int AnyPlayerHasAllGargItems(int idx)
{
    int max;
    int i;

    max = 0;
    if (idx > 2)
        idx = 2;
    for (i = 0; i < 4; i++) {
        if (players[i].state) {
            struct player *pl = &players[i];
            int n;
            if (pl->hidden == player_sumner_desc)
                return 1;
            n = pl->save.stuff[pl->alttype].garg_items[idx];
            if (n < 0 || n == max_garg_items[idx])
                return 1;
            if (max <= n)
                max = n;
        }
    }
    return max >= max_garg_items[idx];
}

/* Notes a death on world wld's last level: the first marks the boss tried,
 * a second one tried twice. */
void PlayersSetWaveDied(int pidx, int wld, int lvl)
{
    struct player *pl = &players[pidx];

    if (lvl == WorldNumLevels(wld) - 1) {
        if (pl->save_backup.stuff[pl->alttype].boss_attempt1 & (1 << wld))
            pl->save_backup.stuff[pl->alttype].boss_attempt2 |= 1 << wld;
        else
            pl->save_backup.stuff[pl->alttype].boss_attempt1 |= 1 << wld;
    }
}

/* Wave lvl of world wld is done: each live player notes the level's rune
 * and legend item tried (twice on a second go) and the wave finished. */
void PlayersSetWaveFinished(int wld, int lvl)
{
    int i;

    LastFinishedWorld = wld;
    LastFinishedLevel = lvl;
    LoadWorldData((wld << 8) | (lvl & 0xFF));
    for (i = 0; i < 4; i++) {
        struct player *pl = &players[i];
        if (pl->state == 1 || pl->state == 4 || pl->state == 5) {
            if (level_data->rune > 0) {
                if (pl->save.stuff[pl->alttype].rune_attempt1 & (1 << (level_data->rune - 1)))
                    pl->save.stuff[pl->alttype].rune_attempt2 |= 1 << (level_data->rune - 1);
                else
                    pl->save.stuff[pl->alttype].rune_attempt1 |= 1 << (level_data->rune - 1);
            }
            if (level_data->legend > 0) {
                int idx = level_data->legend;
                if (pl->save.stuff[pl->alttype].legend_attempt1 & (1 << idx))
                    pl->save.stuff[pl->alttype].legend_attempt2 |= 1 << idx;
                else
                    pl->save.stuff[pl->alttype].legend_attempt1 |= 1 << idx;
            }
            pl->save.waves[pl->alttype][wld] |= 1 << lvl;
        }
    }
}
