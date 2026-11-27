/* code\game\critter.c, 0x338D0-0x33E10 (CritterGetDoAction to
 * CritterLookForReady). Register-argument statics (crit_inst in esi, or
 * critter, move and frame in edx, ecx and eax for CritterGetDoAction); the
 * stand-in caller at the end keeps them static with callers in the TU, so
 * cl gives them the original conventions, and cc.py drops it (its name is
 * another unit's function). statics.txt exports them for the asm callers. */
#include "shared/gdl_static.h"
#include "game/critter.h"

int CritterFindMoveType(struct crit_inst *critter, int movetype, int force);
void MBTreeClearFlags(void *node, int flags, int sub);
extern int lbl_00BD4B20;
extern int lbl_00BED088;
extern int lbl_00BEACB8;
extern int lbl_00134A80;
void GetPlayerColPos(int player, float *pos);
double fmod(double x, double y);
double atan2(double y, double x);
#pragma intrinsic(atan2)
extern float SPF;
extern float unitmat[];
void CopyMat3(float *src, float *dst);
void YawMat3(float yaw, float *mat);
extern float crit_player_roar_damage_mul[];
#define BossType lbl_00BED088

#pragma auto_inline(off)

GDL_STATIC int CritterGetDoAction(struct crit_inst *critter, struct crit_move *move, int frame)
{
    int ret = 0;
    int af2;
    short flags;
    short p;

    switch (move->type) {
    case 0x80:
    case 0x83:
    case 0x86:
        if (frame >= move->actionframe && frame <= move->endframe)
            ret = 1;
        if (move->actionframe2 >= 0 && frame >= move->actionframe2 && frame <= move->endframe2)
            ret |= 2;
        break;
    case 0x81:
        if (frame >= move->actionframe && frame <= move->endframe)
            ret = 1;
        af2 = move->actionframe2;
        if (af2 >= 0 && !(critter->didaction & 2) && frame >= af2)
            ret |= 2;
        break;
    case 0x85:
        if (frame >= move->actionframe && frame <= move->endframe
                && (move->delay <= 0.0 || (int)fmod(frame - move->actionframe, move->delay) == 0))
            ret = 1;
        af2 = move->actionframe2;
        if (af2 >= 0 && frame >= af2 && frame <= move->endframe2
                && (move->delay <= 0.0 || (int)fmod(frame - af2, move->delay) == 0))
            ret |= 2;
        break;
    case 0x88:
        if (!(critter->didaction & 1) && frame >= move->actionframe
                && (p = critter->tgtpidx) >= 0) {
            GetPlayerColPos(p, critter->tgtpos);
            ret = 1;
        }
        af2 = move->actionframe2;
        if (af2 >= 0) {
            flags = critter->didaction;
            if ((flags & 1) && !(flags & 2) && frame >= af2)
                ret |= 2;
        }
        break;
    default:
        flags = critter->didaction;
        if (!(flags & 1) && frame >= move->actionframe)
            ret = 1;
        af2 = move->actionframe2;
        if (af2 >= 0 && !(flags & 2) && frame >= af2)
            ret |= 2;
        break;
    }
    return ret;
}

GDL_STATIC void CritterLookForCriticalMove(struct crit_inst *critter)
{
    short cur = critter->move;
    struct crit_type *type = critter->type;
    struct crit_move *move = &type->moves[cur];
    int etype = type->desc->etype;
    short idx;
    struct crit_inst *child;

    if (cur < 0 || critter->state == 0 || critter->state == 2)
        idx = CritterFindMoveType(critter, 0, 1);
    else if (move->type == 0)
        idx = CritterFindMoveType(critter, 0x10, 0);
    else if (critter->state == 1)
        idx = CritterFindMoveType(critter, 0x11, 1);
    else {
        idx = move->nextidx;
        if (idx < 0) {
            if (lbl_00BD4B20 == 1 || lbl_00BD4B20 == 2)
                idx = CritterFindMoveType(critter, 0x20, 1);
            else if (lbl_00BD4B20 == 3 && move->type != 0x22)
                idx = CritterFindMoveType(critter, 0x22, 1);
            else if (lbl_00BD4B20 >= 3 && lbl_00BD4B20 <= 5 && BossType == 0x23)
                idx = CritterFindMoveType(critter, 0x20, 0);
            else if (move->type == 0x10 && etype == 4)
                idx = CritterFindMoveType(critter, 0x20, 0);
            else
                goto check;
        }
    }
    critter->dmove = idx;
check:
    if (critter->dmove < 0) {
        if (critter->dmgtype & 0x120) {
            if (critter->dmgtype & 0x100)
                critter->dmove = CritterFindMoveType(critter, 0x42, 0);
            if (critter->dmove >= 0)
                goto done;
            critter->dmove = CritterFindMoveType(critter, 0x41, 0);
        }
        if (critter->dmove >= 0)
            goto done;
        if ((int)(crit_player_roar_damage_mul[lbl_00BEACB8] * 50.0)
                <= critter->dmgtaken)
            critter->dmove = CritterFindMoveType(critter, 0x22, 0);
        if (critter->dmove >= 0)
            goto done;
        if (critter->dmgtype & 0x10)
            critter->dmove = CritterFindMoveType(critter, 0x40, 0);
    }
done:
    idx = critter->dmove;
    if (idx <= 1 && idx >= 0)
        lbl_00134A80++;
    if (idx >= 0 && critter->pattern >= 0) {
        critter->pattern = -1;
        critter->patidx = -1;
        for (child = critter->child; child; child = child->child) {
            child->pattern = -1;
            child->patidx = -1;
        }
    }
    critter->dmgtype &= ~0x130;
}

