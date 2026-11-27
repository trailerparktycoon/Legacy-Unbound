/* The whole of code\game\newcam.c: the game and debug cameras. Each
 * newcam unit includes it and keeps the functions in its .text range:
 * objfix drops the object's copies of the others (their symbols.txt names
 * lie outside the unit), and calls to them go to the unit or asm that holds
 * them. Compiling every unit from the whole file gives the register-argument
 * statics (LimitYawPitch, LimitTranslate, LimitDist, CamInit) the
 * conventions the original has. newcam.c owns the .data and .bss as real
 * statics (NEWCAM_OWN_DATA); the other units see externs, and statics.txt
 * exports the statics other units and asm use. DebugCamControlInputs,
 * CamLookInDir, LimitTranslate and DebugCamExtract are non-matching units
 * (nonmatching.txt: cl 9466 orders their x87 code differently from retail's
 * cl 9254). CalcDist and NewCamLimitPlayerDpos are still asm
 * (docs/matching.md, Parked), and so are the GetPlayerAvgPos and
 * CalcFrustrumNormals drafts. */
#include "shared/gdl_static.h"
#include "game/newcam.h"
#include "shared/player.h"
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"
#include "shared/mb_node.h"
#include "mb/mb_window.h"

double sin(double);
double cos(double);
double tan(double);
double sqrt(double);
#pragma intrinsic(sin, cos, tan, sqrt)

#define PI 3.141592654
#define TWOPI 6.283185308

/* struct CAMERA and struct camera_data: game/camera.h */
#include "game/camera.h"

/* Other files' data, by the labels the asm gives them: the camera, the
 * transmitter count and start transmitter (items.c), the player start,
 * the stage-info flag (sounds.c tests it), worldcol.c's water results. */
extern struct CAMERA lbl_00BEB5E0;
extern int lbl_00BD4994;
extern struct TRANSMITTER *lbl_00BD12BC;
extern int lbl_00BD4CF0;
extern window *lbl_00B891C4;
extern float lbl_00BB4F50[3];
extern float lbl_00BB4F48;
extern struct worldobj *lbl_00BB4F4C;   /* the floor test's object (pmotion.6.c): tested whole on 64-bit builds */
extern char lbl_00120EA4[];
extern char lbl_00120EDC[];
#define Cam lbl_00BEB5E0
#define NumTransmitters lbl_00BD4994
#define StartTransmitter lbl_00BD12BC
#define PlayerStartPos lbl_00BB4F50

extern float SPF;
extern unsigned __int64 AuxLevels;
extern float fvector[4];
extern float bvector[4];
extern float uvector[4];
extern float lvector[4];
extern int NumInGamePlayers;
extern float unitmat[4][4];
extern struct player players[4];
extern int cam_wait;
extern int paused;
extern int vb_elapsed;

float SlowNormalVector(float *v);
float NormalVector(float *v);
float fqdist(float x, float y);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void CopyMat4(float (*a)[4], float (*b)[4]);
void YawVec3(float *src, float *dst, float yaw);
void PitchVec3(float *src, float *dst, float pitch);
void DoShake(float *pos, float *attn);
void GetYawPitch(float *dir, float *yaw, float *pitch);
void MBWorldToScreen(float *screen, float *world);
void MBScreenToWorld(float *world, float *screen);
void FatalErrorC(const char *str, unsigned int color);
void xyprintfc(int color, int x, int y, char *fmt, ...);
void pbUpdateMatricies(void);
void write_stage_info(int wait);
struct mbnode *add_arrow(int color, int on, int flip, float *pyr, float *pos, float (*tmat)[4]);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
struct worldobj *PlayerWallCollide(float *startp, float *endp, float *collp, float rad);
int PlayerCollideFloor(struct player *pp, float *pos, float *dpos, float rad, float hht, int flag);
void TransGetYawPitch(struct TRANSMITTER *transmitter, float *yaw, float *pitch);
struct TRANSMITTER *GetTransmitter3D(float *pos);
int CamGetPlayerAvgPos(float *avgpos, int flags);
void CamLookInDir(float *lookdir, float (*mat)[4]);
float CalcDist(float *lookdir, float *attn, float yaw, float (*normal)[4], float maxDist);
int UpdateCam(struct newcam *cam);

#ifdef NEWCAM_OWN_DATA
/* .data, 0x120E5C-0x120EA4. spfmul_00120EA0 and oldlevels_001368D4 are
 * DebugCamControlInputs' function statics (named apart while it is asm). */
GDL_STATIC int CAM_HIST_SIZE = 9;
GDL_STATIC int MAX_ZOOM_FRAMES = 10;
GDL_STATIC float MAX_ATTN_ACCL[0x3] = {1.0f, 1.0f, 1.0f};
GDL_STATIC float MAX_DIST_ACCL = 3.0f;
GDL_STATIC float ZOOM_ADJUST = 10.0f;
GDL_STATIC float MAX_ZOOM_ADJUST = 4.0f;
GDL_STATIC float JITTER_THRESHHOLD_SQR = 0.005f;
GDL_STATIC int ADJUST_SPF = 1;
GDL_STATIC float ADJUST_MAX_RAD = 0.9375f;
GDL_STATIC float ADJUST_MAX_RAD_1PLAYER = 0.8f;
GDL_STATIC float MAX_ROT_DEG = 1.0f;
GDL_STATIC int CAM_ROT_FRAMES = 50;
GDL_STATIC float CAM_EPSILON = 0.0001f;
int CurTransmitter = -1;
int Cur3DTransmitter = -1;
GDL_STATIC float spfmul_00120EA0 = 0.5f;

