/* code\mb\pb_tree.c: draws the scene tree. */
#include "mb/pb_tree.h"

void FatalErrorC(const char *str, unsigned int color);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void MulMat4(float (*a)[4], float (*b)[4], float (*dst)[4]);
void MulMat4Scale(float (*a)[4], float (*b)[4], float (*c)[4], float *sc);
void MulMat3(float (*b)[4], float (*a)[4], float (*c)[4]);
void ExtractScaleMat4(float (*m)[4], float *s);
void ScaleMat4Vec3(float (*a)[4], float (*b)[4], float *s);
void QuickYawMat(float (*mat)[4]);
void FaceCamMat(float (*mat)[4], float maxpitch);
void TopFaceMat(float (*mat)[4]);
void pbApplyMatrix(float *dst, float *v, float (*m)[4]);
int MBDrawObjectTest(struct mbnode *node, float (*mat)[4], int alphasort);
void MBSetupObject(struct mbnode *node, float (*mat)[4], float dist, float distadd, int alphasort);
int MBDrawPsysTest(struct mbnode *node, float (*mat)[4]);
void MBTraversePsys(struct mbnode *node, float (*mtx)[4]);
void MBDrawSortObjects(void);
void MBDrawDistObjects(void);
void MBDrawPsysObjects(void);
void MBDrawPolyInsts(struct mbnode *node);
void MBDrawBlits(struct mbnode *node);
void MBRenderText(void);
void InitSortObjects(void);
void pbNextTexPage(void);
void pbLoadPalettes(void);
void pbLoadLightMaps(void);
void pbPageEnd(int framedone);
/* folded into AudioEndGame by the retail link: an empty debug printf */
void AudioEndGame(const char *fmt);

extern struct mbnode *MBNodeHead;
extern int nBlit;
extern struct window *lbl_00B891C4;
extern int EnableDrawBlit, EnableDrawFont, EnableDrawPoly;
extern int EnableDrawPsys, EnableDrawSort, EnableDrawDist;

/* File statics in the original. */
extern int matrix_level;
extern float matrix_stack[64][4][4];
extern int node_flags[64];
extern unsigned int view_flag[0x180];
extern int skiped_nodes;
extern float alpha_tree_dist;
extern float alpha_tree_dist_add;
extern int clear_alpha_dist;
extern float camfacemat[4][4];

/* MBNodeSetVis and MBNodeIsVis are not in the retail image: SetVis is
 * inlined into pbRenderNode and IsVis is unused. */
static void MBNodeSetVis(int id, int vis)
{
    int i = id >> 5;
    int bit = id & 31;

    if (vis)
        view_flag[i] |= 1 << bit;
    else
        view_flag[i] &= ~(1 << bit);
}

static int MBNodeIsVis(int id)
{
    return view_flag[id >> 5] & (1 << (id & 31));
}

static void PushMatrix(struct mbnode *node)
{
    matrix_level++;
    if (matrix_level >= 64)
        FatalErrorC("PushMatrix: Too many levels", 0x800000);
    node_flags[matrix_level] = node_flags[matrix_level - 1];
    if (node->flags & 8) {
        MulMat4Scale(matrix_stack[matrix_level - 1], node->mat, matrix_stack[matrix_level], node->scale);
        node_flags[matrix_level] |= 2;
    } else {
        MulMat4(matrix_stack[matrix_level - 1], node->mat, matrix_stack[matrix_level]);
    }
}

static void CameraFace(int mode)
{
    float (*mat)[4] = matrix_stack[matrix_level];
    int flags = node_flags[matrix_level];
    PBGLOBAL *pbg_p = pbg;
    float tscale[3];

    switch (mode & 0xF000000) {
    case 0x1000000:
        FaceCamMat(mat, 0.0f);
        break;
    case 0x2000000:
        QuickYawMat(mat);
        break;
    case 0x3000000:
        FaceCamMat(mat, -1.0f);
        break;
    case 0x4000000:
        if (flags & 2) {
            ExtractScaleMat4(mat, tscale);
            MulMat3(camfacemat, pbg_p->cwin_p->icamera, mat);
            ScaleMat4Vec3(mat, mat, tscale);
        } else {
            MulMat3(camfacemat, pbg_p->cwin_p->icamera, mat);
        }
        break;
    case 0x5000000:
        FaceCamMat(mat, 0.2617994f);
        break;
    case 0x6000000:
        FaceCamMat(mat, 0.5235988f);
        break;
    case 0x7000000:
        FaceCamMat(mat, 0.7853982f);
        break;
    case 0x8000000:
        TopFaceMat(mat);
        break;
    }
}

