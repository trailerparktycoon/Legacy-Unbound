/* code\game\items.c, fifth part: 0x4D120-0x4D150 (GetMilestonePos). */
#include "shared/player.h"

extern struct OBJGRP Milestones[128];

void GetMilestonePos(int ms, float *mpos)
{
    mpos[0] = Milestones[ms].worldmat[3][0];
    mpos[1] = Milestones[ms].worldmat[3][1];
    mpos[2] = Milestones[ms].worldmat[3][2];
}