/* .bss, 0x136550-0x1368DC. */
struct newcam *DebugCam = 0;
struct newcam DebugCamera = {0};
GDL_STATIC struct newcam StdCamera = {0};
struct newcam *StdCam = 0;
GDL_STATIC int ZOOM_FRAMES = 0;
unsigned char curTransAlpha = 0;
GDL_STATIC struct mbnode *CamAvgPosArrow = 0;
int newcam_inited = 0;
GDL_STATIC unsigned int newcam_mode = 0;
GDL_STATIC unsigned int joycam_levels = 0;
GDL_STATIC unsigned int oldlevels_001368D4 = 0;
GDL_STATIC int camPerformanceTest = 0;
#else
extern int CAM_HIST_SIZE;
extern int MAX_ZOOM_FRAMES;
extern float MAX_ATTN_ACCL[0x3];
extern float MAX_DIST_ACCL;
extern float ZOOM_ADJUST;
extern float MAX_ZOOM_ADJUST;
extern float JITTER_THRESHHOLD_SQR;
extern int ADJUST_SPF;
extern float ADJUST_MAX_RAD;
extern float ADJUST_MAX_RAD_1PLAYER;
extern float MAX_ROT_DEG;
extern int CAM_ROT_FRAMES;
extern float CAM_EPSILON;
extern int CurTransmitter;
extern float spfmul_00120EA0;
extern struct newcam StdCamera;
extern int ZOOM_FRAMES;
extern struct mbnode *CamAvgPosArrow;
extern unsigned int newcam_mode;
extern unsigned int joycam_levels;
extern unsigned int oldlevels_001368D4;
extern int camPerformanceTest;
#endif

#define DOT(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CROSS(a, b, c) \
    ((c)[0] = (a)[1] * (b)[2] - (a)[2] * (b)[1], \
     (c)[1] = (a)[2] * (b)[0] - (a)[0] * (b)[2], \
     (c)[2] = (a)[0] * (b)[1] - (a)[1] * (b)[0])

void CamReset(struct newcam *cam)
{
    int i;

    cam->yaw = 3.1415927f;
    cam->yaw_vel = 0.0f;
    cam->pitch = 0.0f;
    cam->pitch_vel = 0.0f;
    cam->dist = 0.0f;
    cam->dist_vel = 0.0f;
    cam->lookdir[0] = 0.0f;
    cam->lookdir[1] = 0.0f;
    cam->lookdir[2] = 0.0f;
    cam->attn[0] = 0.0f;
    cam->attn[1] = 0.0f;
    cam->attn[2] = 0.0f;
    cam->attn_vel_dir[0] = 0.0f;
    cam->attn_vel_dir[1] = 0.0f;
    cam->attn_vel_dir[2] = 0.0f;
    cam->attn_vel_dir_vel[0] = 0.0f;
    cam->attn_vel_dir_vel[1] = 0.0f;
    cam->attn_vel_dir_vel[2] = 0.0f;
    cam->normal[0][0] = 0.0f;
    cam->normal[0][1] = 0.0f;
    cam->normal[0][2] = 0.0f;
    cam->normal[1][0] = 0.0f;
    cam->normal[1][1] = 0.0f;
    cam->normal[1][2] = 0.0f;
    cam->normal[2][0] = 0.0f;
    cam->normal[2][1] = 0.0f;
    cam->normal[2][2] = 0.0f;
    cam->normal[3][0] = 0.0f;
    cam->normal[3][1] = 0.0f;
    cam->normal[3][2] = 0.0f;
    for (i = 0; i < 9; i++) {
        cam->histAttnPos[i][0] = 0.0f;
        cam->histAttnPos[i][1] = 0.0f;
        cam->histAttnPos[i][2] = 0.0f;
        cam->histDist[i] = 0.0f;
    }
    cam->histIndex = 0;
    cam->attn_dist = 0.0f;
    cam->attn_dist_vel = 0.0f;
    cam->viewdist = 0.0f;
    cam->hang = 1.0471976f;
    cam->aspect = 0.0f;
    resetStdCam = 0;
    ZOOM_FRAMES = MAX_ZOOM_FRAMES;
    cam->lastTransmitter = -1;
    cam->frameCount = 0.0f;
    CamAvgPosArrow = 0;
}

void DebugCamInit(void)
{
    DebugCam = &DebugCamera;
    CamReset(&DebugCamera);
    newcam_inited = 1;
}

/* Non-matching (newcam.6.1b.c): retail loads the register spf with
 * `fld st(n)` before each multiply and add, where cl 9466 folds it into
 * `fmul st(n)`, and pops it in the hang branch; the logic is the same. */
void DebugCamControlInputs(void)
{
    struct newcam *cam;
    float spf;
    float cosyaw, sinyaw, cospitch, sinpitch;

    spf = SPF > 0.0333 ? SPF : 0.0333;
    cam = DebugCam;
    cosyaw = cos(cam->yaw);
    sinyaw = sin(cam->yaw);
    cospitch = cos(cam->pitch);
    sinpitch = sin(cam->pitch);
    if (!newcam_mode)
        return;
    if (joycam_levels & 0x40000)
        CamReset(cam);
    if (joycam_levels == oldlevels_001368D4)
        spfmul_00120EA0 += 0.05;
    else
        spfmul_00120EA0 = 0.5f;
    spf *= spfmul_00120EA0;
    oldlevels_001368D4 = joycam_levels;
    if (joycam_levels & 0xc)
        cam->yaw += spf * 0.3490658504444445;
    if (joycam_levels & 0x3)
        cam->yaw -= spf * 0.3490658504444445;
    if (joycam_levels & 0xc0)
        cam->pitch += spf * 0.3490658504444445;
    if (joycam_levels & 0x30)
        cam->pitch -= spf * 0.3490658504444445;
    if (joycam_levels & 0x4000000) {
        cam->attn[0] -= cosyaw * spf * 10.0;
        cam->attn[2] += sinyaw * spf * 10.0;
    }
    if (joycam_levels & 0x1000000) {
        cam->attn[0] += cosyaw * spf * 10.0;
        cam->attn[2] -= sinyaw * spf * 10.0;
    }
    if (joycam_levels & 0x8000000) {
        cam->attn[0] += sinyaw * spf * 10.0;
        cam->attn[1] += sinpitch * spf * 10.0;
        cam->attn[2] += cosyaw * spf * 10.0;
    }
    if (joycam_levels & 0x2000000) {
        cam->attn[0] -= sinyaw * spf * 10.0;
        cam->attn[1] -= sinpitch * spf * 10.0;
        cam->attn[2] -= cosyaw * spf * 10.0;
    }
    if (joycam_levels & 0x400000) {
        cam->attn[0] -= sinpitch * sinyaw * spf * 10.0;
        cam->attn[1] += cospitch * spf * 10.0;
        cam->attn[2] -= sinpitch * cosyaw * spf * 10.0;
    }
    if (joycam_levels & 0x800000) {
        cam->attn[0] += sinpitch * sinyaw * spf * 10.0;
        cam->attn[1] -= cospitch * spf * 10.0;
        cam->attn[2] += sinpitch * cosyaw * spf * 10.0;
    }
    if (joycam_levels & 0x100000)
        cam->hang += spf;
    if (joycam_levels & 0x200000)
        cam->hang -= spf;
    cam->attn_ref[0] = cam->attn[0];
    cam->attn_ref[1] = cam->attn[1];
    cam->attn_ref[2] = cam->attn[2];
    if (cam->yaw > PI)
        cam->yaw -= TWOPI;
    else if (cam->yaw <= -PI)
        cam->yaw += TWOPI;
    if (cam->pitch > PI)
        cam->pitch -= TWOPI;
    else if (cam->pitch <= -PI)
        cam->pitch += TWOPI;
}

