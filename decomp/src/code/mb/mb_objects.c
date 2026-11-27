/* code\mb\mb_objects.c */

#include "mb/ml_lane.h"
#include "mb/mb_objects.h"
#include "mb/mb_window.h"
#include "mb/mb_pbview.h"
#include "shared/mb_model.h"

double sin(double);
double cos(double);
double atan2(double, double);
#pragma intrinsic(sin, cos, atan2)

#define PI 3.141592654
#define TWOPI 6.283185308

void CopyMat4(float (*src)[4], float (*dst)[4]);
void qsort(void *base, unsigned int num, unsigned int width,
           int (*cmp)(const void *, const void *));
void pbApplyMatrix(float *dst, float *v, float (*m)[4]);
void pbSendObjTextures(struct mbnode *node);
void pbDrawObject(float (*mtx)[4], struct mbnode *node, unsigned int *buffer);
void MBDrawPsys(struct mbnode *node, ViewObject *vo);
void pbGsSyncPath(int no_block, int timeout, char *from);
void pbBlitNewPage(void);
void MBEndBlits(void);
void YawMat3(float angle, float (*uv)[4]);
void PitchMat3(float angle, float (*uv)[4]);
void GetYawPitch(float *dvec, float *yawp, float *pitp);
float NormalVector(float *v);
int MBWorldSphereVisible(float *center_w, float radius);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);

extern window *lbl_00B891C4;
extern MBGLOBAL MboxGlobal;
extern int MboxCounts[12];
extern int EnableDrawPsys;
extern PBWINDEBUG *pb_window_debug;
extern float unitmat[4][4];

extern ViewObject sort_objects[0x400];
extern ViewObject dist_objects[0x100];
extern ViewObject psys_objects[0x100];
extern int sort_object_count;
extern int dist_object_count;
extern int psys_object_count;
extern float cam_yaw_sin;
extern float cam_yaw_cos;
extern int dbg_sync_sort_objects;
extern float ALPHADISTMAX;
extern float ALPHADIST2MAX;

extern struct mbnode *MBFirstParentNode;
extern struct mbnode *MBObjectParentNode;
extern struct mbnode *MBPreSortParentNode;
extern struct mbnode *MBSortObjParentNode;
extern struct mbnode *MBDistObjParentNode;
extern struct mbnode *MBLastObjParentNode;

extern char lbl_0012CF4C[]; /* sort objects overflow message */
extern char lbl_0012CF6C[]; /* dist objects overflow message */
extern char lbl_0012CF8C[]; /* psys objects overflow message */
extern char lbl_0012CFA8[]; /* pbGsSyncPath "from" tag */
extern char lbl_0012CFE0[]; /* MBSetObject bad index message */

#define ZATR_ADDFIRST 0x2000

static int CmpDist(ViewObject *va, ViewObject *vb)
{
    float d = vb->distsq - va->distsq;

    if (d > 0.0)
        return 1;
    if (d < 0.0)
        return -1;
    return 0;
}

void InitSortObjects(void)
{
    sort_object_count = 0;
    dist_object_count = 0;
    psys_object_count = 0;
}

int AddSortObject(float (*mat)[4], struct mbnode *node, float distsq)
{
    ViewObject *vo;

    if (sort_object_count >= 0x3FF) {
        Errorf(lbl_0012CF4C, sort_object_count);
        return 0;
    }
    if (distsq > 536870912.0f)
        distsq = 536870912.0f;
    vo = &sort_objects[sort_object_count++];
    CopyMat4(mat, vo->mat);
    vo->distsq = distsq + node->zsort_add;
    vo->node = node;
    vo->clipmask = MboxGlobal.ClipMask;
    if (node->flags & 0x100400)
        vo->distsq -= 30000.0;
    else if (node->flags & 0x400000)
        vo->distsq -= 20000.0;
    else if (node->flags & 0x80000)
        vo->distsq -= 10000.0;
    return 1;
}

int AddDistObject(float (*mat)[4], struct mbnode *node, float distsq)
{
    ViewObject *vo;

    if (dist_object_count >= 0xFF) {
        Errorf(lbl_0012CF6C, dist_object_count);
        return 0;
    }
    if (distsq > 536870912.0f)
        distsq = 536870912.0f;
    vo = &dist_objects[dist_object_count++];
    CopyMat4(mat, vo->mat);
    vo->distsq = distsq + node->zsort_add;
    vo->node = node;
    vo->clipmask = MboxGlobal.ClipMask;
    if (node->flags & 0x400000)
        vo->distsq *= 0.00001;
    else if (node->flags & 0x80000)
        vo->distsq *= 0.001;
    return 1;
}

