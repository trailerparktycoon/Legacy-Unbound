/* code\game\message.c, second part: 0x58EC0-0x59030 (EndFireScroll,
 * ServeFireScroll). */
#include "game/message.h"

void EndFireScroll(void)
{
    if (scroll_zmask)
        scroll_zmask = MBRemoveBlit(scroll_zmask);
    if (fire_zmask[0])
        fire_zmask[0] = MBRemoveBlit(fire_zmask[0]);
    if (fire_zmask[1])
        fire_zmask[1] = MBRemoveBlit(fire_zmask[1]);
    if (fire_image[0])
        fire_image[0] = MBRemoveBlit(fire_image[0]);
    if (fire_image[1])
        fire_image[1] = MBRemoveBlit(fire_image[1]);
}

int ServeFireScroll(void)
{
    int frame;
    int tex;

    if (!fire_image[0])
        return 0;
    if (AuxLevels & 8) {
        if ((lbl_00BEAF50[0] & 0x2000000) || (lbl_00BEAD80 & 0x1000000))
            fscroll_vb += 2;
    } else
        fscroll_vb += vb_elapsed_ctl;
    frame = fscroll_vb >> 1;
    if (frame >= 21) {
        EndFireScroll();
        return 0;
    }
    tex = fscroll_base + frame;
    MBBlitSetTex(fire_image[0], tex, 0);
    if (fire_image[1])
        MBBlitSetTex(fire_image[1], tex, 0);
    tex = fscrollmask_base + frame;
    MBBlitSetTex(fire_zmask[0], tex, 0);
    if (fire_zmask[1])
        MBBlitSetTex(fire_zmask[1], tex, 0);
    if (!(AuxLevels & 8))
        ClearAllPlayerControls(2);
    return 1;
}

/* print_n_of_m (0x59030) is in message.7d.c. */