/* Non-matching (newcam.6.1b.c): one cross-product multiply takes its
 * operands in the other order; no spelling or operand order of up[1] /
 * mat[1][1] tried gives retail's. */
void CamLookInDir(float *lookdir, float (*mat)[4])
{
    float *dir = mat[2];
    float *up = mat[1];
    float *rt = mat[0];

    dir[0] = lookdir[0];
    dir[1] = lookdir[1];
    dir[2] = lookdir[2];
    if (SlowNormalVector(dir) < 0.001) {
        CopyMat3(unitmat, mat);
        return;
    }
    if (dir[0] * dir[0] + dir[2] * dir[2] < 0.0001) {
        if (dir[1] > 0.0f) {
            up[0] = fvector[0];
            up[1] = fvector[1];
            up[2] = fvector[2];
        } else {
            up[0] = bvector[0];
            up[1] = bvector[1];
            up[2] = bvector[2];
        }
    } else {
        up[0] = uvector[0];
        up[1] = uvector[1];
        up[2] = uvector[2];
    }
    rt[0] = dir[2] * mat[1][1] - dir[1] * up[2];
    rt[1] = dir[0] * up[2] - dir[2] * mat[1][0];
    rt[2] = dir[1] * up[0] - dir[0] * mat[1][1];
    SlowNormalVector(rt);
    up[0] = rt[2] * dir[1] - rt[1] * dir[2];
    up[1] = rt[0] * dir[2] - rt[2] * dir[0];
    up[2] = rt[1] * dir[0] - rt[0] * dir[1];
}

static void CalcLookdir(float *lookdir, float yaw, float pitch)
{
    YawVec3(fvector, lookdir, -yaw);
    PitchVec3(lookdir, lookdir, -pitch);
}

GDL_STATIC int LimitYawPitch(struct newcam *cam, float yaw, float pitch)
{
    float f;
    double d;
    double inv;

    if (ADJUST_SPF && !(SPF <= 0.0))
        f = SPF * 30.0;
    else
        f = 1.0f;
    if (Cur3DTransmitter != cam->lastTransmitter) {
        cam->lastTransmitter = Cur3DTransmitter;
        d = yaw - cam->yaw;
        if (d > PI)
            d -= TWOPI;
        else if (d <= -PI)
            d += TWOPI;
        inv = 1.0 / CAM_ROT_FRAMES;
        cam->yaw_vel = inv * d;
        d = pitch - cam->pitch;
        if (d > PI)
            d -= TWOPI;
        else if (d <= -PI)
            d += TWOPI;
        cam->frameCount = 0;
        cam->pitch_vel = inv * d;
    }
    if (cam->frameCount < CAM_ROT_FRAMES) {
        d = f * cam->yaw_vel + cam->yaw;
        if (d > PI)
            d -= TWOPI;
        else if (d <= -PI)
            d += TWOPI;
        cam->yaw = d;
        d = f * cam->pitch_vel + cam->pitch;
        if (d > PI)
            d -= TWOPI;
        else if (d <= -PI)
            d += TWOPI;
        cam->pitch = d;
        cam->frameCount += f;
        return 1;
    }
    return 0;
}

/* Non-matching (newcam.6.1c.c): the accumulator adds take another x87
 * order (fxch scheduling); same size, same logic. statics.txt exports it
 * for UpdateCam's unit. */
GDL_STATIC int LimitTranslate(struct newcam *cam, float *accl)
{
    float vel[3];
    float desiredVel[3];
    char i;
    double inv;

    desiredVel[0] = 0.0f;
    desiredVel[1] = 0.0f;
    desiredVel[2] = 0.0f;
    for (i = cam->histIndex; i < cam->histIndex + CAM_HIST_SIZE; i++) {
        vel[0] = cam->histAttnPos[i % CAM_HIST_SIZE][0] - cam->attn[0];
        vel[1] = cam->histAttnPos[i % CAM_HIST_SIZE][1] - cam->attn[1];
        vel[2] = cam->histAttnPos[i % CAM_HIST_SIZE][2] - cam->attn[2];
        desiredVel[0] += vel[0];
        desiredVel[1] += vel[1];
        desiredVel[2] += vel[2];
    }
    inv = 1.0 / CAM_HIST_SIZE;
    desiredVel[0] *= inv;
    desiredVel[1] *= inv;
    desiredVel[2] *= inv;
    cam->attn[0] += desiredVel[0];
    cam->attn[1] += desiredVel[1];
    cam->attn[2] += desiredVel[2];
    if (desiredVel[0] != 0.0 || desiredVel[1] != 0.0 || desiredVel[2] != 0.0)
        return 1;
    return 0;
}

static double RadToDeg(float a)
{
    double d = a * 180.0;
    return d * (1.0 / PI);
}

