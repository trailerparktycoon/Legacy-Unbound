/* code\game\camera.c, twentieth part: _get_attn_pos (0x23400-0x23CA8), the
 * point the camera looks at for slot num, written into pos and the slot's
 * attn_dest fields. Stack arguments, so it carries the underscore.
 *
 * Built with `#pragma optimize("", off)` like the original. The locals carry
 * the PDB's names and types (the /Od frame order follows them), including the
 * unused min, max and mid. The loop's player-object test is a constant-false
 * macro, (0, 0) || (0, 0) here so the front end keeps both terms. */

#include <math.h>
#include "shared/gdl_int.h"
#include "shared/objgrp.h"
#include "shared/item.h"
#include "shared/world.h"
#include "shared/mb_node.h"
#include "game/camera.h"
#include "game/newcam.h"
#include "shared/player.h"

extern int game_mode;
extern int active_players;
extern int PreCamOK;
extern int OnRotator;
extern unsigned int vb_elapsed;
extern int lbl_00BD4C00;                     /* CurWorld */
extern int lbl_00BD4CF0;                     /* start of stage */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];  /* Cam */
extern struct TARGET lbl_00BEB260[NUM_TARGETS];  /* target */
extern int lbl_00BEBFA8;
extern float MinEdge[3];
extern float lbl_00BEBFC0[3];                /* MaxEdge */
extern int lbl_001342B8;
extern int lbl_001342E8;

/* the rotator's target object; its scene node's translation row (mat[3],
 * node +0x30) is the rotator's position */
#define ROTPOS Items[OnRotator].data.rot.target->nodeptr->mat[3]

