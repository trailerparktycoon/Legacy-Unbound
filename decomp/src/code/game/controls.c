/* code\game\controls.c. Covers 0x2FB50-0x2FE40 so far (assigned_controller
 * to controls_first_active_player). */
#include "shared/playercontrol.h"
#include "shared/player.h"

/* controls.c data, still defined by asm or src/bss units. */
extern int joy_remap[4];
extern int joy_assigned[4];
extern unsigned int plr_levels[4];
extern unsigned int old_plr_levels[4];
extern unsigned int plr_edges[4];
extern unsigned int plr_repedges[4];
extern int allow_assignments;
extern int controller_lost;
extern int active_players;

int assign_controller(int ctrl);

#define UP_MASK 0x40000030
#define DOWN_MASK 0x800000C0
#define LEFT_MASK 0x10000003
#define RIGHT_MASK 0x2000000C
#define START_MASK 0x40000
#define ACCEPT_MASK 0x2000000
#define BACK_MASK 0x8080000

int assigned_controller(int ctrl)
{
    return joy_assigned[ctrl] >= 0;
}

int and_edges(int mask)
{
    int i, assigned, edge, ctrl;
    int allow = allow_assignments;
    for (i = 0; i < 4; i++) {
        edge = 0;
        if (joy_assigned[i] >= 0)
            assigned = 1;
        else {
            assigned = 0;
            mask = START_MASK;
        }
        if (allow && !assigned && (plr_levels[i] & mask) &&
            !(old_plr_levels[i] & mask))
            edge = 1;
        if ((plr_edges[i] & mask) || edge) {
            if (allow) {
                ctrl = assign_controller(i);
                if (ctrl != -1)
                    return ctrl + 1;
            } else
                return 10;
        }
    }
    return 0;
}

int new_ctrl(int mask, int hc)
{
    if (hc == -1)
        return and_edges(mask);
    if (PlayerControl[hc].edges & mask)
        return hc + 1;
    return 0;
}

int any(int mask)
{
    int i;
    for (i = 0; i < 4; i++)
        if ((plr_levels[i] & mask) && !(old_plr_levels[i] & mask))
            return 1;
    return 0;
}

int any_level(int mask)
{
    int i;
    for (i = 0; i < 4; i++)
        if (plr_levels[i] & mask)
            return 1;
    return 0;
}

int new_up(int hc)
{
    if (hc == -1)
        return and_edges(UP_MASK);
    if (PlayerControl[hc].edges & UP_MASK)
        return hc + 1;
    return 0;
}

int new_down(int hc)
{
    if (hc == -1)
        return and_edges(DOWN_MASK);
    if (PlayerControl[hc].edges & DOWN_MASK)
        return hc + 1;
    return 0;
}

int new_left(int hc)
{
    if (hc == -1)
        return and_edges(LEFT_MASK);
    if (PlayerControl[hc].edges & LEFT_MASK)
        return hc + 1;
    return 0;
}

int new_right(int hc)
{
    if (hc == -1)
        return and_edges(RIGHT_MASK);
    if (PlayerControl[hc].edges & RIGHT_MASK)
        return hc + 1;
    return 0;
}

int new_start(int hc)
{
    int ret;
    allow_assignments = 1;
    if (hc == -1) {
        ret = and_edges(START_MASK);
        allow_assignments = 0;
        return ret;
    }
    if (PlayerControl[hc].edges & START_MASK) {
        allow_assignments = 0;
        return hc + 1;
    }
    allow_assignments = 0;
    return 0;
}

int start_no_assignment(void)
{
    int i;
    for (i = 0; i < 4; i++)
        if (plr_levels[i] & START_MASK)
            return 1;
    return 0;
}

int new_menu_accept(int hc, int startok)
{
    int ret;
    int mask = (startok ? START_MASK : 0) + ACCEPT_MASK;
    allow_assignments = 1;
    if (hc == -1) {
        ret = and_edges(mask);
        allow_assignments = 0;
        return ret;
    }
    if (PlayerControl[hc].edges & mask) {
        allow_assignments = 0;
        return hc + 1;
    }
    allow_assignments = 0;
    return 0;
}

int controls_first_active_player(void)
{
    int i;
    for (i = 0; i < 4; i++)
        if (joy_remap[i] != -1)
            return i;
    return -1;
}
