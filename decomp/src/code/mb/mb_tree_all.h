/* code\mb\mb_tree.c from MBNodeInsert to MBTreeInit, as one source the
 * mb_tree units from 0x9CF40 include, each keeping the functions in its
 * .text range (cc.py drops the copies of the others). Compiling them
 * together gives MBNodeInit, a static, the convention its callers use in
 * the original: the node in esi. statics.txt exports it. MBCreateNode,
 * static in the original, is defined in mb_tree.c.
 *
 * Other compilers keep every function a unit compiles, so there each
 * function is compiled only in the unit that owns it (MB_TREE_UNIT):
 * MBNodeInsert in mb_tree.c, MBNodeInit and MBNewNode in mb_tree.5.c,
 * MBTreeInit in mb_tree.6.c. */
#include "shared/gdl_static.h"
#include "mb/mb_pbview.h"
#include "mb/ml_lane.h"
#include "shared/mb_node.h"

extern int MBNumNodes;
extern struct mbnode *MBNodeHead;
extern struct mbnode *MBEmptyNodes;
extern float unitvector[4];
extern float unitmat[4][4];

extern struct mbnode *MBPsysDrawNode;
extern struct mbnode *MBFontNode;
extern struct mbnode *MBPsysDeletedNodes;
extern struct mbnode *MBFirstParentNode;
extern struct mbnode *MBBlitFirstNode;
extern struct mbnode *MBObjectParentNode;
extern struct mbnode *MBPreSortParentNode;
extern struct mbnode *MBSortObjParentNode;
extern struct mbnode *MBPolyDefaultNode;
extern struct mbnode *MBDistObjParentNode;
extern struct mbnode *MBBlitDefaultNode;
extern struct mbnode *MBBlitLastNode;
extern struct mbnode *MBLastObjParentNode;
extern float MB_tex_shift_node[64][4];

void CopyMat4(float (*a)[4], float (*b)[4]);
struct mbnode *MBCreateNode(void);
void MBInitObjects(int first);
void MBInitBlits(int first);
void MBInitPolys(int first);
void reset_timer_funcFYB(int id);

#ifdef _MSC_VER
static struct mbnode *MBNodeLastSibling(struct mbnode *node)
{
    struct mbnode *last = node;
    struct mbnode *n = node->next;

    while (n && n != node) {
        last = n;
        n = n->next;
    }
    return last;
}

void MBNodeInsert(struct mbnode *node, struct mbnode *parent)
{
    struct mbnode *last;

    node->parent = parent;
    if (!parent) {
        if (!MBNodeHead) {
            MBNodeHead = node;
            return;
        }
        last = MBNodeLastSibling(MBNodeHead);
    } else {
        if (!parent->child) {
            parent->child = node;
            return;
        }
        last = MBNodeLastSibling(parent->child);
    }
    last->next = node;
}
#else
void MBNodeInsert(struct mbnode *node, struct mbnode *parent);
#endif

#if defined(_MSC_VER) || MB_TREE_UNIT == 5
GDL_STATIC void MBNodeInit(struct mbnode *node, int type)
{
    node->type = type;
    CopyMat4(unitmat, node->mat);
    node->scale[0] = unitvector[0];
    node->scale[1] = unitvector[1];
    node->scale[2] = unitvector[2];
    node->flags = 0;
    node->color = 0;
    node->alpha = 0;
    node->zmod = 0;
    node->index = 0;
    node->parent = 0;
    node->child = 0;
    node->next = 0;
    node->zsort_add = 0;
    node->ambient_add = 0;
    node->texchangeidx = -1;
    node->texaltidx = 0;
}

struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type)
{
    struct mbnode *node;

    if (!mat)
        mat = unitmat;
    if (!type)
        type = 1;
    node = MBCreateNode();
    if (node) {
        MBNodeInit(node, type);
        CopyMat4(mat, node->mat);
        MBNodeInsert(node, parent);
    }
    return node;
}
#else
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
#endif

void MBNodeOrder(struct mbnode *first, struct mbnode *second);

#if defined(_MSC_VER) || MB_TREE_UNIT == 6
void MBTreeInit(void)
{
    int i;

    MBNumNodes = 0;
    MBNodeHead = 0;
    MBEmptyNodes = 0;
    MBInitObjects(1);
    MBInitBlits(1);
    MBInitPolys(1);
    MBPsysDrawNode = MBNewNode(0, 0, 9);
    MBPsysDrawNode->flags |= 4;
    MBFontNode = MBNewNode(0, 0, 15);
    MBFontNode->flags |= 4;
    MBPsysDeletedNodes = MBNewNode(0, 0, 1);
    MBNodeOrder(MBFirstParentNode, MBBlitFirstNode);
    MBNodeOrder(MBBlitFirstNode, MBObjectParentNode);
    MBNodeOrder(MBObjectParentNode, MBPsysDeletedNodes);
    MBNodeOrder(MBPsysDeletedNodes, MBPreSortParentNode);
    MBNodeOrder(MBPreSortParentNode, MBSortObjParentNode);
    MBNodeOrder(MBSortObjParentNode, MBPolyDefaultNode);
    MBNodeOrder(MBPolyDefaultNode, MBDistObjParentNode);
    MBNodeOrder(MBPsysDrawNode, MBPolyDefaultNode);
    MBNodeOrder(MBDistObjParentNode, MBBlitDefaultNode);
    MBNodeOrder(MBBlitDefaultNode, MBFontNode);
    MBNodeOrder(MBFontNode, MBBlitLastNode);
    MBNodeOrder(MBBlitLastNode, MBLastObjParentNode);
    for (i = 0; i < 64; i++)
        MB_tex_shift_node[i][0] = 1e37f;
    reset_timer_funcFYB(3);
}
#endif