#pragma optimize("", off)
void get_attn_pos(int num, float *pos)
{
    float minz;
    float max[3];
    struct TARGET *tp;
    float maxy;
    struct CAMERA *c_ptr;
    int a_mode;
    float z;
    float maxx;
    float maxx_z;
    float p1[3];
    float minx;
    float min[3];
    int i;
    float miny;
    float minx_z;
    float x;
    float y;
    float maxz;
    float bak[3];
    float mid[3];

    c_ptr = &lbl_00BEB5E0[num];
    minx_z = 0;
    maxx_z = 0;
    c_ptr->old_attn[0] = c_ptr->attn[0];
    c_ptr->old_attn[1] = c_ptr->attn[1];
    c_ptr->old_attn[2] = c_ptr->attn[2];
    a_mode = c_ptr->a_mode;

    if (lbl_00BD4C00 < 0) {
        if (a_mode != 1) {
            c_ptr->attn[0] = 0;
            c_ptr->attn[1] = 0;
            c_ptr->attn[2] = 0;
            pos[0] = c_ptr->attn[0];
            pos[1] = c_ptr->attn[1];
            pos[2] = c_ptr->attn[2];
        }
        c_ptr->attn_dest[0] = pos[0];
        c_ptr->attn_dest[1] = pos[1];
        c_ptr->attn_dest[2] = pos[2];
        c_ptr->attn_dest_no_offset[0] = pos[0];
        c_ptr->attn_dest_no_offset[1] = pos[1];
        c_ptr->attn_dest_no_offset[2] = pos[2];
        return;
    }

    if (a_mode == 1 || ((game_mode & 0x4000) && active_players == 0)) {
        pos[0] = c_ptr->attn[0];
        pos[1] = c_ptr->attn[1];
        pos[2] = c_ptr->attn[2];
        c_ptr->attn_dest[0] = pos[0];
        c_ptr->attn_dest[1] = pos[1];
        c_ptr->attn_dest[2] = pos[2];
        c_ptr->attn_dest_no_offset[0] = pos[0];
        c_ptr->attn_dest_no_offset[1] = pos[1];
        c_ptr->attn_dest_no_offset[2] = pos[2];
        return;
    }

    if (a_mode == 3 || a_mode == 5 || a_mode == 6 || a_mode == 7 || a_mode == 8 ||
        a_mode == 9) {
        if (c_ptr->attnobj) {
            pos[0] = c_ptr->attnobj->attn_pos[0];
            pos[1] = c_ptr->attnobj->attn_pos[1];
            pos[2] = c_ptr->attnobj->attn_pos[2];
        } else {
            pos[0] = c_ptr->attn[0];
            pos[1] = c_ptr->attn[1];
            pos[2] = c_ptr->attn[2];
        }
        c_ptr->attn_dest[0] = pos[0];
        c_ptr->attn_dest[1] = pos[1];
        c_ptr->attn_dest[2] = pos[2];
        c_ptr->attn_dest_no_offset[0] = pos[0];
        c_ptr->attn_dest_no_offset[1] = pos[1];
        c_ptr->attn_dest_no_offset[2] = pos[2];
        return;
    }

    if (a_mode == 10) {
        if (Transmitters[c_ptr->cn].active) {
            pos[0] = Transmitters[c_ptr->cn].pos[0];
            pos[1] = Transmitters[c_ptr->cn].pos[1];
            pos[2] = Transmitters[c_ptr->cn].pos[2];
        } else {
            pos[0] = c_ptr->attn[0];
            pos[1] = c_ptr->attn[1];
            pos[2] = c_ptr->attn[2];
        }
        c_ptr->attn_dest[0] = pos[0];
        c_ptr->attn_dest[1] = pos[1];
        c_ptr->attn_dest[2] = pos[2];
        c_ptr->attn_dest_no_offset[0] = pos[0];
        c_ptr->attn_dest_no_offset[1] = pos[1];
        c_ptr->attn_dest_no_offset[2] = pos[2];
        return;
    }

    if (PreCamOK == 0)
        c_ptr->unvib = 0;
    if (c_ptr->unvib >= 180 && OnRotator >= 0) {
        pos[0] = ROTPOS[0];
        pos[1] = ROTPOS[1];
        pos[2] = ROTPOS[2];
        c_ptr->attn_dest[0] = pos[0];
        c_ptr->attn_dest[1] = pos[1];
        c_ptr->attn_dest[2] = pos[2];
        c_ptr->attn_dest_no_offset[0] = pos[0];
        c_ptr->attn_dest_no_offset[1] = pos[1];
        c_ptr->attn_dest_no_offset[2] = pos[2];
        return;
    }

    minz = 10000000.0f;
    minx = miny = minz;
    maxz = -10000000.0f;
    maxx = maxy = maxz;
    for (i = 0, tp = lbl_00BEB260; i < 15; i++, tp++) {
        if (tp->state <= 0)
            continue;
        if (((0, 0) || (0, 0)) && tp->obj != &players[0].objgrp)
            continue;
        x = tp->obj->attn_pos[0];
        y = tp->obj->attn_pos[1];
        z = tp->obj->attn_pos[2];
        if (x < minx) {
            minx = x;
            minx_z = z;
        }
        if (x > maxx) {
            maxx = x;
            maxx_z = z;
        }
        if (y < miny)
            miny = y;
        if (y > maxy)
            maxy = y;
        if (z < minz)
            minz = z;
        if (z > maxz)
            maxz = z;
    }
    pos[0] = (minx + maxx) * 0.5;
    pos[1] = (miny + maxy) * 0.5;
    pos[2] = (minz + maxz) * 0.5;
    c_ptr->attn_dest_no_offset[0] = pos[0];
    c_ptr->attn_dest_no_offset[1] = pos[1];
    c_ptr->attn_dest_no_offset[2] = pos[2];

    if (c_ptr->c_mode == 3) {
        if (lbl_00BEBFA8 == 0) {
            pos[2] += (maxz - minz) * 0.5 * cos(c_ptr->pyr[0]) * 0.5;
        } else {
            float lx, lz;

            lx = (maxx - minx) * 0.5 * 0.75;
            lz = (maxz - minz) * 0.5 * 0.75;
            pos[0] += lx * cos(c_ptr->pyr[0]) * sin(c_ptr->pyr[1]);
            pos[2] += lz * cos(c_ptr->pyr[0]) * cos(c_ptr->pyr[1]);
        }
    }

    c_ptr->attn_dest[0] = pos[0];
    c_ptr->attn_dest[1] = pos[1];
    c_ptr->attn_dest[2] = pos[2];
    bak[0] = pos[0];
    bak[1] = pos[1];
    bak[2] = pos[2];

    lbl_001342B8 = 0;
    if (lbl_00BD4CF0 == 0 && lbl_001342E8 < 2) {
        for (i = 0; i <= 2; i++) {
            if (pos[i] < MinEdge[i]) {
                pos[i] = MinEdge[i];
                lbl_001342B8 = 1;
            } else if (pos[i] > lbl_00BEBFC0[i]) {
                pos[i] = lbl_00BEBFC0[i];
                lbl_001342B8 = 1;
            }
        }
    }

    if (lbl_001342E8 != 0) {
        p1[0] = bak[0] - pos[0];
        p1[1] = bak[1] - pos[1];
        p1[2] = bak[2] - pos[2];
        if (p1[0] == 0 && p1[1] == 0 && p1[2] == 0) {
            lbl_001342E8 = 0;
        } else {
            pos[0] = bak[0];
            pos[1] = bak[1];
            pos[2] = bak[2];
        }
    }

    c_ptr->unvib += vb_elapsed;
}