GDL_STATIC void CritterChildCriticalMove(struct crit_inst *critter)
{
    struct crit_type *type = critter->type;
    struct crit_move *move = &type->moves[critter->move];
    short idx;

    if (critter->state == 1)
        idx = CritterFindMoveType(critter, 0x11, 1);
    else if (lbl_00BD4B20 >= 3 && lbl_00BD4B20 <= 5 && BossType == 0x23)
        idx = CritterFindMoveType(critter, 0x20, 0);
    else {
        idx = move->nextidx;
        if (idx < 0)
            goto check;
    }
    critter->dmove = idx;
check:
    if (critter->dmove < 0) {
        if (critter->dmgtype & 0x120) {
            if (critter->dmgtype & 0x100)
                critter->dmove = CritterFindMoveType(critter, 0x42, 0);
            if (critter->dmove >= 0)
                goto done;
            critter->dmove = CritterFindMoveType(critter, 0x41, 0);
        }
        if (critter->dmove >= 0)
            goto done;
        if ((int)(crit_player_roar_damage_mul[lbl_00BEACB8] * 50.0)
                <= critter->dmgtaken)
            critter->dmove = CritterFindMoveType(critter, 0x22, 0);
        if (critter->dmove >= 0)
            goto done;
        if (critter->dmgtype & 0x10)
            critter->dmove = CritterFindMoveType(critter, 0x40, 0);
        if (critter->dmove < 0)
            return;
    }
done:
    critter->dpattern = -2;
}

GDL_STATIC void CritterLookForReady(struct crit_inst *critter)
{
    int idx;

    if (!(critter->difficulty < 0.8) || (idx = CritterFindMoveType(critter, 0x21, 0)) < 0)
        idx = CritterFindMoveType(critter, 0x20, 1);
    critter->dmove = idx;
}

#if 0
/* Parked: the original keeps the move offset and indexes [off + moves];
 * this materialises the pointer (one `add eax, ebx` more). Otherwise
 * the same. */
static void CritterGetNextMove(char *critter)
{
    struct crit_type *type = *(struct crit_type **)(critter + 4);
    short cur = *(short *)(critter + 0x118);
    struct crit_move *moves = type->moves;
    int nmoves = type->nmoves;
    struct crit_move *move = &moves[cur];
    char *child;
    int done;
    short idx;

    if (cur < 0) {
        *(short *)(critter + 0x11A) = 0;
        return;
    }
    if (move->nextidx >= 0) {
        *(short *)(critter + 0x11A) = move->nextidx;
        return;
    }
    if (moves[cur].type == 1) {
        done = 1;
        child = *(char **)(critter + 0xAD8);
        while (child) {
            idx = *(short *)(child + 0x118);
            if (idx >= 0 || *(short *)(child + 0x11A) >= 0) {
                *(short *)(child + 0x11A) = idx + 1;
                if ((short)(idx + 1) >= (*(struct crit_type **)(child + 4))->nmoves) {
                    *(short *)(child + 0x11A) = -1;
                    if (idx >= 0)
                        done = 0;
                } else
                    done = 0;
            }
            child = *(char **)(child + 0xAD8);
        }
        if (!done) {
            *(short *)(critter + 0x11A) = *(short *)(critter + 0x118);
            return;
        }
    }
    cur = *(short *)(critter + 0x118);
    *(short *)(critter + 0x11A) = cur + 1;
    for (;;) {
        idx = *(short *)(critter + 0x11A);
        move = &moves[idx];
        if (idx >= nmoves)
            *(short *)(critter + 0x11A) = 0;
        else if (move->type == 0xF0)
            *(short *)(critter + 0x11A) = idx + 1;
        else if (move->nextidx == cur)
            *(short *)(critter + 0x11A) = idx + 1;
        else
            break;
    }
    for (child = *(char **)(critter + 0xAD8); child; child = *(char **)(child + 0xAD8))
        *(short *)(child + 0x11A) = -1;
    cur = *(short *)(critter + 0x118);
    if (cur >= 0 && moves[cur].type == 0x11) {
        MBTreeClearFlags(*(void **)(critter + 0xC0), 1, 0);
        MBTreeClearFlags(*(void **)(*(char **)(critter + 0xC0) + 0x78), 2, 2);
    }
}
#endif

