/* code\game\enemy.c, continued: 0x3C680-0x3C8D0 (find_closest_milestone,
 * find_next_milestone). EnemyDesc to find_closest_chest (0x3C050-0x3C680)
 * take register arguments and wait for a unit with their callers. */
#include <math.h>
#include "game/enemy.h"

#define PI 3.141592654
#define PI2 6.283185308

int find_closest_milestone(float *pos)
{
    int i;
    int ret = -1;
    float mindist = 100000.0f;

    for (i = 0; i < NumMilestones; i++) {
        float dx = pos[0] - Milestones[i].objgrp.worldmat[3][0];
        float dy = pos[1] - Milestones[i].objgrp.worldmat[3][1];
        float dz = pos[2] - Milestones[i].objgrp.worldmat[3][2];
        float dist = (float)sqrt(dx * dx + dy * dy + dz * dz);
        if (dist < mindist) {
            mindist = dist;
            ret = i;
        }
    }
    return ret;
}

int find_next_milestone(int current, float range)
{
    int i;
    int best1 = -1;
    int best2 = -1;
    float mindist1 = 100000.0f;
    float mindist2 = 100000.0f;
    float dy1 = 100000.0f;
    float dy2 = 100000.0f;
    float cpos[3];
    float temp[3];
    float cyaw;
    float ang;

    if (current < 0)
        return current;
    cpos[0] = Milestones[current].objgrp.worldmat[3][0];
    cpos[1] = Milestones[current].objgrp.worldmat[3][1];
    cpos[2] = Milestones[current].objgrp.worldmat[3][2];
    ang = (float)atan2(Milestones[current].objgrp.worldmat[2][0],
                       Milestones[current].objgrp.worldmat[2][2]) + PI;
    if (ang > PI)
        ang -= PI2;
    else if (ang <= -PI)
        ang += PI2;
    cyaw = ang;

    for (i = 0; i < NumMilestones; i++) {
        float dist;
        if (i == current)
            continue;
        ang = get_yaw(Milestones[i].objgrp.worldmat[3], cpos) - cyaw;
        if (ang > PI)
            ang -= PI2;
        else if (ang <= -PI)
            ang += PI2;
        if ((float)fabs(ang) <= range) {
            temp[0] = Milestones[i].objgrp.worldmat[3][0] - cpos[0];
            temp[1] = Milestones[i].objgrp.worldmat[3][1] - cpos[1];
            temp[2] = Milestones[i].objgrp.worldmat[3][2] - cpos[2];
            dist = (float)sqrt(temp[0] * temp[0] + temp[1] * temp[1] +
                               temp[2] * temp[2]);
            if (dist < mindist1) {
                mindist2 = mindist1;
                mindist1 = dist;
                dy2 = dy1;
                dy1 = (float)fabs(temp[1]);
                best2 = best1;
                best1 = i;
            } else if (dist < mindist2) {
                mindist2 = dist;
                best2 = i;
                dy2 = (float)fabs(temp[1]);
            }
        
        }
    }
    if (dy1 > dy2)
        best1 = best2;
    if (best1 < 0) {
        if (AuxLevels & 0x10)
            AudioEndGame(lbl_0011D4D0, current);
        best1 = current;
    }
    return best1;
}
