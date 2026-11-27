/* code\game\gamemain.c, head: 0x46410-0x465B0 (do_show_path and
 * do_auto_exit). Neither takes register arguments, so game_main's unit can
 * call them by name. */
#include "game/gamemain.h"
#include "game/items.h"
#include "shared/player.h"

extern int stage_playtime;
extern int show_path_count;
extern int show_path_old;
extern int help;
extern int cam_wait;
extern int auto_exit_timer;
extern int auto_exit_flag;

/* items.c communal globals, by address (see items.3.c). */
extern int lbl_00BD4AD4;
#define NumMilestones lbl_00BD4AD4
extern struct MILESTONE Milestones[128];

int ShowMilestones(int show);
void NewHelp(int num, int pnum, float *pos);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);

void do_show_path(void)
{
    int wait;
    int i;

    if (ShowMilestones(-1))
        return;
    if (stage_playtime < 1200)
        return;
    wait = show_path_count ? 420 : 600;
    for (i = 0; i < 4; i++) {
        if (players[i].state == 1)
            break;
    }
    if (i == 4) {
        lost_timer1 = wait;
        did_action = 1;
    }
    if (paused)
        return;
    if (BossType >= 0)
        return;
    if (did_action)
        show_path_flag = 0;
    lost_timer1 += vb_elapsed;
    if (lost_timer1 < wait)
        return;
    if (show_path_flag) {
        for (i = 0; i < NumMilestones; i++)
            MBTreeClearFlags(Milestones[i].objgrp.node, 2, 0);
        if (NumMilestones > 0 && !show_path_old)
            NewHelp(0x1D, -1, 0);
        show_path_count++;
    } else {
        for (i = 0; i < NumMilestones; i++)
            MBTreeSetFlags(Milestones[i].objgrp.node, 2, 0);
    }
    show_path_old = show_path_flag;
    show_path_flag = 1;
    lost_timer1 -= wait;
}

void do_auto_exit(void)
{
    if (paused | help | cam_wait)
        return;
    if (auto_exit_timer <= 0)
        return;
    auto_exit_timer -= vb_elapsed;
    if (auto_exit_timer <= 0)
        auto_exit_flag = 1;
}