int AddPsysObject(float (*mat)[4], struct mbnode *node)
{
    ViewObject *vo;

    if (psys_object_count >= 0xFF) {
        Errorf(lbl_0012CF8C, psys_object_count);
        return 0;
    }
    vo = &psys_objects[psys_object_count++];
    CopyMat4(mat, vo->mat);
    vo->distsq = 0.0f;
    vo->node = node;
    vo->clipmask = MboxGlobal.ClipMask;
    return 1;
}

static void drawSortObjSub2(int start, ViewObject *list, int end)
{
    ViewObject *vo = &list[start];
    struct mbnode *node;
    int i;

    for (i = start; i < end; i++, vo++) {
        node = vo->node;
        if (node->type == 12) {
        } else if (node->type == 14) {
            if (EnableDrawPsys)
                MBDrawPsys(node, vo);
        } else if (node->type == 2) {
            pbSendObjTextures(node);
            MboxGlobal.ClipMask = vo->clipmask;
            pbDrawObject(vo->mat, vo->node, 0);
            MboxCounts[7]++;
        }
        if (dbg_sync_sort_objects)
            pbGsSyncPath(0, 0, lbl_0012CFA8);
    }
}

static void DrawSortObjectsSub(ViewObject *list, int count, int sort)
{
    if (sort)
        qsort(list, count, sizeof(ViewObject),
              (int (*)(const void *, const void *))CmpDist);
    drawSortObjSub2(0, list, count);
}

void MBDrawSortObjects(void)
{
    DrawSortObjectsSub(sort_objects, sort_object_count, 1);
}

void MBDrawDistObjects(void)
{
    DrawSortObjectsSub(dist_objects, dist_object_count, 1);
}

void MBDrawPsysObjects(void)
{
    pbBlitNewPage();
    DrawSortObjectsSub(psys_objects, psys_object_count, 0);
    MBEndBlits();
}

static __inline float yawof(float *v) { return atan2(v[0], v[2]); }
void QuickYawMat(float (*mat)[4])
{
    window *w = lbl_00B891C4;
    double yaw;

    yaw = yawof(w->worldcammat[2]) + PI - yawof(mat[2]);
    if (yaw > PI)
        yaw -= TWOPI;
    else if (yaw <= -PI)
        yaw += TWOPI;
    YawMat3(yaw, mat);
}

void InitFrontFaceYaw(float *dv)
{
    float t;
    float yaw;

    GetYawPitch(dv, &yaw, &t);
    cam_yaw_sin = sin(yaw + PI);
    cam_yaw_cos = cos(yaw + PI);
}

void FaceCamMat(float (*mat)[4], float maxpitch)
{
    float yaw;
    float pitch0;
    float yaw0;
    float pitch;
    float dvec[3];
    window *w = lbl_00B891C4;

    dvec[0] = w->worldcammat[3][0] - mat[3][0];
    dvec[1] = w->worldcammat[3][1] - mat[3][1];
    dvec[2] = w->worldcammat[3][2] - mat[3][2];
    if (maxpitch != 0.0f) {
        GetYawPitch(mat[2], &yaw0, &pitch0);
        GetYawPitch(dvec, &yaw, &pitch);
        yaw = yaw - yaw0;
        pitch = pitch - pitch0;
        if (maxpitch > 0.0f) {
            if (pitch > maxpitch)
                pitch = maxpitch;
            else if (pitch < -maxpitch)
                pitch = -maxpitch;
        }
        YawMat3(yaw, mat);
        PitchMat3(pitch, mat);
    } else {
        yaw0 = atan2(mat[2][0], mat[2][2]);
        yaw = atan2(dvec[0], dvec[2]) - yaw0;
        YawMat3(yaw, mat);
    }
}

#define CROSS(a, b, c)                          \
    (c)[0] = (a)[1] * (b)[2] - (a)[2] * (b)[1]; \
    (c)[1] = (a)[2] * (b)[0] - (a)[0] * (b)[2]; \
    (c)[2] = (a)[0] * (b)[1] - (a)[1] * (b)[0]

