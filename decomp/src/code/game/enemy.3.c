/* code\game\enemy.c, continued: 0x3CEF0-0x3CF50 (PlayersAverageLevel, a
 * static format_brain calls). */
#include "shared/player.h"

int PlayersAverageLevel(void)
{
    int n = 0;
    int sum = 0;

    if (players[0].state == 1) {
        sum = players[0].lv;
        n = 1;
    }
    if (players[1].state == 1) {
        n++;
        sum += players[1].lv;
    }
    if (players[2].state == 1) {
        n++;
        sum += players[2].lv;
    }
    if (players[3].state == 1) {
        n++;
        sum += players[3].lv;
    }
    if (n == 0)
        return 1;
    return sum / n;
}
