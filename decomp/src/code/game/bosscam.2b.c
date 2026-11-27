/* code\game\bosscam.c, part 2b: 0x1E930-0x1E9EA (CameraLimitPlayerDpos).
 * The file statics stay external (asm bss) while the rest of the file is
 * asm. */
#define StdCamLimitPlayerDpos StdCamLimitPlayerDpos_void
#include "game/newcam.h"
#undef StdCamLimitPlayerDpos
#include "shared/player.h"

extern struct newcam *BossCam;
extern int BossIsDead;
extern int BossIsDying;
extern int newcam_mode;
extern int lbl_00BED088;
extern int lbl_0013420C;
extern int lbl_00134214;

int IsGoldActive(void);
int screen_limitation(int pnum, float *dpos);
/* Called without a prototype in the original, so it returns int here. */
int StdCamLimitPlayerDpos(struct player *pp, float *dpos, int slideok);
void CamLimitPlayerDpos(struct newcam *cam, struct player *pp, float *dpos, int slideok);

int CameraLimitPlayerDpos(int pnum, float *dpos, int slideok)
{
    struct player *pp = &players[pnum];
    float y = dpos[1];
    int ret = 1;

    if (lbl_0013420C) {
        if ((BossIsDead || BossIsDying)
            && (lbl_00BED088 == 0x29 || lbl_00BED088 == 0x25 || lbl_00BED088 == 0x24)
            && IsGoldActive() && !lbl_00134214)
            ;
        else {
            CamLimitPlayerDpos(BossCam, pp, dpos, slideok);
            dpos[1] = y;
        }
    } else if (newcam_mode == 2) {
        ret = StdCamLimitPlayerDpos(pp, dpos, slideok);
    } else {
        ret = screen_limitation(pp->index, dpos);
        dpos[1] = y;
    }
    return ret;
}