void TopFaceMat(float (*mat)[4])
{
    float xuv[3];
    window *w = lbl_00B891C4;
    float d0, d1, d2;

    d0 = w->worldcammat[3][0] - mat[3][0];
    d1 = w->worldcammat[3][1] - mat[3][1];
    d2 = w->worldcammat[3][2] - mat[3][2];
    xuv[0] = d1 * mat[2][2] - d2 * mat[2][1];
    xuv[1] = d2 * mat[2][0] - d0 * mat[2][2];
    xuv[2] = d0 * mat[2][1] - d1 * mat[2][0];
    if (NormalVector(xuv) < 0.01) {
        mat[1][0] = 0.0f;
        mat[1][1] = 1.0f;
        mat[1][2] = 0.0f;
        CROSS(mat[1], mat[2], mat[0]);
    } else {
        mat[0][0] = xuv[0];
        mat[0][1] = xuv[1];
        mat[0][2] = xuv[2];
        CROSS(mat[2], xuv, mat[1]);
    }
}

void MBSetupObject(struct mbnode *node, float (*mat)[4], float dist,
                   float distadd, int alphasort)
{
    float res[4];
    double a;

    MboxCounts[0]++;
    MboxCounts[5]++;
    if (!MboxGlobal.ClipMask)
        MboxCounts[6]++;
    if (node->flags & 0x100400) {
        pbApplyMatrix(res, mat[3], MBV_CWIN_P->world_screen);
        a = res[3] * (255.0 / ((node->flags & 0x100000) ? ALPHADIST2MAX : ALPHADISTMAX));
        if (a < 255.0) {
            if (a < 0.0)
                node->alpha = 0;
            else
                node->alpha = (unsigned char)a;
            AddDistObject(mat, node, res[3] + distadd);
            return;
        }
        node->alpha = 0xFF;
    }
    if (alphasort && (node->flags & 0x800) &&
        (node->alpha || (node->flags & 0x40800000) ||
         (((ROMOBJECT *)node->data.p)->Flags & 1))) {
        pbApplyMatrix(res, mat[3], MBV_CWIN_P->world_screen);
        AddSortObject(mat, node, (dist == 0.0 ? res[3] : dist) + distadd);
        return;
    }
    pbSendObjTextures(node);
    pbDrawObject(mat, node, 0);
}

int MBDrawObjectTest(struct mbnode *node, float (*mat)[4], int alphasort)
{
    ROMOBJECT *ro = node->data.p;
    int invis = !MBWorldSphereVisible(mat[3], ro->BndRad);

    if ((!pb_window_debug->enable || !pb_window_debug->no_view_cull) && invis)
        return 0;
    if (node->flags & 0x100400)
        return 2;
    if (alphasort && (node->flags & 0x800) &&
        (node->alpha || (node->flags & 0x40800000) || (((ROMOBJECT *)node->data.p)->Flags & 1)))
        return 2;
    return 1;
}

void MBSetObject(struct mbnode *node, int mbidx)
{
    PBGLOBAL *g = pbg;
    MODELHEADER *h;

    if (mbidx < 0) {
        FatalErrorC(lbl_0012CFE0, 0x800000);
        node->index = mbidx;
        node->data.p = 0;
        return;
    }
    h = ((MBV_MODEL *)g->model_p)->info[mbidx >> 16].header;
    node->index = mbidx;
    node->data.p = &h->romobjs[mbidx & 0xFFFF];
    node->type = 2;
    node->flags &= ~1;
}
struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent,
                           unsigned int flags)
{
    struct mbnode *node;

    if (!parent)
        parent = (flags & ZATR_ADDFIRST) ? MBFirstParentNode : MBObjectParentNode;
    if (mbidx == -1)
        return MBNewNode(parent, mat, 1);
    node = MBNewNode(parent, mat, 2);
    if (node) {
        MBSetObject(node, mbidx);
        node->flags |= flags;
    }
    return node;
}

void MBInitObjects(int create)
{
    if (create) {
        MBFirstParentNode = MBNewNode(0, unitmat, 1);
        MBObjectParentNode = MBNewNode(0, unitmat, 1);
        MBPreSortParentNode = MBNewNode(0, unitmat, 1);
        MBSortObjParentNode = MBNewNode(0, unitmat, 7);
        MBDistObjParentNode = MBNewNode(0, unitmat, 8);
        MBLastObjParentNode = MBNewNode(0, unitmat, 8);
        MBObjectParentNode->flags |= 4;
        MBFirstParentNode->flags |= 4;
        MBSortObjParentNode->flags |= 4;
        MBDistObjParentNode->flags |= 4;
        MBLastObjParentNode->flags |= 4;
    } else {
        MBFirstParentNode = 0;
        MBObjectParentNode = 0;
        MBPreSortParentNode = 0;
        MBSortObjParentNode = 0;
        MBDistObjParentNode = 0;
        MBLastObjParentNode = 0;
    }
}