int CamUpdate(struct newcam *cam)
{
    double d;
    float s;

    CalcLookdir(cam->lookdir, cam->yaw, cam->pitch);
    DoShake(cam->pos, cam->attn);
    s = -cam->dist;
    cam->pos[0] = s * cam->lookdir[0] + cam->attn[0];
    cam->pos[1] = s * cam->lookdir[1] + cam->attn[1];
    cam->pos[2] = s * cam->lookdir[2] + cam->attn[2];
    CamLookInDir(cam->lookdir, cam->mat);
    CopyMat4(cam->mat, Cam.mat);
    Cam.wpos[0] = cam->pos[0];
    Cam.wpos[1] = cam->pos[1];
    Cam.wpos[2] = cam->pos[2];
    Cam.attn[0] = cam->attn[0];
    Cam.attn[1] = cam->attn[1];
    Cam.attn[2] = cam->attn[2];
    MBCameraUpdate(cam->pos, cam->mat);
    MBWindowSetHang(cam->hang);
    if (cam->aspect > 0.0) {
        d = cam->hang * 180.0;
        MBWindowProjection(d * (1.0 / PI), 1.0 / cam->aspect);
    }
    if (AuxLevels & 1) {
        xyprintfc(0xffff00, 1, 0x20, lbl_00120EA4,
            RadToDeg(cam->yaw), RadToDeg(cam->pitch),
            cam->dist, cam->viewdist, cam->attn[0], cam->attn[1], cam->attn[2]);
    }
    return 1;
}

/* Non-matching (newcam.6.1d.c): cl schedules the lookdir address and the
 * last copies apart. */
void DebugCamExtract(void)
{
    struct newcam *cam;

    if (!newcam_inited) {
        DebugCam = &DebugCamera;
        CamReset(&DebugCamera);
        newcam_inited = 1;
    }
    CopyMat3(lbl_00B891C4->worldcammat, DebugCam->mat);
    cam = DebugCam;
    cam->pos[0] = lbl_00B891C4->worldcammat[3][0];
    cam->pos[1] = lbl_00B891C4->worldcammat[3][1];
    cam->pos[2] = lbl_00B891C4->worldcammat[3][2];
    cam->lookdir[0] = cam->mat[2][0];
    cam->lookdir[1] = cam->mat[2][1];
    cam->lookdir[2] = cam->mat[2][2];
    cam->attn[0] = cam->pos[0];
    cam->attn[1] = cam->pos[1];
    cam->attn[2] = cam->pos[2];
    cam->dist = 0.0f;
    GetYawPitch(cam->lookdir, &cam->yaw, &cam->pitch);
}

struct TRANSMITTER *GetTransmitter3D(float *pos)
{
    float mindist2 = 0.0f;
    int best = -1;
    int i;
    float dx, dy, dz, d2;

    if (NumTransmitters <= 0)
        return 0;
    for (i = 0; i < NumTransmitters; i++) {
        if (Transmitters[i].attract || i == Cur3DTransmitter)
            continue;
        dx = pos[0] - Transmitters[i].pos[0];
        dy = pos[1] - Transmitters[i].pos[1];
        dz = pos[2] - Transmitters[i].pos[2];
        d2 = dx * dx + dy * dy + dz * dz;
        if (best < 0 || d2 < mindist2) {
            mindist2 = d2;
            best = i;
        }
    }
    if (Cur3DTransmitter >= 0) {
        dx = pos[0] - Transmitters[Cur3DTransmitter].pos[0];
        dy = pos[1] - Transmitters[Cur3DTransmitter].pos[1];
        dz = pos[2] - Transmitters[Cur3DTransmitter].pos[2];
        if (mindist2 <= (dx * dx + dy * dy + dz * dz) * 0.4444444444444444) {
            MBTreeSetAlpha(Transmitters[Cur3DTransmitter].node, 100, 0);
            Cur3DTransmitter = best;
        }
    } else {
        Cur3DTransmitter = best;
    }
    return &Transmitters[Cur3DTransmitter];
}

struct TRANSMITTER *GetTransmitter(float *pos)
{
    float mindist = 0.0f;
    int best = -1;
    int i;
    float dpos[3];
    float d;

    if (NumTransmitters <= 0)
        return 0;
    for (i = 0; i < NumTransmitters; i++) {
        if (Transmitters[i].attract || i == CurTransmitter)
            continue;
        dpos[0] = pos[0] - Transmitters[i].pos[0];
        dpos[2] = pos[2] - Transmitters[i].pos[2];
        d = fqdist(dpos[0], dpos[2]);
        if (best < 0 || d < mindist) {
            mindist = d;
            best = i;
        }
    }
    if (CurTransmitter >= 0) {
        dpos[0] = pos[0] - Transmitters[CurTransmitter].pos[0];
        dpos[2] = pos[2] - Transmitters[CurTransmitter].pos[2];
        if (mindist <= fqdist(dpos[0], dpos[2]) * 0.667)
            CurTransmitter = best;
    } else {
        CurTransmitter = best;
    }
#if !defined(_M_IX86)
    /* With no transmitter to pick (every one an attract one or the current
     * one), CurTransmitter is -1 and the original returns Transmitters[-1],
     * the 0x28 bytes before the array: pyr is Lookouts' last word and
     * OnRotator, as good as zero there. Return zeros. */
    if (CurTransmitter < 0) {
        static struct TRANSMITTER none;
        return &none;
    }
#endif
    return &Transmitters[CurTransmitter];
}

void CamMinMaxAvgPos(float *pos, float *min, float *max, int flags)
{
    float screenPos[4];

    if (flags & 1) {
        MBWorldToScreen(screenPos, pos);
    } else {
        screenPos[0] = pos[0];
        screenPos[1] = pos[1];
        screenPos[2] = pos[2];
    }
    min[0] = MIN(min[0], screenPos[0]);
    max[0] = MAX(max[0], screenPos[0]);
    min[1] = MIN(min[1], screenPos[1]);
    max[1] = MAX(max[1], screenPos[1]);
    min[2] = MIN(min[2], screenPos[2]);
    max[2] = MAX(max[2], screenPos[2]);
}

