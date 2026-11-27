/* code\game\camera.c, twenty-second part, second unit: _write_stage_info
 * (0x251B0-0x2538D). _init_stage_info (0x250E0) before it is camera.22a.c. */

#include "shared/gdl_int.h"
#include "shared/gauntworld.h"
#include "game/camera.h"

extern unsigned int vb_elapsed;
extern int lbl_00BD4BC0;                     /* CurLevel */
extern int lbl_00134314;                     /* stage info state */
extern float lbl_00134318;                   /* stage info time */
extern struct blitinst *lbl_0013435C;        /* stage info box */
extern int lbl_001342FC;                     /* disp_find_exit */
extern char lbl_00119A44[];                  /* the box's blit name */

struct blitinst;
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
struct blitinst *MBRemoveBlit(struct blitinst *blit);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
int StringTextWidth(int msg, int idx, float scale);
int StringTextHeight(int msg, int idx, int dy, float scale);
#include "game/fontmsg.h"
void *DrawStringText(int x, int y, int font, int color, int msg, int idx, ...);
void AudioSelChar(void);
void AudioGrabGold(void);
void AudioStunPlayers(void);

/* draws the stage banner, which grows in over time (n is the frames left) */
void write_stage_info(int n)
{
    float old = lbl_00134318;

    lbl_00134318 += vb_elapsed * 0.025;
    if (n <= 1 || lbl_00134318 > 2.0)
        lbl_00134318 = 2.0f;
    if (n <= 0) {
        if (lbl_0013435C) {
            MBRemoveBlit(lbl_0013435C);
            lbl_0013435C = 0;
        }
        return;
    }
    DrawTextScaled(-256, 48 - (int)(lbl_00134318 * 16.0), 6, 0xFFFFFF,
                   lbl_00134318, level_data->title);
    if (level_data->flags & 1) {
        DrawStringText(-256, 0x106C, -1, 0x160C03, 0xAF, 0);
        if (old != lbl_00134318 && lbl_00134318 == 2.0)
            AudioSelChar();
    } else if (level_data->flags & 4) {
        DrawStringText(-256, 0x106C, -1, 0x160C03, 0xB0, 0);
        if (old != lbl_00134318 && lbl_00134318 == 2.0)
            AudioGrabGold();
    } else if (lbl_001342FC && lbl_00BD4BC0 == 0) {
        DrawStringText(-256, 0x106C, -1, 0x160C03, 0xB1, 0);
        if (old != lbl_00134318 && lbl_00134318 == 2.0)
            AudioStunPlayers();
    }
}
