/* code\game\items.c, update_player_milestone (0x4CF90-0x4D120). Non-matching
 * (nonmatching.txt): the original reloads Milestones[].objgrp.node in each
 * branch of the last loop, where ours reuses it. pp->milestone[0] is
 * the milestone the player last stood at, [1] to [4] the ones before it. */
#include <math.h>
#include "shared/player.h"
#include "shared/objgrp.h"
#include "game/items.h"

extern int lbl_00BD4AD4;
extern int lbl_00BD4990;
extern int frame_main;
#define NumMilestones lbl_00BD4AD4
#define milestone_arrows_on lbl_00BD4990

extern struct MILESTONE Milestones[128];

void GetPlayerPos(int plyr, float *pos);
float fqdist(float x, float y);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

void update_player_milestone(struct player *pp)
{
    float ppos[3];
    float dpos[3];
    int i, j;

    GetPlayerPos(pp->index, ppos);
    for (i = 0; i < NumMilestones; i++) {
        dpos[0] = ppos[0] - Milestones[i].objgrp.worldmat[3][0];
        dpos[1] = ppos[1] - Milestones[i].objgrp.worldmat[3][1];
        dpos[2] = ppos[2] - Milestones[i].objgrp.worldmat[3][2];
        if (!(fabs(dpos[1]) < 3.5))
            continue;
        if (!(fqdist(dpos[0], dpos[2]) < 4.5))
            continue;
        if (pp->milestone[0] >= 0 && pp->milestone[0] == i)
            continue;
        if (milestone_arrows_on && pp->index == 0) {
            for (j = 0; j < 5; j++) {
                if (pp->milestone[j] >= 0 && Milestones[pp->milestone[j]].objgrp.node)
                    MBTreeClearFlags(Milestones[pp->milestone[j]].objgrp.node, 2, 0);
            }
        }
        for (j = 4; j > 0; j--)
            pp->milestone[j] = pp->milestone[j - 1];
        pp->milestone[0] = i;
    }
    if (milestone_arrows_on && pp->index == 0) {
        for (i = 0; i < 5; i++) {
            if (pp->milestone[i] >= 0 && Milestones[pp->milestone[i]].objgrp.node) {
                if (frame_main & (1 << i))
                    MBTreeClearFlags(Milestones[pp->milestone[i]].objgrp.node, 2, 0);
                else
                    MBTreeSetFlags(Milestones[pp->milestone[i]].objgrp.node, 2, 0);
            }
        }
    }
}