int CamGetPlayerAvgPos(float *avgpos, int flags)
{
    float pos[4];
    float max[4];
    float min[4];
    int n;
    int i;
    struct player *pp;
    struct camera_data *cd;

    max[0] = -1e20f;
    max[1] = -1e20f;
    max[2] = -1e20f;
    min[0] = 1e20f;
    min[1] = 1e20f;
    min[2] = 1e20f;
    n = 0;
    for (i = 0; i < 4; i++) {
        pp = &players[i];
        if (pp->anim_flag & 0x20)
            continue;
        if (pp->state != 1 && pp->state != 4)
            continue;
        n++;
        if (flags & 2)
            CamMinMaxAvgPos(pp->objgrp.worldmat[3], min, max, flags);
        if (flags & 4)
            CamMinMaxAvgPos(pp->objgrp.attn_pos, min, max, flags);
    }
    pos[0] = (min[0] + max[0]) * 0.5;
    pos[1] = (min[1] + max[1]) * 0.5;
    pos[2] = (min[2] + max[2]) * 0.5;
    if (flags & 1) {
        MBScreenToWorld(avgpos, pos);
    } else {
        avgpos[0] = pos[0];
        avgpos[1] = pos[1];
        avgpos[2] = pos[2];
    }
    cd = level_data->camera;
    avgpos[0] = avgpos[0] < cd->min[0] ? cd->min[0] : (avgpos[0] > cd->max[0] ? cd->max[0] : avgpos[0]);
    cd = level_data->camera;
    avgpos[1] = avgpos[1] < cd->min[1] ? cd->min[1] : (avgpos[1] > cd->max[1] ? cd->max[1] : avgpos[1]);
    cd = level_data->camera;
    avgpos[2] = avgpos[2] < cd->min[2] ? cd->min[2] : (avgpos[2] > cd->max[2] ? cd->max[2] : avgpos[2]);
    return n > 0;
}

/* Unchecked draft (newcam.7b.c). Retail stores every min/max update with
 * fld/fstp; cl 9466 turns `x = c ? x : y` on these locals into a
 * conditional store. A (double) cast on the kept arm (`c ? (double)x : y`)
 * gives retail's code there, but cl then picks another of the six for its
 * one register and spills n, where retail keeps n and max[2] in registers
 * and (double)n in a stack temp for the test and the divide. */
void GetPlayerAvgPos(float *avgpos, float *minp, float *maxp, int mode)
{
    float max[3];
    float min[3];
    float n = 0.0f;
    float *p;
    int i;
    double inv;

    avgpos[0] = 0.0f;
    avgpos[1] = 0.0f;
    avgpos[2] = 0.0f;
    max[0] = -1e20f;
    max[1] = -1e20f;
    max[2] = -1e20f;
    min[0] = 1e20f;
    min[1] = 1e20f;
    min[2] = 1e20f;
    for (i = 0; i < 4; i++) {
        if (players[i].state != 1)
            continue;
        if (players[i].anim_flag & 0x20)
            p = players[i].savepos;
        else
            p = players[i].objgrp.attn_pos;
        if (!mode) {
            avgpos[0] += p[0];
            avgpos[1] += p[1];
            avgpos[2] += p[2];
        } else {
            min[0] = MIN(min[0], p[0]);
            max[0] = MAX(max[0], p[0]);
            min[1] = MIN(min[1], p[1]);
            max[1] = MAX(max[1], p[1]);
            min[2] = MIN(min[2], p[2]);
            max[2] = MAX(max[2], p[2]);
        }
        n += 1.0;
    }
    if (n == 0.0) {
        avgpos[0] = PlayerStartPos[0];
        avgpos[1] = PlayerStartPos[1];
        avgpos[2] = PlayerStartPos[2];
    } else {
        inv = 1.0 / n;
        if (!mode) {
            avgpos[0] *= inv;
            avgpos[1] *= inv;
            avgpos[2] *= inv;
        } else {
            avgpos[0] = (min[0] + max[0]) * 0.5;
            avgpos[1] = (min[1] + max[1]) * 0.5;
            avgpos[2] = (min[2] + max[2]) * 0.5;
        }
    }
    if (minp) {
        minp[0] = min[0];
        minp[1] = min[1];
        minp[2] = min[2];
    }
    if (maxp) {
        maxp[0] = max[0];
        maxp[1] = max[1];
        maxp[2] = max[2];
    }
    if (mode == 2 && level_data && level_data->camera) {
        avgpos[0] = avgpos[0] < level_data->camera->min[0] ? level_data->camera->min[0] : (avgpos[0] > level_data->camera->max[0] ? level_data->camera->max[0] : avgpos[0]);
        avgpos[1] = avgpos[1] < level_data->camera->min[1] ? level_data->camera->min[1] : (avgpos[1] > level_data->camera->max[1] ? level_data->camera->max[1] : avgpos[1]);
        avgpos[2] = avgpos[2] < level_data->camera->min[2] ? level_data->camera->min[2] : (avgpos[2] > level_data->camera->max[2] ? level_data->camera->max[2] : avgpos[2]);
    }
}

/* Unchecked draft (newcam.7b.c). The PDB lists an rtVec sharing leftVec's
 * slot, and retail copies rbVec[2] from rtVec[2] with an integer mov, so
 * the original likely built ltVec/rtVec as lookdir +/- leftVec, copied
 * them to lbVec/rbVec and then added or took away upVec. That form, with
 * rtVec, comes to 624 bytes against 621; cl schedules the copies and
 * spills apart from retail. */
void CalcFrustrumNormals(float *lookdir, float *attn, float yaw, float (*normal)[4])
{
    float upLength;
    float leftLength;
    float ltVec[3];
    float lbVec[3];
    float rbVec[3];
    float leftVec[3];
    float upVec[3];

    YawVec3(lvector, leftVec, -yaw);
    CROSS(lookdir, leftVec, upVec);
    leftLength = tan(lbl_00B891C4->hviewang * 0.5);
    upLength = tan(lbl_00B891C4->vviewang * 0.5);
    leftVec[0] *= leftLength;
    leftVec[1] *= leftLength;
    leftVec[2] *= leftLength;
    upVec[0] *= upLength;
    upVec[1] *= upLength;
    upVec[2] *= upLength;
    ltVec[0] = lookdir[0] + leftVec[0] + upVec[0];
    ltVec[1] = lookdir[1] + leftVec[1] + upVec[1];
    ltVec[2] = lookdir[2] + leftVec[2] + upVec[2];
    lbVec[0] = lookdir[0] + leftVec[0] - upVec[0];
    lbVec[1] = lookdir[1] + leftVec[1] - upVec[1];
    lbVec[2] = lookdir[2] + leftVec[2] - upVec[2];
    rbVec[0] = lookdir[0] - leftVec[0] - upVec[0];
    rbVec[1] = lookdir[1] - leftVec[1] - upVec[1];
    rbVec[2] = lookdir[2] - leftVec[2] - upVec[2];
    leftVec[0] = lookdir[0] - leftVec[0] + upVec[0];
    leftVec[1] = lookdir[1] - leftVec[1] + upVec[1];
    leftVec[2] = lookdir[2] - leftVec[2] + upVec[2];
    CROSS(leftVec, ltVec, normal[0]);
    CROSS(ltVec, lbVec, normal[1]);
    CROSS(rbVec, leftVec, normal[2]);
    CROSS(lbVec, rbVec, normal[3]);
}

