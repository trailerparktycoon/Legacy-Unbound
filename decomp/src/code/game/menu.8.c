/* code\game\menu.c: adjust_stuff (0x58170-0x58335), the debug menu line
 * that steps a player's health, level, gold, keys, potions or magic with
 * left and right. It carries the register-argument get_adjust_value
 * (0x57EB0); menu.4b.c includes this file for it, and cc.py drops each
 * unit's copy outside its range. */
#include "shared/gdl_static.h"
#include "game/menu.h"
#include "shared/player.h"

int IncLevel(int idx, int n);

/* The per-player joystick repeat edges (controls.c, unnamed). */
extern unsigned int lbl_00BEAEC0[4];
#define JoyRepEdges lbl_00BEAEC0

/* The step for a value: its own power of ten, from 1 to 10000000. */
GDL_STATIC int get_adjust_value(int val)
{
    if (val >= 10000000)
        return 10000000;
    if (val >= 1000000)
        return 1000000;
    if (val >= 100000)
        return 100000;
    if (val >= 10000)
        return 10000;
    if (val >= 1000)
        return 1000;
    if (val >= 100)
        return 100;
    return val >= 10 ? 10 : 1;
}

void adjust_stuff(int *var, int inc, int max)
{
    int i;
    int d;
    struct player *pp;

    if (inc) {
        menu_set_int(var, inc, max);
        return;
    }
    if (!max)
        return;
    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if (pp->state != 1)
            continue;
        if (JoyRepEdges[i] & 0xc000000)
            d = 1;
        else if (JoyRepEdges[i] & 0x3000000)
            d = -1;
        else
            continue;
        switch (*var) {
        case 0:
            pp->health += get_adjust_value((int)pp->health) * d;
            if (pp->health <= 0.0f)
                pp->health = 1.0f;
            break;
        case 1:
            IncLevel(i, d);
            break;
        case 2:
            pp->gold += get_adjust_value(pp->gold) * d;
            if (pp->gold < 0)
                pp->gold = 0;
            break;
        case 3:
            pp->keys += d;
            pp->keys = pp->keys < 0 ? 0 : pp->keys > 9 ? 9 : pp->keys;
            break;
        case 4:
            pp->numpotions += d;
            pp->numpotions = pp->numpotions < 0 ? 0
                           : pp->numpotions > 9 ? 9 : pp->numpotions;
            break;
        case 5:
            pp->power += d;
            pp->power = pp->power < 0.0f ? 0.0f
                      : pp->power > 100.0f ? 100.0f : pp->power;
            break;
        }
    }
}
