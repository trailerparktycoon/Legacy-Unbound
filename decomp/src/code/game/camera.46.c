/* code\game\camera.c, part 46: get_cam_wpos (0x247E0-0x24CB0), which
 * StandardCamera calls with the camera number on the stack. The matching
 * camera-46 result. It was written from the asm in camera.29.c for the
 * 64-bit builds. Non-matching, registers only: cl 9466 keeps a zero in a
 * register for the whole function where the original only does so after the
 * first block (as in MBCameraUpdate). It includes camera_28_whole.c so cl sees
 * cam_collide_to_all_targets (register argument) as camera.28b.c does. */

#include "camera_28_whole.c"

void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);

extern int lbl_00BEBFA8;                 /* multiplayer-style camera flag */
extern int lbl_00BEBFB0;                 /* yaw_mode */
extern float lbl_00BEB5BC;               /* yaw_dest */
extern int cam_wait;
extern float yaw_off[4];
extern unsigned int vb_elapsed;
extern int lbl_00134284;                 /* rot_dir */
extern int lbl_00134298;                 /* yaw_timer */
extern int lbl_001342EC;                 /* pitch_dir */
extern int lbl_00134330[4];              /* camhit_flag */
extern int lbl_00134340;                 /* WindowBottomLim */

#define Cam lbl_00BEB5E0

/* The original steps its direction index as (dir & 3) + 1, so after
 * direction 3 it reads and writes camhit_flag[4], which is WindowBottomLim
 * in the original's layout. The 64-bit builds avoid indexing past the
 * array. */
#ifdef _MSC_VER
#define camhit_flag(dir) (lbl_00134330 + (dir))
#else
static int *camhit_flag(int dir)
{
    return dir < 4 ? &lbl_00134330[dir] : &lbl_00134340;
}
#endif

/* Places the camera radius back along its pitch and yaw from the look
 * point; with no transmitter, turns away from walls that hide the targets
 * and pitches up or down out of them. */
void get_cam_wpos(int num)
{
    struct CAMERA *c = &Cam[num];
    float svec[3], delta[3], bak[3];
    float XYxform[4][4];
    float pitch_bak;
    int i, dir, n, d, rd;

    c->old_wpos[0] = c->wpos[0];
    c->old_wpos[1] = c->wpos[1];
    c->old_wpos[2] = c->wpos[2];
    if (!lbl_00BEBFA8 && lbl_00134298 <= 0) {
        dir = lbl_00BEBFB0;
        lbl_00134330[0] = 0;
        lbl_00134330[1] = 0;
        lbl_00134330[2] = 0;
        lbl_00134330[3] = 0;
        for (i = 4; i != 0; i--) {
            CreateYPRMatrix(XYxform, c->pyr);
            svec[0] = 0;
            svec[1] = 0;
            svec[2] = c->radius;
            WorldVector(svec, delta, XYxform);
            c->wpos[0] = delta[0] + c->attn[0];
            c->wpos[1] = delta[1] + c->attn[1];
            c->wpos[2] = delta[2] + c->attn[2];
            *camhit_flag(dir) = cam_collide_to_all_targets(num);
            c->pyr[1] += PI / 2;
            c->pyr[1] = c->pyr[1] > PI ? c->pyr[1] - 2 * PI
                      : c->pyr[1] <= -PI ? c->pyr[1] + 2 * PI : c->pyr[1];
            dir = (dir & 3) + 1;
        }
        dir = lbl_00BEBFB0;
        if (lbl_00134330[dir]) {
            /* turn to the nearest direction with no hit */
            n = (dir - 1) & 3;
            for (i = 0; i < 4; i++) {
                if (n != dir && !*camhit_flag(n))
                    break;
                n = (n & 3) + 1;
            }
            if (i < 4) {
                d = n - dir;
                rd = 1;
                cam_wait = 1;
                if (d != 1 && d != -3)
                    rd = -1;
                lbl_00134284 = rd;
                lbl_00BEB5BC = yaw_off[dir];
                lbl_00BEBFB0 = (rd + dir) & 3;
                if (d == 2 || d == -2)
                    lbl_00134298 = 0;
                else
                    lbl_00134298 = 360;
            }
        }
    }

    CreateYPRMatrix(XYxform, c->pyr);
    svec[0] = 0;
    svec[1] = 0;
    svec[2] = c->radius;
    WorldVector(svec, delta, XYxform);
    c->wpos[0] = bak[0] = delta[0] + c->attn[0];
    c->wpos[1] = bak[1] = delta[1] + c->attn[1];
    c->wpos[2] = bak[2] = delta[2] + c->attn[2];
    pitch_bak = c->pyr_delta[0];
    if (lbl_00BEBFA8)
        return;

    if (!cam_collide_to_all_targets(num)) {
        /* clear of walls for a while: ease the pitch back */
        if (c->timer >= 0)
            c->timer -= vb_elapsed;
        if (c->timer >= 0)
            return;
        if (lbl_001342EC > 0) {
            if (c->pyr_delta[0] <= 0) {
                c->pyr_delta[0] = 0;
                return;
            }
            c->pyr_delta[0] -= 0.02f;
            if (c->pyr_delta[0] < 0)
                c->pyr_delta[0] = 0;
            c->pyr[0] -= 0.02f;
        } else {
            if (c->pyr_delta[0] >= 0) {
                c->pyr_delta[0] = 0;
                return;
            }
            c->pyr_delta[0] += 0.02f;
            if (c->pyr_delta[0] > 0)
                c->pyr_delta[0] = 0;
            c->pyr[0] += 0.02f;
        }
        CreateYPRMatrix(XYxform, c->pyr);
        svec[0] = 0;
        svec[1] = 0;
        svec[2] = c->radius;
        WorldVector(svec, delta, XYxform);
        c->wpos[0] = delta[0] + c->attn[0];
        c->wpos[1] = delta[1] + c->attn[1];
        c->wpos[2] = delta[2] + c->attn[2];
        if (cam_collide_to_all_targets(num)) {
            c->pyr_delta[0] = pitch_bak;
            c->wpos[0] = bak[0];
            c->wpos[1] = bak[1];
            c->wpos[2] = bak[2];
        }
    } else {
        /* pitch out of the wall */
        c->timer += vb_elapsed;
        if (c->timer > 180)
            c->timer = 180;
        if (lbl_001342EC > 0) {
            if (c->pyr[0] <= 1.5473056684955555) {
                c->pyr_delta[0] += 0.02f;
                c->pyr[0] += 0.02f;
                CreateYPRMatrix(XYxform, c->pyr);
                svec[0] = 0;
                svec[1] = 0;
                svec[2] = c->radius;
                WorldVector(svec, delta, XYxform);
                c->wpos[0] = delta[0] + c->attn[0];
                c->wpos[1] = delta[1] + c->attn[1];
                c->wpos[2] = delta[2] + c->attn[2];
            }
        } else {
            if (c->pyr[0] >= (double)0.02f) {
                c->pyr_delta[0] -= 0.02f;
                c->pyr[0] -= 0.02f;
                CreateYPRMatrix(XYxform, c->pyr);
                svec[0] = 0;
                svec[1] = 0;
                svec[2] = c->radius;
                WorldVector(svec, delta, XYxform);
                c->wpos[0] = delta[0] + c->attn[0];
                c->wpos[1] = delta[1] + c->attn[1];
                c->wpos[2] = delta[2] + c->attn[2];
            }
        }
    }
}
