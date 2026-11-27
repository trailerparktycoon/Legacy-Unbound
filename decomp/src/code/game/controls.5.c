/* code\game\controls.c: controls_remove_active_player (0x2FE40-0x2FF30). */

/* controls.c data, still defined by asm or src/bss units. */
extern int joy_remap[4];
extern int joy_assigned[4];
extern unsigned int plr_edges[4];
extern unsigned int plr_repedges[4];
extern int controller_lost;
extern int active_players;

void controls_remove_active_player(int p)
{
    int i;
    if (p == -1) {
        for (i = 0; i < 4; i++)
            joy_assigned[i] = -1;
        for (i = 0; i < 4; i++) {
            plr_repedges[i] = 0;
            plr_edges[i] = 0;
            joy_remap[i] = -1;
        }
        controller_lost = 0;
    } else {
        int sw = joy_remap[p];
        if (sw >= 0) {
            plr_edges[sw] = 0;
            plr_repedges[sw] = 0;
            joy_assigned[sw] = -1;
        }
        joy_remap[p] = -1;
    }
    active_players = 0;
    if (joy_remap[0] != -1)
        active_players = 1;
    if (joy_remap[1] != -1)
        active_players |= 2;
    if (joy_remap[2] != -1)
        active_players |= 4;
    if (joy_remap[3] != -1)
        active_players |= 8;
}