static void pbRenderNode(struct mbnode *node)
{
    PBGLOBAL *pbg_p = pbg;
    int flags = node_flags[matrix_level];
    float (*mat)[4] = matrix_stack[matrix_level];
    float tpos[4];
    struct mbnode *parent;

    switch (node->type) {
    case ALPHATREE_NODE:
        if (alpha_tree_dist >= 0.0)
            AudioEndGame("ALPHATREE_NODE child of ALPHATREE_NODE");
        pbApplyMatrix(tpos, mat[3], pbg_p->cwin_p->world_screen);
        alpha_tree_dist = tpos[3];
        alpha_tree_dist_add = 0.0f;
        clear_alpha_dist = 1;
        break;
    case OBJECT_NODE:
        if (MBDrawObjectTest(node, mat, flags & 1)) {
            if (alpha_tree_dist >= 0.0) {
                MBSetupObject(node, mat, alpha_tree_dist, alpha_tree_dist_add, flags & 1);
                alpha_tree_dist_add -= 1.0;
            } else {
                MBSetupObject(node, mat, 0.0f, 0.0f, flags & 1);
            }
            parent = node->parent;
            if (parent && ((parent->flags & 1) || parent->type == NULL_NODE))
                MBNodeSetVis(parent->id, 1);
        } else {
            skiped_nodes++;
        }
        break;
    case PSYS_NODE:
        if (!MBDrawPsysTest(node, mat))
            skiped_nodes++;
        else if (EnableDrawPsys)
            MBTraversePsys(node, mat);
        break;
    case SORT_OBJECTS_NODE:
        if (EnableDrawSort)
            MBDrawSortObjects();
        break;
    case DIST_OBJECTS_NODE:
        if (EnableDrawDist)
            MBDrawDistObjects();
        break;
    case PSYS_DRAW_NODE:
        if (EnableDrawPsys)
            MBDrawPsysObjects();
        break;
    case POLY_NODE:
        if (EnableDrawPoly)
            MBDrawPolyInsts(node);
        break;
    case BLIT_NODE:
        if (EnableDrawBlit)
            MBDrawBlits(node);
        break;
    case FONT_NODE:
        if (EnableDrawFont)
            MBRenderText();
        break;
    case NOALPHASORT_NODE:
        node_flags[matrix_level] = flags & ~1;
        break;
    }
}

static int pbTraverseDrawObjects(struct mbnode *node, struct mbnode *last, int doparent)
{
    struct mbnode *parent = 0;

    if (doparent) {
        parent = node->parent;
        if (doparent == 2)
            node = node->next;
    }
    while (node) {
        if (node == last)
            return 1;
        if (node->flags & 2) {
            node = node->next;
            continue;
        }
        PushMatrix(node);
        if (node->flags & 0xF000000)
            CameraFace(node->flags);
        if (!(node->flags & 1))
            pbRenderNode(node);
        if (node->child && pbTraverseDrawObjects(node->child, last, 0))
            return 1;
        node = node->next;
        /* PopMatrix */
        matrix_level--;
        if (clear_alpha_dist) {
            alpha_tree_dist = -1.0f;
            clear_alpha_dist = 0;
        }
    }
    if (parent) {
        matrix_level--;
        if (pbTraverseDrawObjects(parent, last, 2))
            return 1;
    }
    return 0;
}

void pbTreeTraverse(void)
{
    /* init_geo_traverse */
    InitSortObjects();
    CopyMat4(lbl_00B891C4->cammat, matrix_stack[0]);
    node_flags[0] = 1;
    matrix_level = 0;
    alpha_tree_dist = -1.0f;
    clear_alpha_dist = 0;

    pbNextTexPage();
    pbLoadPalettes();
    pbLoadLightMaps();
    pbPageEnd(0);
    pbTraverseDrawObjects(MBNodeHead, 0, 1);
    nBlit = 0;
    pbPageEnd(1);
}

