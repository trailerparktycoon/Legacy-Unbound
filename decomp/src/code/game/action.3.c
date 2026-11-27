/* code\game\action.c, third part: DoEnemyAction (0x13F20-0x1456D), a
 * non-matching unit (nonmatching.txt): cl's 1616 bytes fill the range to
 * 0x14570. Block layout, the three jump tables and the
 * idle-frame tail all match; only the prologue differs, by 8 bytes. The
 * original spills action to the argument slot after loading it
 * (mov [esp+0x18], ebp), copies it to ebx for the switch and reloads ebp from
 * the slot; cl keeps it in ebp throughout. Tried: switching on a ternary
 * (gives setge/and), act = action in an if/else, loading act first and
 * copying to action (spills, but moves e to edi), and swapping declaration
 * order. action-06 retried: if/else for act, and clamping act to 0x20 before
 * the switch; still 1616 bytes against 1613, so it cannot be a fitting
 * non-matching unit either. action-08 retried store order (action loaded
 * and copied to act before the interrupt/repeat stores), act = e->action
 * reloaded in an else (gives the target's block order but still no spill)
 * and an inverted if (daction < 0x1C); none spills action. The PDB puts
 * action and secs in one frame slot (the ep argument slot), so the spill
 * looks like a 9254 allocator choice. permute.py needs a local cl. */

#include "shared/enemy.h"
#include "shared/gauntworld.h"
#include "shared/mb_node.h"

int AnimateATree(struct atree *atree, int nextseq, int interrupt);
int StartEnemyAtkFX(float *pos, int type);
void SfxSetParent(int sfx, struct mbnode *node);
void SfxDeleteParented(void *p, int a, int b);

