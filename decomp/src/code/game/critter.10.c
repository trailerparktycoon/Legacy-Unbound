/* code\game\critter.c, 0x36FF0-0x37200 (CritterCollideItems). Not matching
 * (11 bytes longer, within the range). The rest of
 * 0x36780-0x36FF0 takes register arguments (NodeLookAtPos,
 * CritterLookAtPlayer, SafeRockNearestTarget, CritterNodeEnemyCollide) or
 * calls the register-argument static CritterMoveNodeCol
 * (CritterCollidePlayers). */
#include "game/critter.h"
#include "shared/gauntworld.h"
#include "shared/item.h"



extern void StartItemGrid(float *pos, float rad);
extern int NextGridItem(void);
extern int CritterColItem(struct crit_inst *crit, struct item *item);
extern float ItemCollSub(struct item *item, float *from, float *to, float *out,
                         float rad, float height);
extern float DamageItem(struct item *item, float damage, int, int);

int CritterCollideItems(struct crit_inst *crit, float *vel)
{
    float best;
    float rad;
    float dmg;
    float crad;
    float height;
    float pos[3];
    float out[3];
    struct item *item;
    float *cp;
    struct crit_colnode_inst *cn;
    int idx;
    int r;
    int i;

    rad = crit->type->rad;
    height = crit->type->hht;
    pos[0] = vel[0] + crit->objgrp.coll_pos[0];
    pos[1] = crit->objgrp.coll_pos[1] + vel[1];
    pos[2] = vel[2] + crit->objgrp.coll_pos[2];
    best = -1.0f;
    StartItemGrid(pos, rad);
    for (idx = NextGridItem(); idx >= 0; idx = NextGridItem()) {
        item = &Items[idx];
        r = CritterColItem(crit, item);
        if (!r)
            continue;
        if (crit->type->flags & 0x100) {
            for (i = 0; i < crit->type->ncolnodes; i++) {
                cn = &crit->colnodes[i];
                if (cn->mbnode && !(cn->damage >= cn->maxdamage) && cn->colnode->flags & 8) {
                    cp = cn->worldmat[3];
                    pos[0] = cp[0] + vel[0];
                    pos[1] = cp[1] + vel[1];
                    pos[2] = cp[2] + vel[2];
                    crad = cn->colnode->rad;
                    best = ItemCollSub(item, cp, pos, out, crad, crad);
                    if (best >= 0.0)
                        break;
                }
            }
        } else {
            cp = crit->objgrp.coll_pos;
            pos[0] = cp[0] + vel[0];
            pos[1] = cp[1] + vel[1];
            pos[2] = cp[2] + vel[2];
            best = ItemCollSub(item, cp, pos, out, rad, height);
        }
        if (best >= 0.0 && r != 2) {
            if (r == 3) {
                dmg = crit->type->fight;
                dmg *= level_data->ene_damage;
                if (DamageItem(item, dmg, 0, -1) == 0.0f)
                    continue;
            }
            vel[2] = 0;
            vel[0] = 0;
        }
    }
    return 0;
}
