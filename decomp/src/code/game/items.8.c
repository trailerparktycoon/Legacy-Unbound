/* code\game\items.c, eighth part: 0x4DE40-0x4DFD0 (ItemVisible and
 * DistanceToClosestPlayer). */
#include <math.h>
#include "shared/player.h"
#include "game/newcam.h"
#include "game/camera.h"

/* Only the fields these use; shared/item.h's OBJGRP clashes with
 * shared/player.h's copy. */
struct item_vis {
    char pad00[0x44];
    float attn_pos[4];                       /* 0x44: objgrp.attn_pos */
    char pad54[0x80];
    float visrad;                            /* 0xD4 */
};

extern float ITEM_ACTIVE_DIST;
extern int newcam_mode;
extern int game_mode;

/* Communal globals, by address (the .bss past the file statics is
 * reordered against the PDB). */
/* Camera 0's fields, which the original reaches by their own addresses:
 * through the slots, so other builds, where they aren't separate objects and
 * struct CAMERA is bigger, reach the same fields. */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];   /* the camera slots */
#define lbl_00BEB614 (lbl_00BEB5E0[0].mat[3])   /* the attract-mode camera */

int MBWorldSphereVisible(float *center_w, float radius);

int ItemVisible(struct item *item)
{
    struct item_vis *ip = (struct item_vis *)item;
    float dx, dy, dz;
    int vis;

    vis = MBWorldSphereVisible(ip->attn_pos, ip->visrad);
    if (vis && StdCam && (newcam_mode == 2 || newcam_mode == 1)) {
        dx = StdCam->attn[0] - ip->attn_pos[0];
        dy = StdCam->attn[1] - ip->attn_pos[1];
        dz = StdCam->attn[2] - ip->attn_pos[2];
        if (dx * dx + dy * dy + dz * dz > ITEM_ACTIVE_DIST)
            return 0;
    }
    return vis;
}

float DistanceToClosestPlayer(float *pos)
{
    float min_dist = 1000.0f;
    float tpos[4];
    float dx, dy, dz, dist;
    struct player *pp;
    int i;

    if (game_mode == 0x8008) {
        tpos[0] = pos[0];
        tpos[1] = pos[1];
        tpos[2] = pos[2];
        tpos[3] = 0.0f;
        dx = lbl_00BEB614[0] - tpos[0];
        dy = lbl_00BEB614[1] - tpos[1];
        dz = lbl_00BEB614[2] - tpos[2];
        if (sqrt(dx * dx + dy * dy + dz * dz) < 100.0
            && MBWorldSphereVisible(tpos, 2.0f))
            return 10.0f;
    } else {
        pp = players;
        for (i = 0; i < 4; i++, pp++) {
            if (pp->state == 1) {
                dx = pp->objgrp.worldmat[3][0] - pos[0];
                dy = pp->objgrp.worldmat[3][1] - pos[1];
                dz = pp->objgrp.worldmat[3][2] - pos[2];
                dist = (float)sqrt(dx * dx + dy * dy + dz * dz);
                if (dist < min_dist)
                    min_dist = dist;
            }
        }
    }
    return min_dist;
}