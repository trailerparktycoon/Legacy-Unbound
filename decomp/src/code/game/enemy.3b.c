/* code\game\enemy.c, continued: 0x3D930-0x3D990 (set_suicide_bomber_index,
 * a static). */
#include "shared/enemy.h"

extern int lbl_00BDB1C0;

void set_suicide_bomber_index(void)
{
    int i;

    for (i = 0; i < NumEnemies; i++) {
        struct enemy *e = &enemies[i];

        if (e->state == 1 && e->algorithm == 0x12 && e->visactive &&
            (e->action == 4 || e->daction == 4)) {
            lbl_00BDB1C0 = i;
            return;
        }
    }
}