/* Parked (docs/matching.md): the dot-product operand orders. The tail
 * matches with minrad in a register temp and the last test as `<=`. Same
 * size as retail; only invDenom, nDotAttn and the players[0] terms take
 * other orders, and swapping operands in the source leaves the output
 * unchanged. */
float CalcDist(float *lookdir, float *attn, float yaw, float (*normal)[4], float maxDist)
{
    float dist;
    float invDenom;
    float nDotAttn;
    float minrad;
    int i, j;
    struct player *pp;

    CalcFrustrumNormals(lookdir, attn, yaw, normal);
    if (level_data->camera->minrad == level_data->camera->maxrad)
        return level_data->camera->minrad;
    if (NumInGamePlayers == 1) {
        if (!camPerformanceTest)
            return level_data->camera->minrad;
        return MAX_ZOOM_ADJUST + maxDist;
    }
    dist = 0.0f;
    for (i = 0; i < 4; i++) {
        invDenom = 1.0f / DOT(lookdir, normal[i]);
        nDotAttn = DOT(normal[i], attn);
        for (j = 0; j < 4; j++) {
            pp = &players[j];
            if (pp->anim_flag & 0x20)
                continue;
            if (pp->state != 1 && pp->state != 4)
                continue;
            dist = MAX(dist, (nDotAttn - DOT(normal[i], pp->objgrp.attn_pos)) * invDenom);
            dist = MAX(dist, (nDotAttn - DOT(normal[i], pp->objgrp.worldmat[3])) * invDenom);
        }
    }
    if (!level_data->camera)
        FatalErrorC(lbl_00120EDC, 0x800000);
    minrad = level_data->camera->minrad;
    if (dist <= minrad - ZOOM_ADJUST && minrad < maxDist)
        return level_data->camera->minrad;
    if (dist <= maxDist - ZOOM_ADJUST)
        return dist + ZOOM_ADJUST;
    if (dist <= maxDist - MAX_ZOOM_ADJUST)
        return maxDist;
    return dist + MAX_ZOOM_ADJUST;
}

GDL_STATIC int LimitDist(struct newcam *cam, float accl)
{
    float sum = 0.0f;
    char i;

    for (i = cam->histIndex; i < cam->histIndex + CAM_HIST_SIZE; i++)
        sum += cam->histDist[i % CAM_HIST_SIZE] - cam->dist;
    sum /= CAM_HIST_SIZE;
    cam->dist += sum;
    return sum != 0.0;
}

void StdCamFreeze(void)
{
    resetStdCam = 1;
}

void StdCamReturn(void)
{
    double d;

    MBCameraUpdate(StdCam->pos, StdCam->mat);
    MBWindowSetHang(StdCam->hang);
    if (StdCam->aspect > 0.0) {
        d = StdCam->hang * 180.0;
        MBWindowProjection(d * (1.0 / PI), 1.0 / StdCam->aspect);
    }
}

void StdCamAddAvgArrow(int cam_arrows_on)
{
    float tmat[4][4];
    float startPos[4] = {0, 0, 0, 0};

    if (cam_arrows_on) {
        if (!CamAvgPosArrow) {
            CamAvgPosArrow = add_arrow(2, 1, 0, fvector, startPos, tmat);
            MBTreeSetAlpha(CamAvgPosArrow, 0, 0);
        }
        MBTreeClearFlags(CamAvgPosArrow, 2, 0);
    } else if (CamAvgPosArrow) {
        MBRemoveNode(CamAvgPosArrow, 1);
        CamAvgPosArrow = 0;
    }
}

void TransGetYawPitch(struct TRANSMITTER *transmitter, float *yaw, float *pitch)
{
    float y;

    if (transmitter) {
        y = transmitter->pyr[1] - PI;
        if (y > PI)
            y -= TWOPI;
        else if (y <= -PI)
            y += TWOPI;
        *yaw = y;
        *pitch = -transmitter->pyr[0];
    } else {
        *yaw = 0;
        *pitch = 0;
    }
    if (NumInGamePlayers > 1)
        *pitch = -level_data->camera->minpitch > *pitch ? *pitch : -level_data->camera->minpitch;
}

/* Parked (docs/matching.md): pp lands in edi rather than ebx, the loop
 * counter and dy take other stack slots and the dot products load their
 * operands in other orders. */
