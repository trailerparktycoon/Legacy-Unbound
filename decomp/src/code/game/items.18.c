/* code\game\items.c: 0x4C460-0x4C5F0 (ShowCameras and ShowMilestones). */
#include "shared/item.h"
#include "shared/objgrp.h"
#include "game/newcam.h"
#include "game/items.h"

extern int lbl_00BD4AD4;
extern int lbl_00BD4994;
extern int lbl_00BD138C;
extern int lbl_00BD4990;
#define NumMilestones lbl_00BD4AD4
#define NumTransmitters lbl_00BD4994
#define cam_arrows_on lbl_00BD138C
#define milestone_arrows_on lbl_00BD4990

extern struct MILESTONE Milestones[128];
extern char *arrow_coltab[4];
#define lbl_0011E488 (arrow_coltab[1]) /* arrow_coltab[1] (0x11E488): milestone model name */

struct mbnode *add_arrow(int color, int on, int flip, float *pyr, float *pos, float (*tmat)[4]);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, unsigned int flags);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void StdCamAddAvgArrow(int show);

int ShowCameras(int show)
{
    float tmat[4][4];
    int i;
    int color;
    int flip;
    int old = cam_arrows_on;

    if (show < 0)
        return old;
    cam_arrows_on = show;
    if (show != old) {
        for (i = 0; i < NumTransmitters; i++) {
            struct TRANSMITTER *t = &Transmitters[i];

            color = 1;
            flip = 0;
            if (t->attract == 1) {
                flip = 1;
                color = 3;
            } else if (t->attract == 2) {
                color = 2;
            }
            if (cam_arrows_on) {
                if (!t->node)
                    t->node = add_arrow(color, 1, flip, t->pyr, t->pos, tmat);
                MBTreeClearFlags(t->node, 2, 0);
            } else if (t->node) {
                MBRemoveNode(t->node, 1);
                t->node = 0;
            }
        }
        StdCamAddAvgArrow(cam_arrows_on);
    }
    return cam_arrows_on;
}

int ShowMilestones(int show)
{
    int i;
    int old = milestone_arrows_on;

    if (show < 0)
        return old;
    milestone_arrows_on = show;
    if (show != old) {
        for (i = 0; i < NumMilestones; i++) {
            struct MILESTONE *m = &Milestones[i];

            if (milestone_arrows_on) {
                if (!m->objgrp.node) {
                    struct mbnode *n = MBOX_NewObject(lbl_0011E488, m->objgrp.worldmat, 0, 0);

                    MBTreeSetAlpha(n, 100, 0);
                    m->objgrp.node = n;
                }
                MBTreeClearFlags(m->objgrp.node, 2, 0);
            } else if (m->objgrp.node) {
                MBRemoveNode(m->objgrp.node, 1);
                m->objgrp.node = 0;
            }
        }
    }
    return milestone_arrows_on;
}
