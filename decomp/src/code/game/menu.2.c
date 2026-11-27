/* code\game\menu.c, second part: 0x57FB0-0x58170 (open_stuff,
 * kill_stuff). */
#include "game/menu.h"

#define MAX_ENEMIES 25

void open_stuff(int *var, int inc, int max)
{
    int i;
    struct item *ip;

    menu_set_int(var, inc, max);
    if (inc >= 998 && inc <= 999) {
        switch (*var) {
        case 0:
            AutoUnlockTimer = 0;
            break;
        case 1:
            for (i = 0, ip = Items; i < NumItems; i++, ip++) {
                if (ip->active != -1 && ip->info->type == 2 && !ip->action) {
                    ip->active |= 1;
                    ip->opener = 0;
                    if (((struct containerdata *)&ip->data)->index >= 0)
                        OpenChest(ip, 0);
                }
            }
            break;
        }
    }
}

void kill_stuff(int *var, int inc, int max)
{
    int i;
    struct item *ip;

    menu_set_int(var, inc, max);
    if (inc >= 998 && inc <= 999) {
        switch (*var) {
        case 0:
            for (i = 0; i < MAX_ENEMIES; i++)
                if (enemies[i].state)
                    kill_enemy(i);
            break;
        case 1:
            for (i = 0, ip = Items; i < NumItems; i++, ip++)
                if (ip->active != -1 && ip->active && ip->info->type == 3)
                    DamageItem(ip, 10000.0f, 0, -1);
            break;
        }
    }
}
