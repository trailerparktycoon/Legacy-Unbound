/* code\game\action.c: RequestEnemyAction, InitActions
 * (0x12340-0x12410). */

#include "shared/enemy.h"
#include "game/anim.h"
#include "game/atree.h"

extern int e_actpri[0x21];

int AtreeFindSeq(struct atree *atree, char *desc);

/* ep and act (enum enemy_action_type) per the PDB. A moving enemy keeps
 * its walk; otherwise the higher-priority action wins. */
void RequestEnemyAction(struct enemy *ep, int act)
{
    if (act >= 12 && act <= 20 && ep->idle_secs > 0.0f)
        return;
    if (act >= 24 && act <= 26 && ep->idle_secs > 0.0f)
        return;
    if (e_actpri[ep->daction] < e_actpri[act])
        ep->daction = act;
}

/* Look up each name in actiondesc (NULL-terminated) as a sequence of the
 * tree, with its frame count. */
void InitActions(struct atree *atree, struct ACTIONANIM *actions, char **actiondesc)
{
    int i;
    int seq;

    for (i = 0; actiondesc[i]; i++) {
        seq = atree ? AtreeFindSeq(atree, actiondesc[i]) : -1;
        actions[i].animidx = seq;
        if (seq >= 0)
            actions[i].nframes = atree->animinfo.seqheader[seq].numframes;
        else
            actions[i].nframes = 0;
    }
}

/* Parked: DoPlayerAction (0x124D0). This draft has the original's four
 * switches, block layout and jump tables, but cl 13.00.9466 cross-jumps
 * differently from the original: it keeps the first copy of the shared
 * `interrupt = 2`, `interrupt = 0` and frame-rounding tails where the
 * original keeps the case 0x17, case 0x7C and case 0x65 copies, and it
 * merges or hoists tails the original keeps apart (the two non-zero
 * branches for action 0x25, the speed store for action 0x7B). frame and
 * dang also take each other's stack slots. PlayerAttackType below matches
 * (it is a register-argument static, action in eax, so a unit with
 * DoPlayerAction needs it in the TU and `_PlayerAttackType` in
 * symbols_manual.txt). */
#ifdef ACTION_WHOLE
#include "shared/gdl_static.h"
#include "shared/player.h"
#include "game/atree.h"

extern unsigned __int64 AuxLevels;
extern char *PActionDesc[];
extern char lbl_0011702C[];         /* "ACTION:%s NEXT:%s D:%s INT:%d ..." */
extern char lbl_0011705C[];         /* "  SEQ:%s  frame:%.1f/%d      " */

void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
int DoAnimateTree(struct atree *atree, int seq, int frame, float dtime,
                  int interrupt, int flag);
void xyprintf(int x, int y, const char *fmt, ...);

GDL_STATIC int PlayerAttackType(int action)
{
    if (action >= 0x20 && action < 0x72) {
        if (action < 0x27)
            return 2;
        if (action < 0x2C)
            return 3;
        if (action < 0x3C)
            return 4;
        if (action < 0x3E)
            return 5;
        if (action < 0x47)
            return 6;
        if (action < 0x4F)
            return 7;
        if (action < 0x56)
            return 8;
        if (action < 0x58)
            return 11;
        if (action < 0x5B)
            return 12;
        if (action < 0x63)
            return 9;
        return action >= 0x6B ? 11 : 10;
    }
    if (action >= 0x88 && action <= 0x93)
        return 12;
    if ((action >= 0x77 && action <= 0x79) || (action >= 4 && action <= 7))
        return 1;
    return action == 8;
}

#define WEAPON_SHOWN(pp) \
    ((pp)->weapnode && ((pp)->type & 3) != 2 && (pp)->type != 3)