int DoEnemyAction(struct enemy *e)
{
    int action;
    int daction;
    int act;
    int next;
    int interrupt;
    int repeat;
    int seq;
    int fx;
    struct atree *atree;
    float frac;
    float secs;

    daction = e->daction;
    action = e->action;
    interrupt = 2;
    repeat = 1;
    next = daction;
    act = action;
    if (daction >= 0x1C)
        act = 0;

    switch (act) {
    case 1:
        interrupt = 0;
        repeat = 0;
        if (e->type == 1 || e->type == 4 || e->type == 0xA || e->type == 7)
            next = e->actionlist[3].animidx >= 0 ? 3 : 4;
        break;
    case 0:
        if (e->type == 0x1D) {
            interrupt = daction < 0x1C ? 0 : 2;
            repeat = 0;
        }
        if (e->type == 0x1B) {
            interrupt = 2;
        } else if (daction == 3) {
            if (e->actionlist[9].animidx >= 0) {
                next = 9;
                interrupt = 0;
            }
        } else if (daction == 4) {
            if (e->actionlist[11].animidx >= 0) {
                next = 0xB;
                interrupt = 0;
            }
        } else if (daction == 0xC || daction == 0xE || daction == 0x10) {
            interrupt = 0;
        }
        break;
    case 0xB:
        if (daction >= 0x1C) {
            interrupt = 2;
        } else {
            interrupt = 0;
            repeat = 0;
            next = e->actionlist[4].animidx >= 0 ? 4 : 3;
        }
        break;
    case 9:
        if (daction >= 0x1C) {
            interrupt = 2;
        } else {
            interrupt = 0;
            repeat = 0;
            next = e->actionlist[3].animidx >= 0 ? 3 : 4;
        }
        break;
    case 8:
    case 0xA:
        if (daction >= 0x1C) {
            interrupt = 2;
        } else {
            interrupt = 0;
            repeat = 0;
            next = 0;
        }
        break;
    case 3:
    case 5:
    case 6:
    case 7:
        if (e->type == 0x1D) {
            if (daction != 0)
                break;
            repeat = 0;
            next = 0;
        } else if (daction != 0) {
            break;
        }
        if (e->actionlist[8].animidx >= 0)
            next = 8;
        interrupt = 0;
        break;
    case 4:
        if (daction == 0) {
            if (e->actionlist[10].animidx >= 0) {
                next = 0xA;
                interrupt = 0;
            }
        }
        break;
    case 0x1D:
        interrupt = 0;
        repeat = 0;
        if (e->actionlist[31].animidx >= 0)
            next = 0x1F;
        break;
    case 2:
    case 0x1C:
    case 0x1E:
    case 0x1F:
    case 0x20:
        interrupt = 0;
        repeat = 0;
        break;
    case 0xC:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else
            next = 0xD;
        break;
    case 0xD:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else if (e->actionlist[14].animidx >= 0)
            next = 0xE;
        else if (daction == 0xC)
            next = 0xC;
        break;
    case 0xE:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else
            next = 0xF;
        break;
    case 0xF:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else if (daction == 0xC)
            next = 0xC;
        break;
    case 0x10:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else
            next = 0x11;
        break;
    case 0x12:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else
            next = 0x13;
        break;
    case 0x14:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else
            next = 0x15;
        break;
    case 0x13:
    case 0x15:
        if (daction == 0) {
            if (e->coll_pnum >= 0)
                next = 0xC;
        }
        break;
    case 0x16:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else if (daction == 0x16)
            next = 0x17;
        break;
    case 0x17:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else if (daction == 0x16)
            next = 0x16;
        break;
    case 0x18:
        if (e->actionlist[24].animidx < 0)
            action = next = 0x19;
        /* fall through */
    case 0x19:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else
            next = 0x1A;
        break;
    case 0x1A:
        interrupt = 0;
        repeat = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        else if (daction == 0x18)
            next = 0x19;
        else if (daction == 0)
            next = 0x1B;
        break;
    case 0x1B:
        next = 0;
        /* fall through */
    case 0x11:
        repeat = 0;
        interrupt = 0;
        if (daction >= 0x1C)
            interrupt = 2;
        break;
    }

    switch (next) {
    case 0xE:
    case 0x10:
    case 0x12:
    case 0x14:
        if (e->actionlist[next].animidx < 0)
            next = 0xC;
        break;
    case 3:
    case 0xB:
        if (e->actionlist[next].animidx < 0)
            next = 4;
        break;
    case 4:
    case 9:
        if (e->actionlist[next].animidx < 0)
            next = 3;
        break;
    case 8:
    case 0xA:
    case 0x1B:
        if (e->actionlist[next].animidx < 0)
            next = 0;
        break;
    case 0x19:
        if (e->actionlist[next].animidx < 0)
            next = 0x18;
        break;
    }

    seq = e->actionlist[next].animidx;
    if (seq < 0) {
        if (next == 0x20)
            seq = e->actionlist[29].animidx;
        if (seq < 0) {
            seq = e->actionlist[0].animidx < 0 ? 0 : e->actionlist[0].animidx;
            repeat = 1;
            if (interrupt)
                interrupt = 2;
        }
    }
    atree = &e->atree;
    atree->animinfo.repeat = repeat;
    if (AnimateATree(atree, seq, interrupt)) {
        switch (action) {
        case 0xC:
        case 0xE:
        case 0x12:
        case 0x14:
            if (next == 0xD || next == 0xF || next == 0x13 || next == 0x15)
                e->attack_flag |= 1;
            break;
        case 0x10:
            if (next == 0x11)
                e->attack_flag |= 2;
            break;
        case 0x18:
        case 0x19:
            if (next == 0x1A)
                e->attack_flag |= 0x10;
            break;
        case 0x16:
            if (next == 0x17)
                e->attack_flag |= 0x10;
            break;
        }

        switch (next) {
        case 0xC:
        case 0xE:
            if (e->type == 0x1B) {
                fx = StartEnemyAtkFX(0, 0);
                SfxSetParent(fx, e->objgrp.node);
            }
            break;
        case 0x10:
            if (e->type == 0x1B) {
                fx = StartEnemyAtkFX(0, 1);
                SfxSetParent(fx, e->objgrp.node);
            }
            break;
        case 0xD:
        case 0xF:
        case 0x11:
        case 0x1D:
        case 0x20:
            break;
        default:
            if (e->type == 0x1B)
                SfxDeleteParented(e->objgrp.node, 0, -1);
            break;
        }

        frac = 0.0f;
        secs = 0.0f;
        if (next >= 0x18 && next <= 0x1A)
            frac = e->idle_time * level_data->ene_mrate + e->idle_frac;
        if (frac > 0.0) {
            while (frac > 1.0) {
                secs += 1.0;
                frac -= 1.0;
            }
            e->idle_frac = frac;
            e->idle_secs = secs;
            if (secs >= 1.0)
                e->idle_secs = e->atree.animinfo.numframes * 0.0333333333 + secs;
        }
        return next;
    }
    return action;
}
