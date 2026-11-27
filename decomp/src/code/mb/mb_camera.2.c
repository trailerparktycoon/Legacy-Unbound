/* code\mb\mb_camera.c, MBCameraUpdate. Not matching (nonmatching.txt): the
 * original zeroes uvs[i][3] and invcammat[i][3] with immediates and keeps 0
 * in a register only from the pb_fix_camera_hack test to the cammat stores;
 * ours keeps 0 in ebp for the whole function, so uvs and invcammat swap ebp
 * and ebx. The x87 part matches. */

/* MboxWinPtr is still unnamed in symbols.txt (pb_tree.c uses the label). */
#define MboxWinPtr lbl_00B891C4
#include "mb/mb_window.h"
#include "mb/mb_pbview.h"

void pbApplyMatrix(float *dst, float *v, float (*m)[4]);
void pbCameraUpdate(float *pos, float *look);
void pbProjCalc(void);
void pbCameraCalc(void);
void CopyMat3(float (*src)[4], float (*dst)[4]);

extern int pb_use_mb_camera;
extern int pb_fix_camera_hack;
extern float pb_use_cam_pos[4];
extern float pb_use_cam_uvs[4][4];

void MBCameraUpdate(float *pos, float (*uvs)[4])
{
    float (*wcammat)[4] = MboxWinPtr->worldcammat;
    float (*invcammat)[4] = MboxWinPtr->invcammat;
    float (*cammat)[4] = MboxWinPtr->cammat;
    int i;

    for (i = 0; i < 3; i++)
        uvs[i][3] = 0.0f;
    uvs[3][3] = 1.0f;
    pbCameraUpdate(pos, uvs[2]);
    pb_use_mb_camera = 1;
    pb_use_cam_pos[0] = pos[0];
    pb_use_cam_pos[1] = -pos[1];
    pb_use_cam_pos[2] = pos[2];
    pb_use_cam_uvs[0][0] = uvs[0][0];
    pb_use_cam_uvs[0][1] = uvs[0][1];
    pb_use_cam_uvs[0][2] = uvs[0][2];
    pb_use_cam_uvs[1][0] = uvs[1][0];
    pb_use_cam_uvs[1][1] = uvs[1][1];
    pb_use_cam_uvs[1][2] = uvs[1][2];
    pb_use_cam_uvs[2][0] = uvs[2][0];
    pb_use_cam_uvs[2][1] = uvs[2][1];
    pb_use_cam_uvs[2][2] = uvs[2][2];
    pb_use_cam_uvs[3][0] = uvs[3][0];
    pb_use_cam_uvs[3][1] = uvs[3][1];
    pb_use_cam_uvs[3][2] = uvs[3][2];
    if (pb_fix_camera_hack) {
        if (pos[0] == 0.0f && pos[1] == 0.0f && pos[2] == 0.0f)
            pos[2] = -30.0f;
        else
            pb_fix_camera_hack = 0;
    }

    cammat[0][0] = 1.0f;
    cammat[0][1] = 0.0f;
    cammat[0][2] = 0.0f;
    cammat[1][0] = 0.0f;
    cammat[1][1] = 1.0f;
    cammat[1][2] = 0.0f;
    cammat[2][0] = 0.0f;
    cammat[2][1] = 0.0f;
    cammat[2][2] = 1.0f;
    cammat[3][0] = 0.0f;
    cammat[3][1] = 0.0f;
    cammat[3][2] = 0.0f;

    CopyMat3(uvs, wcammat);
    wcammat[3][0] = pos[0];
    wcammat[3][1] = pos[1];
    wcammat[3][2] = pos[2];
    wcammat[3][3] = 1.0f;

    for (i = 0; i < 3; i++) {
        invcammat[i][0] = uvs[0][i];
        invcammat[i][1] = uvs[1][i];
        invcammat[i][2] = uvs[2][i];
        invcammat[i][3] = 0.0f;
        invcammat[3][i] = pos[i];
    }
    invcammat[3][3] = 1.0f;
    {
        float x = -invcammat[3][0];
        float y = -invcammat[3][1];
        float z = -invcammat[3][2];

        invcammat[3][0] = x * invcammat[0][0] + y * invcammat[1][0] + z * invcammat[2][0];
        invcammat[3][1] = x * invcammat[0][1] + y * invcammat[1][1] + z * invcammat[2][1];
        invcammat[3][2] = x * invcammat[0][2] + y * invcammat[1][2] + z * invcammat[2][2];
    }
}