int NewCamLimitPlayerDpos(struct newcam *cam, struct player *pp, float *dpos, int slideok)
{
    float bogusPos[3];
    float relNextPos[3];
    float norm2d[3];
    float relFeetPos[3];
    float npos[3];
    float maxPos[3];
    float d, dy;
    int n, res;

    d = -cam->cur_max_dist;
    bogusPos[0] = d * cam->lookdir[0] + cam->attn[0];
    bogusPos[1] = d * cam->lookdir[1] + cam->attn[1];
    bogusPos[2] = d * cam->lookdir[2] + cam->attn[2];
    dy = dpos[1];
    res = 1;
    relNextPos[0] = pp->objgrp.worldmat[3][0] + dpos[0];
    relNextPos[1] = pp->objgrp.worldmat[3][1] + dpos[1];
    relNextPos[2] = pp->objgrp.worldmat[3][2] + dpos[2];
    relNextPos[0] -= bogusPos[0];
    relNextPos[1] -= bogusPos[1];
    relNextPos[2] -= bogusPos[2];
    relFeetPos[0] = pp->objgrp.coll_pos[0] + dpos[0];
    relFeetPos[1] = dpos[1] + pp->objgrp.coll_pos[1];
    relFeetPos[2] = dpos[2] + pp->objgrp.coll_pos[2];
    relFeetPos[0] -= bogusPos[0];
    relFeetPos[1] -= bogusPos[1];
    relFeetPos[2] -= bogusPos[2];
    for (n = 0; n < 4; n++) {
        if (n == 3) {
            relFeetPos[0] = relNextPos[0];
            relFeetPos[1] = relNextPos[1];
            relFeetPos[2] = relNextPos[2];
        }
        if (DOT(relFeetPos, cam->normal[n]) > 0.0) {
            res = 5;
            norm2d[0] = cam->normal[n][0];
            norm2d[1] = 0;
            norm2d[2] = cam->normal[n][2];
            NormalVector(norm2d);
            if (DOT(cam->normal[n], dpos) > 0.0) {
                dy = 0;
                if (!slideok) {
                    dpos[0] = 0; dpos[1] = 0; dpos[2] = 0;
                } else {
                    d = -DOT(norm2d, dpos);
                    dpos[0] += norm2d[0] * d;
                    dpos[1] += d * norm2d[1];
                    dpos[2] += d * norm2d[2];
                    npos[0] = dpos[0] + pp->objgrp.coll_pos[0];
                    npos[1] = dpos[1] + pp->objgrp.coll_pos[1];
                    npos[2] = dpos[2] + pp->objgrp.coll_pos[2];
                    if (PlayerWallCollide(pp->objgrp.coll_pos, npos, maxPos, pp->rad)
                        || PlayerCollideFloor(pp, pp->objgrp.coll_pos, dpos, pp->rad, pp->hht, 1) <= 0) {
                        dpos[0] = 0; dpos[1] = 0; dpos[2] = 0;
                    }
                    d = DOT(dpos, cam->normal[n]);
                    if (d * d > DOT(dpos, dpos) * (CAM_EPSILON * CAM_EPSILON)) {
                        dpos[0] = 0; dpos[1] = 0; dpos[2] = 0;
                    }
                    if (lbl_00BB4F4C)
                        pp->watery = lbl_00BB4F48;
                    else
                        pp->watery = pp->floory;
                }
            }
        }
    }
    dpos[1] = dy;
    return res;
}

void StdCamLimitPlayerDpos(struct player *pp, float *dpos, int slideok)
{
    NewCamLimitPlayerDpos(StdCam, pp, dpos, slideok);
}

void DebugCamUpdate(void)
{
    if (!newcam_inited) {
        DebugCam = &DebugCamera;
        CamReset(&DebugCamera);
        newcam_inited = 1;
    }
    MBTreeSetAlpha(Transmitters[Cur3DTransmitter].node, curTransAlpha, 0);
    curTransAlpha += 8;
    DebugCamControlInputs();
    CamUpdate(DebugCam);
}

static void CamInit(struct newcam *cam, struct TRANSMITTER *transmitter)
{
    float yaw;
    float pitch;
    float avgpos[4];
    float dx, dy, dz;

    TransGetYawPitch(transmitter, &yaw, &pitch);
    CalcLookdir(cam->lookdir, yaw, pitch);
    cam->yaw = yaw;
    cam->pitch = pitch;
    if (transmitter) {
        cam->pos[0] = transmitter->pos[0];
        cam->pos[1] = transmitter->pos[1];
        cam->pos[2] = transmitter->pos[2];
    }
    cam->cur_max_dist = level_data->camera->maxrad;
    CamLookInDir(cam->lookdir, cam->mat);
    MBCameraUpdate(cam->pos, cam->mat);
    MBWindowSetHang(cam->hang);
    if (cam->aspect > 0.0)
        MBWindowProjection(RadToDeg(cam->hang), 1.0 / cam->aspect);
    CamGetPlayerAvgPos(avgpos, 4);
    dx = cam->pos[0] - avgpos[0];
    dy = cam->pos[1] - avgpos[1];
    dz = cam->pos[2] - avgpos[2];
    cam->dist = sqrt(dx * dx + dy * dy + dz * dz);
    cam->attn[0] = cam->dist * cam->lookdir[0] + cam->pos[0];
    cam->attn[1] = cam->dist * cam->lookdir[1] + cam->pos[1];
    cam->attn[2] = cam->dist * cam->lookdir[2] + cam->pos[2];
}

/* The file statics are external outside newcam.c: pragma a gives back the
 * single CamAvgPosArrow load the original has with them static. */
#pragma optimize("a", on)
int UpdateCam(struct newcam *cam)
{
    float yaw;
    float pitch;
    float avgpos[4];
    struct TRANSMITTER *transmitter;
    int yp, tr, dist;

    if (!CamGetPlayerAvgPos(avgpos, 5))
        return 1;
    cam->histIndex = (cam->histIndex + 1) % CAM_HIST_SIZE;
    cam->histAttnPos[cam->histIndex][0] = avgpos[0];
    cam->histAttnPos[cam->histIndex][1] = avgpos[1];
    cam->histAttnPos[cam->histIndex][2] = avgpos[2];
    CamGetPlayerAvgPos(avgpos, 2);
    transmitter = GetTransmitter3D(avgpos);
    MBTreeSetAlpha(Transmitters[Cur3DTransmitter].node, curTransAlpha, 0);
    curTransAlpha += 8;
    if (CamAvgPosArrow) {
        CopyMat4(unitmat, CamAvgPosArrow->mat);
        CamAvgPosArrow->mat[3][0] = avgpos[0];
        CamAvgPosArrow->mat[3][1] = avgpos[1];
        CamAvgPosArrow->mat[3][2] = avgpos[2];
    }
    TransGetYawPitch(transmitter, &yaw, &pitch);
    yp = LimitYawPitch(cam, yaw, pitch);
    tr = LimitTranslate(cam, MAX_ATTN_ACCL);
    if (level_data->camera->minrad >= level_data->camera->maxrad)
        cam->cur_max_dist = level_data->camera->minrad;
    else if (NumInGamePlayers == 1 && !camPerformanceTest)
        cam->cur_max_dist = ADJUST_MAX_RAD_1PLAYER * level_data->camera->minrad;
    else if (!transmitter->delay)
        cam->cur_max_dist = ADJUST_MAX_RAD * level_data->camera->maxrad;
    else
        cam->cur_max_dist = transmitter->delay;
    cam->histDist[cam->histIndex] = CalcDist(cam->lookdir, cam->histAttnPos[cam->histIndex],
        cam->yaw, cam->normal, cam->cur_max_dist);
    dist = LimitDist(cam, MAX_DIST_ACCL);
    CamUpdate(cam);
    if (dist || yp || tr)
        return 1;
    return 0;
}
#pragma optimize("a", off)

