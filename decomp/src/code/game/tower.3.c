/* code\game\tower.c, TowerInit (0x85B10-0x85BE0). Non-matching: the
 * original pops esi before the `CrystalActiveTime = 0` store, ours after;
 * the logic and every other instruction are the same. Tried without a
 * match: an early-return else branch first, a shared `-1.0f` tail with
 * `if (TowerNewPlayer) return;`, `== 0` with a return, and both ternary
 * orders (these put the pop right but lay the branches out differently). */
#include "shared/player.h"

extern unsigned int TowerCounter;
extern float CrystalActiveTime;
extern int TowerNewPlayer;

/* On the tower's first visit, a party whose classes are all new gets the
 * crystal help. */
void TowerInit(void)
{
    int i;
    int j;

    if (TowerCounter == 0) {
        TowerNewPlayer = 1;
        for (i = 0; i < 4; i++) {
            if (players[i].state) {
                for (j = 0; j < 16; j++) {
                    if (players[i].save.atts[j].exp > 0)
                        TowerNewPlayer = 0;
                }
            }
        }
        CrystalActiveTime = 0;
        if (!TowerNewPlayer)
            CrystalActiveTime = -1.0f;
    } else {
        TowerNewPlayer = 0;
        CrystalActiveTime = -1.0f;
    }
}