#if 0
/* Parked (0x33FA0): the original stores the wrapped target angle to its own
 * stack slot and pops it before the clamp tests (0x20 bytes of locals); cl
 * keeps it on the x87 stack here. Otherwise the same. */
static void CritterRotate(char *critter, struct crit_move *move)
{
    float turn = move->turn;
    float max = *(float *)(*(char **)(critter + 4) + 0xCC);
    float a, d;
    float pos[3];
    char *tgt;
    short p;

    if (move->flags & 0x20)
        d = *(float *)(critter + 0xF8) - *(float *)(critter + 0xFC);
    else if (*(short *)(critter + 0x128) >= 0)
        d = 0.0f;
    else if ((p = *(short *)(critter + 0x124)) >= 0 && turn > 0.0) {
        GetPlayerColPos(p, pos);
        pos[0] -= *(float *)(critter + 0x3C);
        pos[1] -= *(float *)(critter + 0x40);
        pos[2] -= *(float *)(critter + 0x44);
        if ((*(struct crit_type **)(critter + 4))->flags & 0x400)
            d = (float)atan2(pos[0], pos[2]) - *(float *)(critter + 0xFC);
        else {
            a = (float)atan2(pos[0], pos[2]) - *(float *)(critter + 0xF8);
            if (a > 3.141592654)
                a -= 6.283185308;
            else if (a <= -3.141592654)
                a += 6.283185308;
            d = (-max > a ? -max : a > max ? max : a)
                + *(float *)(critter + 0xF8) - *(float *)(critter + 0xFC);
        }
    } else if ((tgt = *(char **)(critter + 0xAD4)) != 0 && *(short *)(critter + 0x12A) == 0) {
        pos[0] = *(float *)(tgt + 0x30) - *(float *)(critter + 0x3C);
        pos[1] = *(float *)(tgt + 0x34) - *(float *)(critter + 0x40);
        pos[2] = *(float *)(tgt + 0x38) - *(float *)(critter + 0x44);
        d = (float)atan2(pos[0], pos[2]) - *(float *)(critter + 0xFC);
    } else
        d = 0.0f;

    if (d == 0.0)
        return;
    if (d > 3.141592654)
        d -= 6.283185308;
    else if (d <= -3.141592654)
        d += 6.283185308;
    max = SPF * turn;
    if (*(short *)(critter + 0xAC6) > 0)
        max *= 0.1;
    turn = -max;
    if (d < turn)
        d = turn;
    else if (d > max)
        d = max;
    *(float *)(critter + 0xFC) = d + *(float *)(critter + 0xFC);
    CopyMat3(unitmat, (float *)(critter + 0xC));
    YawMat3(*(float *)(critter + 0xFC), (float *)(critter + 0xC));
}
#endif

#pragma auto_inline()

/* Not the original: a stand-in caller, dropped by cc.py. 64-bit builds
 * keep only the real one (critter.7.c). */
#ifdef _MSC_VER
void CritterCollideStart(struct crit_inst *critter, struct crit_move *move, int frame)
{
    if (CritterGetDoAction(critter, move, frame))
        return;
    CritterLookForCriticalMove(critter);
    CritterChildCriticalMove(critter);
    CritterLookForReady(critter);
}
#else
void CritterCollideStart(float *pos, float rad, char *self);
#endif