static void __cdecl CalcDestination(struct newcam *cam)
{
    int i;
    int still;
    int moved;

    i = 0;
    still = 0;
    while (still < CAM_HIST_SIZE) {
        if (i >= 100)
            break;
        moved = UpdateCam(cam);
        pbUpdateMatricies();
        if (moved)
            still = 0;
        else
            still++;
        i++;
    }
}

void StdCamInit(int comeback)
{
    float avgpos[4];
    struct TRANSMITTER *transmitter;

    StdCam = &StdCamera;
    if (comeback) {
        CamReset(StdCam);
        CamGetPlayerAvgPos(avgpos, 2);
        transmitter = GetTransmitter3D(avgpos);
        TransGetYawPitch(transmitter, &StdCam->yaw, &StdCam->pitch);
        CalcLookdir(StdCam->lookdir, StdCam->yaw, StdCam->pitch);
        StdCam->attn[0] = avgpos[0];
        StdCam->attn[1] = avgpos[1];
        StdCam->attn[2] = avgpos[2];
        StdCam->dist = level_data->camera->minrad;
        StdCam->cur_max_dist = level_data->camera->maxrad;
        StdCam->pos[0] = (float)(-StdCam->dist) * StdCam->lookdir[0] + StdCam->attn[0];
        StdCam->pos[1] = (float)(-StdCam->dist) * StdCam->lookdir[1] + StdCam->attn[1];
        StdCam->pos[2] = (float)(-StdCam->dist) * StdCam->lookdir[2] + StdCam->attn[2];
        CamLookInDir(StdCam->lookdir, StdCam->mat);
        MBCameraUpdate(StdCam->pos, StdCam->mat);
        MBWindowSetHang(StdCam->hang);
        if (StdCam->aspect > 0.0)
            MBWindowProjection(RadToDeg(StdCam->hang), 1.0 / StdCam->aspect);
        pbUpdateMatricies();
        CalcDestination(StdCam);
    } else {
        CamReset(StdCam);
        CamInit(StdCam, StartTransmitter);
    }
}

static void StdCamStartUpdate(void)
{
    struct newcam dCam;
    double inv;
    double d;
    int i;

    if (ZOOM_FRAMES == MAX_ZOOM_FRAMES) {
        CamReset(&dCam);
        CamInit(&dCam, StartTransmitter);
        CalcDestination(&dCam);
        d = dCam.yaw - StdCam->yaw;
        if (d > PI)
            d -= TWOPI;
        else if (d <= -PI)
            d += TWOPI;
        inv = 1.0 / MAX_ZOOM_FRAMES;
        StdCam->yaw_vel = inv * d;
        d = dCam.pitch - StdCam->pitch;
        if (d > PI)
            d -= TWOPI;
        else if (d <= -PI)
            d += TWOPI;
        StdCam->pitch_vel = inv * d;
        StdCam->dist_vel = (dCam.dist - StdCam->dist) / MAX_ZOOM_FRAMES;
        StdCam->attn_vel_dir[0] = dCam.attn[0] - StdCam->attn[0];
        StdCam->attn_vel_dir[1] = dCam.attn[1] - StdCam->attn[1];
        StdCam->attn_vel_dir[2] = dCam.attn[2] - StdCam->attn[2];
        StdCam->attn_vel_dir[0] *= inv;
        StdCam->attn_vel_dir[1] *= inv;
        StdCam->attn_vel_dir[2] *= inv;
    }
    d = StdCam->yaw_vel + StdCam->yaw;
    if (d > PI)
        d -= TWOPI;
    else if (d <= -PI)
        d += TWOPI;
    StdCam->yaw = d;
    d = StdCam->pitch_vel + StdCam->pitch;
    if (d > PI)
        d -= TWOPI;
    else if (d <= -PI)
        d += TWOPI;
    StdCam->pitch = d;
    StdCam->dist += StdCam->dist_vel;
    StdCam->attn[0] += StdCam->attn_vel_dir[0];
    StdCam->attn[1] += StdCam->attn_vel_dir[1];
    StdCam->attn[2] += StdCam->attn_vel_dir[2];
    StdCam->histIndex = (StdCam->histIndex + 1) % CAM_HIST_SIZE;
    StdCam->histAttnPos[StdCam->histIndex][0] = StdCam->attn[0];
    StdCam->histAttnPos[StdCam->histIndex][1] = StdCam->attn[1];
    StdCam->histAttnPos[StdCam->histIndex][2] = StdCam->attn[2];
    StdCam->histDist[StdCam->histIndex] = StdCam->dist;
    CamUpdate(StdCam);
    if (ZOOM_FRAMES <= 0) {
        for (i = 0; i < 9; i++) {
            UpdateCam(StdCam);
            pbUpdateMatricies();
        }
        ZOOM_FRAMES--;
        lbl_00BD4CF0 = 0;
        cam_wait = 0;
    }
    ZOOM_FRAMES--;
}

static int StdCamStartStage(void)
{
    if (game_mode != 0x4010)
        return 1;
    if (cam_wait > 2)
        cam_wait = 2;
    write_stage_info(cam_wait);
    if (cam_wait == 1)
        StdCamStartUpdate();
    return cam_wait > 0;
}

int StdCamUpdate(void)
{
    if (!paused && vb_elapsed) {
        if (!StdCam)
            StdCamInit(0);
        if (!StdCamStartStage()) {
            if (resetStdCam) {
                resetStdCam = 0;
                StdCamReturn();
                return 1;
            }
            UpdateCam(StdCam);
        }
    }
    return 1;
}
