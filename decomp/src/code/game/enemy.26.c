/* code\game\enemy.c, continued: 0x3CD00-0x3CEF0 (SetEnemyObj). A static
 * with e_ptr in esi and type in ebx; statics.txt exports it for the asm
 * callers. EnemyDesc below is a copy of the C in enemy.1c.c, reshaped so cl
 * gives it the original's register arguments (type in edx, n in eax) and
 * SetEnemyObj's calls match; cc.py drops it, and other builds declare it
 * instead. Non-matching unit: the instructions and call order match, but cl
 * keeps 0 in ebp where the original keeps level there (compiler version). */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/mb_node.h"
#include "game/atree.h"
#include <string.h>
#include "game/enemy.h"

struct atreelist;

extern int enemy_delete_ok;
extern struct atreelist *lbl_00BD4880;   /* world item models */
extern struct atreelist *lbl_00BDAF80[45];
extern int lbl_00BDB1E0[45];
extern struct mbnode *lbl_00BDB1B8;
extern float unitmat[4][4];
extern char *EActionDesc[];
/* Shadow model names by level, 1 to 3 (.rdata; the table starts one slot
 * after this address). */
extern char *lbl_0011D5B0[];
extern char lbl_0011D5C0[];
extern char lbl_0011D5C4[];

void SfxDeleteParented(struct mbnode *node, int a, int b);
void AtreeDelete(struct atree *atree);
void MBRemoveNode(struct mbnode *node, int a);
struct anode *AtreeListInit(struct atreelist *atreelist, char *desc, struct atree *atree,
                            char *prefix, unsigned int flags);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
void InitActions(struct atree *atree, struct ACTIONANIM *actions, char **actiondesc);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, int flags);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent, unsigned int flags);

#if defined(_MSC_VER) && defined(_M_IX86)
int sprintf(char *buf, const char *fmt, ...);
int toupper(int c);
extern char mbdesc[0x20];
extern char lbl_0011D4B4[];
extern char lbl_0011D4BC[];
extern char lbl_0011D4C4[];
extern char lbl_0011D4CC[];
char *EnemyTypeDesc(int type);

static char *EnemyDesc(int type, int n, int upper)
{
    char *desc;
    unsigned int i;

    if (n == 0)
        n = 1;
    if (n >= 4 && n <= 7) {
        desc = EnemyTypeDesc(type);
        sprintf(mbdesc, lbl_0011D4C4, desc, lbl_0011D4B4[n]);
    } else {
        for (i = 0; i < sizeof(enemy_table) / sizeof(enemy_table[0]); i++) {
            if (enemy_table[i].type == type) {
                desc = enemy_table[i].desc;
                goto found;
            }
        }
        desc = 0;
    found:
        sprintf(mbdesc, lbl_0011D4BC, desc, n);
    }
    if (upper)
        strcat(mbdesc, lbl_0011D4CC);
    for (i = 0; i < strlen(mbdesc); i++)
        mbdesc[i] = toupper(mbdesc[i]);
    return mbdesc;
}
#else
char *EnemyDesc(int type, int n, int upper);
#endif

GDL_STATIC void SetEnemyObj(struct enemy *e_ptr, int type, int level)
{
    struct enemy *e = e_ptr;
    char *desc;

    if (e->type == 0x1b)
        SfxDeleteParented(e->objgrp.node, 0, -1);
    if (e->atree.root)
        AtreeDelete(&e->atree);
    if (e->objgrp.node) {
        enemy_delete_ok = 1;
        MBRemoveNode(e->objgrp.node, 0);
        enemy_delete_ok = 0;
    }
    e->atree.root = 0;
    e->objgrp.node = 0;
    e->flooroffset = 0;
    if (type == 0x1f) {
        e->atree.root = AtreeListInit(lbl_00BD4880, lbl_0011D5C4, &e->atree,
                                      lbl_0011D5C0, 0x800);
        e->flooroffset = 3.0f;
    } else if (lbl_00BDAF80[type]) {
        desc = EnemyDesc(type, level, 0);
        e->atree.root = AtreeListInit(lbl_00BDAF80[type], desc, &e->atree,
                                      desc, 0x800);
    }
    if (e->atree.root) {
        e->objgrp.node = MBNewNode(lbl_00BDB1B8, unitmat, 1);
        MBNodeSetParent(e->atree.root->node, e->objgrp.node);
        InitActions(&e->atree, e->actionlist, EActionDesc);
    } else {
        InitActions(0, e->actionlist, EActionDesc);
    }
    if (!e->objgrp.node) {
        desc = EnemyDesc(type, level, 1);
        e->objgrp.node = MBOX_NewObject(desc, unitmat, lbl_00BDB1B8, 0);
        MBTreeSetFlags(e->objgrp.node, 0x800, 0);
    }
    if (e->shadow) {
        MBRemoveNode(e->shadow, 0);
        e->shadow = 0;
    }
    if (e->type != 0x1e && e->type != 0 && e->type != 0x1f && e->type != 0x15) {
        int mbidx = MBOX_FindObject_Sub(lbl_0011D5B0[level < 1 ? 1 : level > 3 ? 3 : level],
                                        lbl_00BDB1E0[type], lbl_00BDB1E0[type], 1);
        e->shadow = MBNewObject(mbidx, unitmat, 0, 0x880);
        e->shadow->zsort_add = 3.0f;
        e->shadow->zmod = -32;
    }
}

/* Stand-in caller, so cl keeps the static; objfix drops it. */
#if defined(_MSC_VER) && defined(_M_IX86)
int do_ai(int ii)
{
    SetEnemyObj(&enemies[ii], ii >> 1, 1);
    return 0;
}
#endif
