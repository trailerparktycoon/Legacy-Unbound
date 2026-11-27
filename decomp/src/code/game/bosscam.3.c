/* code\game\bosscam.c, third part: 0x1E9F0-0x1EAD7 (_TriggerCameraActivate,
 * _TriggerCameraEnd) and _TriggerCamUpdate (0x1EAE0-0x1ECAA). The file statics stay external
 * (asm bss) while the rest of the file is asm. */
#include "game/newcam.h"
#include "game/camera.h"

struct blitinst;

extern int lbl_00134218;                     /* trigger camera state */
extern int lbl_0013421C;                     /* hold time */
extern int lbl_00134220;                     /* run time */
extern int lbl_00134224;                     /* return delay */
extern int *trig_cam_wobj;                    /* the triggering object */
extern float trig_cam_mat[4][4];
/* 0xBED050 is trig_cam_mat's translation row (src/common/ds_mfmt.c owns the matrix) */
#define lbl_00BED050 (trig_cam_mat[3])
extern float fvector[4];
/* Camera 0's fields, which the original reaches by their own addresses:
 * through the slots, so other builds, where they aren't separate objects and
 * struct CAMERA is bigger, reach the same fields. */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];   /* the camera slots */
#define lbl_00BEB70C (lbl_00BEB5E0[0].attn)
#define lbl_00BEB614 (lbl_00BEB5E0[0].mat[3])
#define lbl_00BEB73C (lbl_00BEB5E0[0].attn_dest)
extern int lbl_00BAE834;
extern int lbl_00118F00;
extern int lbl_00BD4C40;
extern struct blitinst *lbl_00BD4CC0[4];
extern int vb_elapsed;
extern unsigned __int64 AuxLevels;

void DisablePlayerControls(void);
void EnablePlayerControls(void);
void vibrators_off(void);
void YawVec3(float *src, float *dst, float yaw);
void PitchVec3(float *src, float *dst, float pitch);
void CamLookInDir(float *dir, float (*uvs)[4]);
struct blitinst *MBNewTempBlit(int texidx, int x, int y, int w, int h);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetHide(struct blitinst *blit, int hide);
void do_camera(void);
void CameraNewPos(int n);

void TriggerCameraActivate(int *obj, float *pos, float *pyr, int time, int hold, int delay)
{
    float d0[3];

    if (time >= 0) {
        if (time)
            lbl_00134220 = time * 6;
        else
            lbl_00134220 = 40;
    } else
        lbl_00134220 = 1000000;
    lbl_00134218 = 2;
    DisablePlayerControls();
    lbl_0013421C = hold;
    lbl_00134224 = delay;
    trig_cam_wobj = obj;
    YawVec3(fvector, d0, 3.141592654 - pyr[1]);
    PitchVec3(d0, d0, pyr[0]);
    lbl_00BED050[0] = pos[0];
    lbl_00BED050[1] = pos[1];
    lbl_00BED050[2] = pos[2];
    CamLookInDir(d0, trig_cam_mat);
    vibrators_off();
}

void TriggerCameraEnd(void)
{
    lbl_0013421C = 0;
    lbl_00134220 = 0;
    lbl_00134224 = 0;
    trig_cam_wobj = 0;
}

int TriggerCamUpdate(void)
{
    struct blitinst *b;
    int i;
    int x, y, z;

    if (!lbl_00134218)
        return 0;
    if (lbl_0013421C > 0) {
        lbl_0013421C -= vb_elapsed;
        return 0;
    }
    {
        StdCamFreeze();
        MBCameraUpdate(lbl_00BED050, trig_cam_mat);
        x = ((int *)lbl_00BED050)[0];
        y = ((int *)lbl_00BED050)[1];
        z = ((int *)lbl_00BED050)[2];
        ((int *)lbl_00BEB70C)[0] = x;
        ((int *)lbl_00BEB614)[0] = x;
        ((int *)lbl_00BEB70C)[1] = y;
        ((int *)lbl_00BEB614)[1] = y;
        ((int *)lbl_00BEB70C)[2] = z;
        ((int *)lbl_00BEB614)[2] = z;
        b = MBNewTempBlit(lbl_00BAE834, 0, 0, 0x200, lbl_00118F00);
        MBBlitSetColor(b, 0);
        MBBlitSetZ(b, 0.5f);
        b = MBNewTempBlit(lbl_00BAE834, 0, 0x130, 0x200, 0x50);
        MBBlitSetColor(b, 0);
        MBBlitSetZ(b, 0.5f);
        if (lbl_00BD4C40) {
            for (i = 0; i < 4; i++)
                MBBlitSetHide(lbl_00BD4CC0[i], 1);
        }
        lbl_00134220 -= vb_elapsed;
        if (lbl_00134220 <= 0) {
            if (lbl_00134224 > 0) {
                lbl_00134224 -= vb_elapsed;
                return lbl_00134218;
            }
            if (trig_cam_wobj == 0 || !(trig_cam_wobj[4] & 0x8000000)) {
                if (lbl_00134218 == 2)
                    EnablePlayerControls();
                lbl_00134218 = 0;
                if (lbl_00BD4C40) {
                    for (i = 0; i < 4; i++)
                        MBBlitSetHide(lbl_00BD4CC0[i], 0);
                }
                if ((AuxLevels & 2) != 0)
                    StdCamReturn();
                else
                    do_camera();
                lbl_00BEB70C[0] = lbl_00BEB73C[0];
                lbl_00BEB70C[1] = lbl_00BEB73C[1];
                lbl_00BEB70C[2] = lbl_00BEB73C[2];
                CameraNewPos(10);
            }
        }
    }
    return lbl_00134218;
}
