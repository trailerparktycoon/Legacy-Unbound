/* code\game\camera.c, twenty-second part a: _init_stage_info
 * (0x250E0-0x251AE), a non-matching unit (nonmatching.txt) for the 64-bit
 * builds, from the draft that was parked in camera.22b.c. */

#include "shared/gdl_int.h"
#include "shared/gauntworld.h"
#include "game/camera.h"

extern int lbl_00BD4BC0;                     /* CurLevel */
extern int lbl_00134314;                     /* stage info state */
extern float lbl_00134318;                   /* stage info time */
extern struct blitinst *lbl_0013435C;        /* stage info box */
extern int lbl_001342FC;                     /* disp_find_exit */
extern char lbl_00119A44[];                  /* the box's blit name */

struct blitinst;
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
int StringTextWidth(int msg, int idx, float scale);
int StringTextHeight(int msg, int idx, int dy, float scale);

/* _init_stage_info draft: the control flow is the original's, but in each
 * branch the original moves the width into esi before pushing the height
 * call's last argument and shares the tail between the two branches, where
 * cl pushes first and keeps two tails (208 bytes against 206). Tried flags in
 * a local and w and h declared in the blocks. */
void init_stage_info(void)
{
    int flags = level_data->flags;

    lbl_00134314 = 91;
    lbl_00134318 = 0.025f;
    if (flags & 1) {
        int w = StringTextWidth(0xAF, -1, 1.0f);
        int h = StringTextHeight(0xAF, -1, 0, 1.0f);

        if (w > 0) {
            h += 16;
            w += 60;
            lbl_0013435C = MBOX_NewBlit(lbl_00119A44, 256 - w / 2, 108 - h / 2);
            MBBlitSetSize(lbl_0013435C, w, h);
        }
    } else if (flags & 4) {
        int w = StringTextWidth(0xB0, -1, 1.0f);
        int h = StringTextHeight(0xB0, -1, 0, 1.0f);

        if (w > 0) {
            h += 16;
            w += 60;
            lbl_0013435C = MBOX_NewBlit(lbl_00119A44, 256 - w / 2, 108 - h / 2);
            MBBlitSetSize(lbl_0013435C, w, h);
        }
    } else if (lbl_00BD4BC0 == 0) {
        lbl_001342FC = 0;
    }
}