void DoPlayerAction(struct player *pp)
{
    float dang;
    int frame;
    int didtrans;
    float dtime;
    int nextaction;
    int daction;
    int action;
    int interrupt;
    int repeat;
    int isattack;
    int curattack;
    int act;
    int block;
    int n;
    int t;
    int idx;
    int seq;
    int idle1max;
    int idle2max;

    block = 0;
    daction = pp->daction;
    action = pp->action;
    pp->atree.animinfo.flags |= 2;
    nextaction = daction;
    isattack = PlayerAttackType(daction);
    curattack = PlayerAttackType(action);
    act = action;
    interrupt = 0;
    repeat = 0;
    frame = 0;
    dtime = 0.0f;
    if (daction >= 0x73 && curattack && curattack < 11)
        act = 0;
    if (daction >= 0x1D && daction < 0x20)
        interrupt = 2;
    if (daction >= 0x83 && daction <= 0x94) {
        interrupt = 2;
        block = (daction == 0x94) ? 2 : 1;
    }
    t = PlayerAttackType(act);
    if (t && t < 11 && isattack >= 11) {
        act = 0;
        interrupt = 2;
    }
    if (!((t >= 2 && t <= 6) || t == 8))
        pp->attack_count = 0;
    n = 0;
    pp->weap_trail_flag = 0;

    switch (act) {
    case 0:
        repeat = 1;
        interrupt = 2;
        if (daction == 0 && pp->quest_item == 0) {
            idle1max = (AuxLevels & 0x10) ? 180 : 1800;
            idle2max = (AuxLevels & 0x10) ? 60 : 600;
            if (pp->timer.idle1 > idle1max) {
                nextaction = 1;
                interrupt = 1;
            } else if (pp->timer.idle2 > idle2max) {
                nextaction = 2;
                interrupt = 1;
            }
        }
        break;
    case 1:
        repeat = 0;
        interrupt = 2;
        if (daction == 0) {
            nextaction = 0;
            interrupt = 1;
        }
        break;
    case 2:
        repeat = 0;
        interrupt = 2;
        if (daction == 0) {
            nextaction = 3;
            interrupt = 1;
        }
        break;
    case 3:
        repeat = 1;
        interrupt = 2;
        if (daction == 0) {
            nextaction = 3;
            interrupt = 0;
        }
        break;
    case 4: case 5: case 6: case 7: case 0x77: case 0x78:
        interrupt = 1;
        if (act == 0x77)
            nextaction = 0x78;
        else
            nextaction = 0x79;
        break;
    case 9: case 0xB:
        if (daction >= 0x20 || isattack)
            interrupt = 2;
        if (daction == 9)
            nextaction = 0xA;
        else if (daction == 0xB)
            nextaction = 0xC;
        break;
    case 0xA: case 0xC:
        if (daction >= 0x20 || isattack)
            interrupt = 2;
        if (daction == 9)
            nextaction = 9;
        else if (daction == 0xB)
            nextaction = 0xB;
        break;
    case 0xD: case 0xF:
        if (daction >= 0x20 || isattack)
            interrupt = 2;
        if (daction == 0xD)
            nextaction = 0xE;
        else if (daction == 0xF)
            nextaction = 0x10;
        break;
    case 0xE: case 0x10:
        if (daction >= 0x20 || isattack)
            interrupt = 2;
        if (daction == 0xD)
            nextaction = 0xD;
        else if (daction == 0xF)
            nextaction = 0xF;
        break;
    case 0x47: case 0x49:
        if (daction == 0x47)
            nextaction = 0x48;
        else if (daction == 0x49)
            nextaction = 0x4A;
        goto weapon;
    case 0x48: case 0x4A:
        if (daction == 0x47)
            nextaction = 0x47;
        else if (daction == 0x49)
            nextaction = 0x49;
        goto weapon;
    case 0x4B: case 0x4D:
        if (daction == 0x4B)
            nextaction = 0x4C;
        else if (daction == 0x4D)
            nextaction = 0x4E;
        goto weapon;
    case 0x4C: case 0x4E:
        if (daction == 0x4B)
            nextaction = 0x4B;
        else if (daction == 0x4D)
            nextaction = 0x4D;
    weapon:
        if (WEAPON_SHOWN(pp)) {
            if (pp->atree.animinfo.frame < 2.0f)
                MBTreeSetFlags(pp->weapnode, 2, 0);
            else
                MBTreeClearFlags(pp->weapnode, 2, 0);
        }
        break;
    case 0x11:
        if (daction >= 0x1B || isattack)
            interrupt = 2;
        if (daction == 0x11)
            nextaction = 0x12;
        break;
    case 0x12:
        if (daction >= 0x1B || isattack)
            interrupt = 2;
        if (daction == 0x11)
            nextaction = 0x11;
        break;
    case 0x13:
        if (daction >= 0x1B || isattack)
            interrupt = 2;
        if (daction == 0x13)
            nextaction = 0x14;
        break;
    case 0x14:
        if (daction == 0x1B || isattack)
            interrupt = 2;
        if (daction == 0x13)
            nextaction = 0x13;
        break;
    case 0x16:
        if (daction >= 0x20 || isattack)
            interrupt = 2;
        break;
    case 8:
        repeat = 1;
        if (daction >= 0x20)
            interrupt = 2;
        break;
    case 0x20:
        if (isattack >= 11 || isattack == 9 || isattack == 10) {
            frame = (int)(pp->atree.animinfo.frame + 0.5);
            interrupt = 2;
        } else
            nextaction = 0x21;
        break;
    case 0x21:
        pp->weap_trail_flag = 1;
        nextaction = 0x22;
        break;
    case 0x27: case 0x28: case 0x29:
        if ((pp->attack_btn_hit & 0x400) && pp->attack_count) {
            if (pp->attack_count == 1)
                nextaction = 0x23;
            else if (pp->attack_count == 2)
                nextaction = 0x25;
            else
                nextaction = 0x3C;
        } else if (!pp->attack_btn_hit && !pp->attack_btn_held)
            nextaction = (action == 0x28) ? 0x2A : 0x2B;
        else if (pp->attack_target & 8)
            nextaction = (action == 0x28) ? 0x2A : 0x2B;
        else if (pp->attack_target & 4)
            nextaction = (action == 0x28) ? 0x40 : 0x3F;
        else
            nextaction = (action == 0x28) ? 0x29 : 0x28;
        break;
    case 0x2A: case 0x2B:
        if ((pp->attack_btn_hit & 0x400) && pp->attack_count) {
            if (pp->attack_count == 1)
                nextaction = 0x23;
            else if (pp->attack_count == 2)
                nextaction = 0x25;
            else
                nextaction = 0x3C;
        } else if (pp->attack_btn_hit && pp->atree.animinfo.frame <= 2.0
                   && (pp->attack_target & 1)) {
            nextaction = (action == 0x2A) ? 0x29 : 0x28;
            interrupt = 2;
        }
        /* fall through */
    case 0x22: case 0x2E: case 0x2F: case 0x32: case 0x33: case 0x36:
    case 0x37: case 0x3A: case 0x3B: case 0x3D: case 0x43: case 0x44:
    case 0x45: case 0x46: case 0x61: case 0x62:
        if (isattack == 1)
            interrupt = 2;
        break;
    case 0x3E: case 0x3F: case 0x40:
        if ((pp->attack_btn_hit & 0x400) && pp->attack_count) {
            if (pp->attack_count == 1)
                nextaction = 0x23;
            else if (pp->attack_count == 2)
                nextaction = 0x25;
            else
                nextaction = 0x3C;
        } else if (!pp->attack_btn_hit && !pp->attack_btn_held)
            nextaction = (action == 0x3F) ? 0x41 : 0x42;
        else if (pp->attack_target & 8)
            nextaction = (action == 0x3F) ? 0x41 : 0x42;
        else if (pp->attack_target & 4)
            nextaction = (action == 0x3F) ? 0x40 : 0x3F;
        else
            nextaction = (action == 0x3F) ? 0x29 : 0x28;
        break;
    case 0x41: case 0x42:
        if ((pp->attack_btn_hit & 0x400) && pp->attack_count) {
            if (pp->attack_count == 1)
                nextaction = 0x23;
            else if (pp->attack_count == 2)
                nextaction = 0x25;
            else
                nextaction = 0x3C;
        } else if (isattack == 1)
            interrupt = 2;
        break;
    case 0x2C:
        nextaction = 0x2E;
        break;
    case 0x2D:
        nextaction = 0x2F;
        break;
    case 0x30:
        nextaction = 0x32;
        break;
    case 0x31:
        nextaction = 0x33;
        break;
    case 0x34:
        nextaction = 0x36;
        break;
    case 0x35:
        nextaction = 0x37;
        break;
    case 0x38:
        nextaction = 0x3A;
        break;
    case 0x39:
        nextaction = 0x3B;
        break;
    case 0x3C:
        pp->weap_trail_flag = 1;
        if ((pp->attack_btn_hit & 0x400) && pp->attack_count)
            nextaction = 0x25;
        else
            nextaction = 0x3D;
        break;
    case 0x54:
        if (block < 2)
            interrupt = 0;
        nextaction = 0x55;
        break;
    case 0x23:
        if (block < 2)
            interrupt = 0;
        nextaction = 0x24;
        break;
    case 0x25:
        pp->weap_trail_flag = 1;
        if (block < 2)
            interrupt = 0;
        nextaction = 0x26;
        break;
    case 0x63:
        if (block < 2)
            interrupt = 0;
        nextaction = 0x64;
        break;
    case 0x58:
        interrupt = 1;
        if (pp->actionlist[0x59].animidx >= 0) {
            nextaction = 0x59;
            break;
        }
        if (pp->actionlist[0x5A].animidx >= 0) {
            nextaction = 0x5A;
            break;
        }
        /* fall through */
    case 0x56: case 0x57: case 0x5A: case 0x88: case 0x8A: case 0x8B:
    case 0x8C: case 0x8D: case 0x8E: case 0x90: case 0x91: case 0x92:
    case 0x93:
        if (block < 2)
            interrupt = 0;
        break;
    case 0x59: case 0x89: case 0x8F:
        repeat = 1;
        if (daction == act) {
            interrupt = 0;
            break;
        }
        if (pp->actionlist[act + 1].animidx >= 0)
            nextaction = act + 1;
        interrupt = 2;
        break;
    case 0x24: case 0x26: case 0x55: case 0x64:
        if (!block)
            interrupt = 0;
        break;
    case 0x4F: case 0x50:
        if (daction == 0x4F)
            nextaction = daction + (action == daction);
        else
            nextaction = 0x51;
        break;
    case 0x51:
        if (isattack == 1) {
            interrupt = 2;
            break;
        }
        if (daction == 0x4F) {
            nextaction = 0x50;
            if (pp->actionlist[0x50].animidx < 0)
                nextaction = daction;
        } else
            interrupt = 1;
        break;
    case 0x52:
        if ((pp->attack_btn_hit & 0x400) && pp->attack_count)
            nextaction = 0x54;
        else
            nextaction = 0x53;
        break;
    case 0x53:
        if ((pp->attack_btn_hit & 0x400) && pp->attack_count)
            nextaction = 0x54;
        else
            interrupt = (isattack == 1) ? 2 : 1;
        break;
    case 0x5D: case 0x5E:
        n++;
        /* fall through */
    case 0x5B: case 0x5C:
        n++;
        if ((isattack <= 1 || isattack == 9 || isattack == 10) && isattack != 7) {
            if (daction == 0x73 || daction == 0x75)
                interrupt = 2;
            else if (daction == 0x65) {
                frame = (int)(pp->atree.animinfo.frame + 0.5);
                interrupt = 2;
            } else if (daction != 0x5B && pp->atree.animinfo.frame >= 2.0f) {
                nextaction = (n == 2) ? 0x60 : 0x5F;
                interrupt = 2;
            } else
                nextaction = (n == 2) ? 0x60 : 0x5F;
        } else {
            frame = (int)(pp->atree.animinfo.frame + 0.5);
            interrupt = 2;
        }
        break;
    case 0x5F: case 0x60:
        nextaction = (action == 0x5F) ? 0x61 : 0x62;
        break;
    case 0x65: case 0x66:
        if ((isattack <= 1 || isattack == 9 || isattack == 10) && isattack != 7) {
            if (daction == 0x73 || daction == 0x75)
                interrupt = 2;
            else if (daction == 0x65)
                nextaction = daction + (action == daction);
        } else {
            frame = (int)(pp->atree.animinfo.frame + 0.5);
            interrupt = 2;
        }
        break;
    case 0x6B: case 0x6C:
        if (daction == 0x6B) {
            nextaction = 0x6C;
            repeat = 1;
        } else if (isattack)
            interrupt = 1;
        else
            nextaction = 0x6D;
        break;
    case 0x6E:
        if (!block)
            interrupt = 0;
        nextaction = 0x6F;
        break;
    case 0x70:
        if (!block)
            interrupt = 0;
        nextaction = 0x71;
        break;
    case 0x67:
        if (!block)
            interrupt = 0;
        nextaction = 0x69;
        break;
    case 0x68:
        if (!block)
            interrupt = 0;
        nextaction = 0x6A;
        break;
    case 0x73:
        if (daction == 0x75) {
            nextaction = 0x75;
            interrupt = 2;
        } else if (!(pp->start_magic & 4)) {
            nextaction = 0x75;
            interrupt = 0;
        } else
            nextaction = 0x74;
        break;
    case 0x75:
        nextaction = 0x76;
        break;
    case 0x7A:
        repeat = 1;
        if (daction == 0 || (pp->atree.animinfo.frame < 10.0f
                             && pp->atree.animinfo.stage == 0))
            interrupt = 0;
        else
            interrupt = 2;
        break;
    case 0x7B:
        if (!block)
            interrupt = 0;
        repeat = 1;
        break;
    case 0x19: case 0x1A:
        if (daction == 0)
            break;
        /* fall through */
    case 0x15: case 0x94:
        repeat = 1;
        /* fall through */
    case 0x17: case 0x18: case 0x7D:
        interrupt = 2;
        break;
    case 0x7E: case 0x84: case 0x86:
        interrupt = 0;
        if (daction == action)
            nextaction = 0;
        break;
    case 0x1C:
        if (daction == action)
            nextaction = 0;
        break;
    case 0x1D: case 0x1E:
        if (daction == 0x1D) {
            nextaction = 0x1E;
            repeat = 1;
        } else
            nextaction = 0x1F;
        break;
    case 0x1B:
        interrupt = (daction >= 0x82) ? 3 : 2;
        if (daction != 0 && daction != 0x11 && daction != 0x13)
            break;
        /* fall through */
    case 0x7C:
        interrupt = 0;
        break;
    case 0x80:
        repeat = 1;
        if (daction)
            interrupt = 2;
        break;
    case 0x7F: case 0x81: case 0x82:
        interrupt = 0;
        if (daction >= 0x83)
            interrupt = 3;
        if (daction == action)
            nextaction = 0;
        break;
    case 0x83:
        interrupt = 0;
        if (daction != 0x83) {
            nextaction = 0x84;
            interrupt = 1;
        }
        break;
    case 0x85:
        interrupt = 0;
        if (daction != 0x85) {
            nextaction = 0x86;
            interrupt = 1;
        }
        break;
    case 0x87:
        interrupt = 0;
        if (daction != 0x87) {
            nextaction = 0x84;
            interrupt = 1;
        }
        break;
    }

    switch (nextaction) {
    case 0:
        if (pp->atts.armortype & 0x620000)
            nextaction = 0x15;
        if (action && !(action >= 0x56 && action <= 0x93) && action != 0x1B
            && action != 0x81 && action != 0x82
            && !(pp->type == 3 && action == 0x2A))
            dtime = 0.066667f;
        break;
    case 0x11: case 0x12: case 0x13: case 0x14:
        if (pp->atts.armortype & 0x620000) {
            nextaction = 0x16;
            if (action == 0x16)
                interrupt = 0;
            repeat = 1;
        }
        break;
    case 0x5B:
        if (action == 0x11 || action == 0x13)
            nextaction = 0x5D;
        break;
    case 0x5C:
        if (action == 0x11 || action == 0x13)
            nextaction = 0x5E;
        break;
    case 0x65:
        if (action == 0x11 || action == 0x13)
            nextaction = 0x66;
        break;
    case 0x3E:
        if (action == 0x12 || action == 0x14)
            nextaction = 0x45;
        else if (action == 0x27 || action == 0x29)
            nextaction = 0x43;
        /* fall through */
    case 0x27: case 0x29: case 0x40:
        dang = pp->attack_dang;
        if (dang > 2.3561944905)
            nextaction = 0x34;
        else if (dang < -2.3561944905)
            nextaction = 0x38;
        else if (dang > 1.0471975513333334)
            nextaction = 0x2C;
        else if (dang < -1.0471975513333334)
            nextaction = 0x30;
        break;
    case 0x28: case 0x3F:
        dang = pp->attack_dang;
        if (dang > 2.3561944905)
            nextaction = 0x35;
        else if (dang < -2.3561944905)
            nextaction = 0x39;
        else if (dang > 1.0471975513333334)
            nextaction = 0x2D;
        else if (dang < -1.0471975513333334)
            nextaction = 0x31;
        break;
    case 0x23:
        if (pp->attack_target & 2)
            nextaction = 0x54;
        break;
    }

    idx = nextaction;
    switch (nextaction) {
    case 0x54:
        if (pp->actionlist[0x54].animidx < 0)
            idx = 0x23;
        break;
    case 0x55:
        if (pp->actionlist[0x55].animidx < 0)
            idx = 0x24;
        break;
    }
    pp->atree.animinfo.repeat = repeat;
    seq = pp->actionlist[idx].animidx;
    if (seq < 0)
        seq = 0;

    if (!(pp->anim_flag & 0xD0) && isattack < 11 && isattack != 1
        && !(nextaction >= 0x58 && nextaction <= 0x5A)
        && !(nextaction >= 0x88 && nextaction <= 0x93)) {
        if ((pp->damagetype & 0x8000) && nextaction >= 0x82)
            pp->atree.animinfo.animscale = 2.0f;
        else if ((pp->atts.damagetype & 0x20000000)
                 && (isattack == 9 || isattack == 10))
            pp->atree.animinfo.animscale = 0.75f;
        else if (nextaction == 0x78) {
            pp->atree.animinfo.animscale = pp->atts.armor * 0.2;
            if (pp->atree.animinfo.animscale < 0.25)
                pp->atree.animinfo.animscale = 0.25f;
        } else if (pp->atts.special & 0x10000)
            pp->atree.animinfo.animscale = 0.75f;
        else
            pp->atree.animinfo.animscale = 1.0f;
    } else
        pp->atree.animinfo.animscale = 1.0f;

    didtrans = DoAnimateTree(&pp->atree, seq, frame, dtime, interrupt, 1);
    pp->attack_type = didtrans ? PlayerAttackType(nextaction) : curattack;

    if (didtrans) {
        pp->prev_frame = -1.0f;
        switch (action) {
        case 1:
            pp->timer.idle1 = 0;
            pp->timer.idle2 = 1;
            break;
        case 3:
            if (nextaction != 3) {
                pp->timer.idle1 = 0;
                pp->timer.idle2 = 0;
            }
            break;
        case 0x27: case 0x28: case 0x29: case 0x2C: case 0x2D: case 0x30:
        case 0x31: case 0x34: case 0x35: case 0x38: case 0x39: case 0x3C:
        case 0x4F: case 0x50:
            pp->attack_flag |= 2;
            break;
        case 0x21: case 0x3E: case 0x3F: case 0x40: case 0x43: case 0x45:
            pp->attack_flag |= 4;
            break;
        case 0x52:
            pp->attack_flag |= 8;
            break;
        case 0x23: case 0x25:
            if (pp->type == 6)
                break;
            /* fall through */
        case 0x54:
            pp->attack_flag |= 0x10;
            break;
        case 0x63:
            if (pp->type != 6 || pp->quest_item >= 2)
                pp->attack_flag |= 0x1000;
            break;
        case 0x47: case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C:
        case 0x4D: case 0x4E: case 0x5F: case 0x60: case 0x65: case 0x66:
            pp->attack_flag |= 0x100;
            break;
        case 0x61: case 0x62: case 0x64:
            if (WEAPON_SHOWN(pp))
                MBTreeClearFlags(pp->weapnode, 2, 0);
            break;
        case 0x6B: case 0x6C:
            if (nextaction == 0x6C || nextaction == 0x6D)
                pp->attack_flag |= 0x800;
            break;
        case 0x67:
            if (nextaction == 0x69)
                pp->attack_flag |= 0x2000;
            break;
        case 0x68:
            if (nextaction == 0x6A)
                pp->attack_flag |= 0x4000;
            break;
        case 8: case 0x11: case 0x13: case 0x16:
            pp->step_flag |= 1;
            break;
        case 0x12: case 0x14:
            pp->step_flag |= 2;
            break;
        }

        pp->anim_flag &= 0x38FD;
        switch (nextaction) {
        case 0x20: case 0x21: case 0x27: case 0x28: case 0x29: case 0x2C:
        case 0x2D: case 0x30: case 0x31: case 0x34: case 0x35: case 0x38:
        case 0x39: case 0x3C: case 0x3E: case 0x3F: case 0x40: case 0x43:
        case 0x45: case 0x4F: case 0x50: case 0x52:
            pp->attack_flag |= 1;
            if (pp->attack_btn_hit)
                pp->attack_count++;
            else
                pp->attack_count = 0;
            pp->attack_btn_hit = 0;
            break;
        case 0x61: case 0x62: case 0x64:
            if (WEAPON_SHOWN(pp))
                MBTreeSetFlags(pp->weapnode, 2, 0);
            break;
        case 0x73:
            pp->attack_flag |= 0x10000;
            pp->attack_btn_hit = 0;
            break;
        case 0x74:
            pp->attack_flag |= 0x20000;
            pp->attack_btn_hit = 0;
            break;
        case 0x75:
            pp->attack_flag |= 0x10000;
            pp->magic_hold_frames = 0;
            pp->attack_btn_hit = 0;
            break;
        case 0x76:
            pp->attack_flag |= 0x40000;
            pp->attack_btn_hit = 0;
            break;
        case 0x6E:
            pp->attack_flag |= 0x1000000;
            pp->attack_btn_hit = 0;
            break;
        case 0x71:
            pp->attack_flag |= 0x2000000;
            pp->attack_btn_hit = 0;
            break;
        case 0x7B:
            pp->anim_flag |= 0x800;
            /* fall through */
        case 0x7E: case 0x83: case 0x84: case 0x85: case 0x86: case 0x87:
            pp->anim_flag |= 2;
            break;
        case 0x77:
            pp->anim_flag |= 0x100;
            break;
        case 4: case 5: case 6: case 7: case 0x78:
            pp->anim_flag |= 0x200;
            break;
        case 9: case 0xA: case 0xB: case 0xC: case 0xD: case 0xE: case 0xF:
        case 0x10:
            pp->anim_flag |= 0x4000;
            break;
        case 0x47: case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C:
        case 0x4D: case 0x4E:
            pp->anim_flag |= 0x8000;
            /* fall through */
        case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x65: case 0x66:
        case 0x6B: case 0x6C:
            pp->attack_flag |= 1;
            pp->attack_btn_hit = 0;
            break;
        case 8:
            pp->anim_flag |= 0x400;
            pp->attack_btn_hit = 0;
            break;
        case 0x22: case 0x2A: case 0x2B: case 0x2E: case 0x2F: case 0x32:
        case 0x33: case 0x36: case 0x37: case 0x3A: case 0x3B: case 0x3D:
        case 0x41: case 0x42: case 0x44: case 0x46: case 0x51: case 0x53:
            break;
        default:
            pp->attack_btn_hit = 0;
            break;
        }
    }

    pp->kb_mul = 1.0f;
    pp->joy_mul = 1.0f;
    if (action >= 0x20 && action < 0x72) {
        if (action >= 0x6B) {
            pp->speed_mul = 0.0f;
            pp->turn_mul = 0.5f;
            pp->kb_mul = 0.0f;
        } else if (action >= 0x67) {
            pp->speed_mul = 0.25f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x65) {
            pp->speed_mul = 1.0f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x63) {
            pp->speed_mul = 0.25f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x5B) {
            pp->speed_mul = 0.0f;
            pp->turn_mul = 0.5f;
        } else if (action >= 0x58) {
            pp->speed_mul = 0.0f;
            pp->turn_mul = 0.0f;
            pp->kb_mul = 0.0f;
        } else if (action >= 0x57) {
            if (pp->type == 6 && pp->atree.animinfo.frame > 11.0f) {
                pp->turn_mul = 0.0f;
                pp->speed_mul = 0.0f;
                pp->kb_mul = 0.0f;
            } else {
                pp->turn_mul = 0.25f;
                pp->speed_mul = 0.0f;
                pp->kb_mul = 0.0f;
            }
        } else if (action >= 0x56) {
            pp->speed_mul = 0.0f;
            pp->kb_mul = 0.0f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x54) {
            pp->speed_mul = 0.25f;
            pp->kb_mul = 0.0f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x4F) {
            pp->speed_mul = 1.0f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x47) {
            pp->speed_mul = 0.667f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x3E) {
            pp->speed_mul = 1.0f;
            pp->turn_mul = 0.25f;
        } else if (action >= 0x3C) {
            pp->speed_mul = 0.5f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x34) {
            pp->speed_mul = 1.0f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x2C) {
            pp->speed_mul = 1.0f;
            pp->turn_mul = 1.0f;
        } else if (action >= 0x27) {
            pp->speed_mul = 0.25f;
            pp->turn_mul = 0.0f;
        } else if (action == 0x25) {
            if (pp->type != 7 && pp->type != 6) {
                if (pp->type != 2 && pp->type != 3) {
                    pp->speed_mul = 0.5f;
                    pp->turn_mul = 1.0f;
                    pp->kb_mul = 0.0f;
                } else {
                    pp->speed_mul = 0.25f;
                    pp->turn_mul = 1.0f;
                    pp->kb_mul = 0.0f;
                }
            } else {
                pp->speed_mul = 0.0f;
                pp->turn_mul = 0.0f;
                pp->kb_mul = 0.0f;
            }
        } else if (action >= 0x23) {
            if (pp->type != 5 && pp->type != 6) {
                pp->turn_mul = 1.0f;
                if (pp->type == 2) {
                    pp->speed_mul = 0.25f;
                    pp->kb_mul = 0.0f;
                } else {
                    pp->speed_mul = 0.5f;
                    pp->kb_mul = 0.0f;
                }
            } else {
                pp->speed_mul = 0.0f;
                pp->turn_mul = 0.0f;
                pp->kb_mul = 0.0f;
            }
        } else {
            pp->speed_mul = 0.0f;
            pp->turn_mul = 1.0f;
        }
    } else if (action == 0x80) {
        pp->speed_mul = 0.4f;
        pp->turn_mul = 0.5f;
    } else if (action == 0x13 || action == 0x14 || action == 0x16) {
        pp->speed_mul = 1.3f;
        pp->turn_mul = 1.0f;
    } else if (action == 0x8F) {
        pp->speed_mul = 1.5f;
        pp->turn_mul = 0.5f;
    } else if (action == 8) {
        pp->speed_mul = 1.5f;
        pp->turn_mul = 1.0f;
    } else if (action >= 0x77 && action <= 7) {
        pp->speed_mul = 0.0f;
        pp->turn_mul = 0.0f;
    } else if (action >= 9 && action <= 0x10) {
        pp->speed_mul = 0.667f;
        pp->turn_mul = 1.0f;
    } else if (action == 0x7B) {
        pp->speed_mul = 1.0f;
        pp->turn_mul = 1.0f;
    } else {
        pp->speed_mul = 1.0f;
        pp->turn_mul = 1.0f;
        if (action > 0x72)
            pp->joy_mul = 0.0f;
    }

    if ((AuxLevels & 1) && (AuxLevels & 8) && pp->index == 0) {
        xyprintf(1, 0x1C, lbl_0011702C, PActionDesc[action],
                 PActionDesc[nextaction], PActionDesc[daction], interrupt,
                 repeat, didtrans);
        xyprintf(1, 0x1D, lbl_0011705C,
                 pp->atree.animinfo.seqheader[pp->atree.animinfo.animseq].name,
                 pp->atree.animinfo.frame, pp->atree.animinfo.numframes);
    }
    if (didtrans)
        pp->action = nextaction;
    else
        pp->action = action;
}
#endif
