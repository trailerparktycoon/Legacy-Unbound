/* code\game\enemy.c, continued: 0x411C0-0x41770 (check_enemy_pos,
 * _generate_enemy, _trans_enemy). A draft, not a unit yet: check_enemy_pos
 * and _trans_enemy match, _generate_enemy differs only in scratch registers
 * (the -3 branch loads the new type after the RandCnt store, and later
 * argument loads use the next of eax/ecx/edx). check_enemy_pos takes
 * register arguments only with both callers in the TU, so the three land
 * together. gendir (0x3D6C0) is written here only so cl gives it the
 * original's register arguments (j on the stack, in in ecx, out in eax);
 * objfix would drop this copy. */
#include <math.h>
#include "shared/enemy.h"
#include "game/enemy.h"

struct worldobj *EnemyWallCollide(float *startp, float *endp, float *collp, float rad);
struct worldobj *FloorCollide(float *pos, void *floorcol, float rad, float up,
                              float down, int a, int b);
void UpdateObjColOffset(struct OBJGRP *obj, float *coll_offset);
void UpdateObjOffsets(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void UpdateObjWorldMat(struct OBJGRP *obj);
int EnemyCollidePlayer(int ii, int a, float *p1, float *p2, float rad, float hht);
int EnemyCollideEnemy(int ii, float *p1, float *p2, float *colp, float rad,
                      float hht, int *out);
struct item *ItemCollide(float *startp, float *endp, float *colp, float rad, int all);
int EnemyItemCollision(int ii, struct item *it);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
int RandInt(int n);
int enemy_fix_ai(int type, int level, int ai);
int find_enemy_slot(int type, int must);
void init_enemy(int slot, float *pos, int type, int level, int ai);
void InitAnim(struct animinfo *info, int seq, int transframe, float transtime, int active);
void StartGenFX(float *pos, int level);

extern int game_mode;
extern int BossIsDying;
/* StopTime (communal). */
extern int lbl_00BD4C40;
extern int lbl_00BDB040[45];
extern int lbl_00BDB1E0[45];
extern int lbl_00BDB100[45];
/* The floor height FloorCollide leaves behind: floor_col.mat[3][1]
 * (worldcol.h; floor_col is lbl_00BAC100), one object with the matrix. */
struct floor_col_mat { float mat[4][4]; };
extern struct floor_col_mat lbl_00BAC100;
/* generate_enemy's RandCnt and its random type and ai tables (.data). */
extern int RandCnt_00135270;
extern int lbl_0011D5C8[4];
extern int lbl_0011D5D8[4];
extern int lbl_0011D5E8[4];
extern int lbl_0011D5F8[4];

static float gendir(int j, float *in, float *out)
{
    float x = in[0];
    float z = in[2];

    out[1] = in[1];
    switch (j) {
    case 1:
        out[0] = -x;
        out[2] = -z;
        return 3.14159274f;
    case 2:
        out[0] = -z;
        out[2] = x;
        return -1.57079637f;
    case 3:
        out[0] = z;
        out[2] = -x;
        return 1.57079637f;
    case 4:
        out[0] = x * 0.7071 + z * 0.7071;
        out[2] = z * 0.7071 - x * 0.7071;
        return 0.785398185f;
    case 5:
        out[0] = x * 0.7071 - z * 0.7071;
        out[2] = x * 0.7071 + z * 0.7071;
        return -0.785398185f;
    case 6:
        out[0] = z * 0.7071 - x * 0.7071;
        out[2] = -x * 0.7071 - z * 0.7071;
        return 2.3561945f;
    case 7:
        out[0] = -x * 0.7071 - z * 0.7071;
        out[2] = x * 0.7071 - z * 0.7071;
        return -2.3561945f;
    }
    out[0] = x;
    out[2] = z;
    return 0.0f;
}

static int check_enemy_pos(float *p1, float *dpos, int ii)
{
    struct enemy *e = &enemies[ii];
    float erad = e->rad;
    float ehheight = e->hht;
    float p2[3];
    float y;
    struct item *it;

    if (dpos) {
        p2[0] = p1[0] + dpos[0];
        p2[1] = dpos[1] + p1[1];
        p2[2] = p1[2] + dpos[2];
        if (EnemyWallCollide(p1, p2, 0, erad))
            return -1;
    } else {
        p2[0] = p1[0];
        p2[1] = p1[1];
        p2[2] = p1[2];
    }
    e->objgrp.worldmat[3][0] = p2[0];
    e->objgrp.worldmat[3][1] = p2[1];
    e->objgrp.worldmat[3][2] = p2[2];
    if (!FloorCollide(p2, 0, 0.1f, 4.0f, -10.0f, 0, 2))
        return -1;
    y = lbl_00BAC100.mat[3][1];
    if (fabs(y - p1[1]) > 6.0)
        return -1;
    e->objgrp.worldmat[3][1] = y;
    UpdateObjColOffset(&e->objgrp, e->coll_offset);
    if (EnemyCollidePlayer(ii, 1, p1, p2, erad, ehheight) >= 0)
        return 0;
    if (EnemyCollideEnemy(ii, p1, p2, 0, erad * 0.5, ehheight, 0) >= 0)
        return 0;
    it = ItemCollide(p1, p2, 0, erad * 0.5, 0);
    if (it && it != e->generator && EnemyItemCollision(-1, it))
        return 0;
    return 1;
}

int generate_enemy(float *pos, int type, int level, float *dir, float rad, int ai,
                   struct item *genitem, int must)
{
    int gentype;
    unsigned short mask = 0;
    float p1[3];
    float p2[3];
    float dpos[3];
    int dirnum;
    int jstart;
    int j;
    int slot;
    int r;
    struct enemy *e;
    float d;

    if (game_mode == 0x8007)
        return -1;
    if ((lbl_00BD4C40 && genitem) || (BossType >= 0 && BossIsDying))
        return -4;
    ai = enemy_fix_ai(type, level, ai);
    gentype = type;
    if (type == -2) {
        RandInt(4);
        r = RandCnt_00135270++ & 3;
        type = lbl_0011D5C8[r];
        ai = lbl_0011D5D8[r];
        level = 2;
    } else if (type == -3) {
        RandInt(4);
        r = RandCnt_00135270++ & 3;
        ai = lbl_0011D5F8[r];
        level = 3;
        type = lbl_0011D5E8[r];
        level = 3;
    } else if (type < 0) {
        return -6;
    }
    if (type != 0x1e && type != 0x1f) {
        if (lbl_00BDB1E0[type] < 0)
            return -5;
        if (lbl_00BDB040[type] == 4 && level < 4)
            return -5;
    }
    slot = find_enemy_slot(type, must);
    if (slot < 0)
        return -2;
    init_enemy(slot, pos, type, level, ai);
    e = &enemies[slot];
    e->generator = genitem;
    if (genitem && type != 0x1e) {
        switch (gentype) {
        case 1: case 4: case 5: case 7: case 8: case 10: case 11: case 14:
        case 15: case 19: case 24: case 25:
            mask = 0xffce;
        case 0: case 2: case 3: case 6: case 12: case 13: case 16: case 17:
        case 20: case 21: case 22: case 23:
            dirnum = 8;
            break;
        case 18:
            dirnum = 2;
            break;
        default:
            dirnum = 8;
            break;
        }
        if (ai == 0xc)
            dirnum = 1;
        p1[0] = pos[0];
        p1[1] = pos[1];
        p1[2] = pos[2];
        p1[1] += e->coll_offset[1];
        if (type != 0x11)
            d = rad + e->rad;
        else
            d = 0.0f;
        dpos[0] = d * dir[0];
        dpos[1] = 0.0f;
        dpos[2] = d * dir[2];
        jstart = RandInt(dirnum);
        j = jstart;
        do {
            if (!(mask & (1 << j))) {
                e->genang_offset = gendir(j, dpos, p2);
                r = check_enemy_pos(p1, p2, slot);
                if (r > 0)
                    goto found;
                if (r < 0)
                    mask |= 1 << j;
            }
            j = (j + 1) % dirnum;
        } while (j != jstart);
        MBTreeSetFlags(e->objgrp.node, 2, 0);
        if (e->shadow)
            MBTreeSetFlags(e->shadow, 2, 0);
        e->state = 0;
        return -3;
    }
    e->genang_offset = 0.0f;
found:
    UpdateObjWorldMat(&e->objgrp);
    UpdateObjOffsets(&e->objgrp, e->coll_offset, e->attn_offset);
    e->action = 1;
    if (e->actionlist[1].animidx >= 0)
        InitAnim(&e->atree.animinfo, e->actionlist[1].animidx, 0, 0, 1);
    if (e->hht > 2.0 && level <= 3 && lbl_00BDB100[type])
        StartGenFX(pos, level);
    return slot;
}

int trans_enemy(int ii, float *p1)
{
    struct enemy *e = &enemies[ii];
    float ptest[3];

    ptest[0] = p1[0];
    ptest[1] = p1[1];
    ptest[2] = p1[2];
    ptest[1] += e->coll_offset[1];
    if (check_enemy_pos(ptest, 0, ii) <= 0) {
        MBTreeSetFlags(e->objgrp.node, 2, 0);
        if (e->shadow)
            MBTreeSetFlags(e->shadow, 2, 0);
        e->state = 0;
        return 0;
    }
    return -1;
}
