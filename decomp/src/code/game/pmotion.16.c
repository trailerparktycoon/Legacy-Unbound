/* code\game\pmotion.c (PMOTION.OBJ), 0x6E100-0x6EB50: try_location and
 * _get_player_pos. try_location is a static with the PDB parameter list; cl
 * gives it the original's register arguments (pp in eax, new_plyr in edi,
 * tpos in esi) since its only caller is in this unit. */
#include <math.h>
#include "shared/player.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/world.h"
#include "game/worldcol.h"
#include "game/newcam.h"                 /* struct TRANSMITTER */
#include "game/critter.h"

extern int game_mode;
extern int transmitter1;                 /* the screen's lower y limit */
extern int ULIM;                         /* the screen's upper y limit */
extern float unitmat[4][4];
extern struct worldcol player_floor_col;
extern float lbl_00124E80[4][2];         /* new_offset_start: each player's x, z start offset */
extern float lbl_00124EA0[16][2];        /* new_offset: the x, z offsets tried around a player */
extern char lbl_00124F20[];              /* a debug message format */
extern float lbl_00BB4F50[3];            /* PlayerStartPos */
extern float lbl_00BCD844;               /* PlayerStartYaw */
extern float lbl_00BD12E0[14][3];        /* PlayerInitStartPos */
extern struct TRANSMITTER *lbl_00BD12BC; /* StartTransmitter */
extern float lbl_00BD4B94;               /* FloorPos default y */
extern int lbl_00BD4C00;                 /* CurWorld */
extern int lbl_00BD4CF0;                 /* start of stage */
extern struct worldobj *lbl_00BAC144;    /* the world object players stand on */
extern int lbl_00BEBF98;                 /* LockCamReq */
extern int lbl_0013420C;                 /* boss camera inited */
extern int lbl_00BEBFD8;                 /* LLIM */
extern int lbl_00BEB5B8;                 /* RLIM */
#define CINST(i) ((char *)&CritterInsts[i])

float FloorPos(float *pos, float defy, float rad, int nocol);
struct worldobj *FloorCollide(float *pos, struct worldcol *floorcol, float rad,
                              float topdy, float botdy, int line, int nocol);
struct worldobj *PlayerWallCollide(float *startp, float *endp, float *collp, float rad);
int PlayerCollidePlayers(struct player *p, float *startp, float *endp, float *resp,
                         float rad, float hheight, int first);
struct item *ItemCollide(float *startp, float *endp, float *colp, float rad, int all);
int PlayerItemCollision(struct player *pp, struct item *ip);
int PlayerCollideEnemies(struct player *pp, float *ppos, float *npos, float *colp,
                         float prad, float phheight);
void UpdateObjOffsets(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void GetObjWorldMat(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void get_screen_pos(int num, float *x, float *y, float *point);
int RandInt(int max);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void YawMat3(float angle, float (*uv)[4]);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
int CritterDamage(char *crit, float amt, int pidx, int type, float *hitpos,
                  float *damagedir, int audio);
int damage_enemy(struct enemy *e_ptr, float damage, int player, int type,
                 float *hitpos, float *damagedir, int audio);
void UpdatePlayerWorldMat(struct player *pp, int offsets);
void AudioEndGame(char *fmt, ...);       /* an empty debug print */

/* Places new_plyr at tpos next to pp. Returns 1 when the spot is clear; 0 when
 * it is not, and when only an enemy is in the way it copies tpos to altpos
 * and that enemy's index to *foundalt. */
static int try_location(struct player *pp, struct player *new_plyr, float *tpos, float *altpos,
                 int *foundalt, int floor)
{
    float ppos[3];
    float colp[3];
    float prad;
    float phheight;
    float x;
    float y;
    float d;
    int surf;
    struct worldobj *wobj;
    struct item *ip;
    int e;

    prad = new_plyr->rad;
    phheight = new_plyr->hht;
    ppos[0] = pp->objgrp.coll_pos[0];
    ppos[1] = pp->objgrp.coll_pos[1];
    ppos[2] = pp->objgrp.coll_pos[2];
    surf = pp->floor_surf & 0x38;
    if (floor) {
        y = FloorPos(tpos, lbl_00BD4B94, prad * 0.5, 1);
        if (!lbl_00BAC144)
            return 0;
        wobj = pp->floor_wobj;
        if (wobj && (wobj->flags & 0x1000) && wobj != lbl_00BAC144)
            return 0;
        d = fabs(y - pp->floory);
        if (d > 6.0 || (d > 3.0 && !surf))
            return 0;
        tpos[1] = y;
    } else {
        tpos[1] = pp->floory;
    }
    new_plyr->objgrp.worldmat[3][0] = tpos[0];
    new_plyr->objgrp.worldmat[3][1] = tpos[1];
    new_plyr->objgrp.worldmat[3][2] = tpos[2];
    UpdateObjOffsets(&new_plyr->objgrp, new_plyr->coll_offset, new_plyr->attn_offset);
    if (game_mode != 0x400C && !lbl_00BEBF98 && !lbl_0013420C) {
        get_screen_pos(0, &x, &y, new_plyr->objgrp.attn_pos);
        if ((float)(lbl_00BEBFD8 + 30) > x)
            return 0;
        if ((float)(lbl_00BEB5B8 - 30) < x)
            return 0;
        if ((float)(transmitter1 - 20) < y)
            return 0;
        if ((float)(ULIM + 40) > y)
            return 0;
    }
    tpos[1] += new_plyr->coll_offset[1];
    if (PlayerWallCollide(ppos, tpos, 0, 1.0f))
        return 0;
    if (PlayerCollidePlayers(new_plyr, tpos, tpos, colp, prad, phheight, 1) >= 0)
        return 0;
    ip = ItemCollide(ppos, tpos, 0, prad, 0);
    new_plyr->colitem = ip;
    if (ip && PlayerItemCollision(new_plyr, ip))
        return 0;
    e = PlayerCollideEnemies(new_plyr, tpos, tpos, colp, prad, phheight);
    if (e >= 0) {
        altpos[0] = tpos[0];
        altpos[1] = tpos[1];
        altpos[2] = tpos[2];
        *foundalt = e;
    } else {
        return 1;
    }
    return 0;
}

void get_player_pos(int num, int start_mode)
{
    int other = -1;
    int found = -1;
    int foundalt = -1;
    float tpos[3];
    float ppos[3];
    float altpos[3];
    float mat[4][4];
    float rad;
    float dx;
    float dz;
    double ang;
    float y;
    int first;
    int i;
    int n;
    int j;
    int ok;
    struct player *pp;
    struct player *op;

    if (lbl_00BD4C00 < 0)
        return;
    pp = &players[num];
    pp->floor_wobj = 0;
    if (pp->state != 1 && pp->state != 4)
        return;
    GetObjWorldMat(&pp->objgrp, pp->coll_offset, pp->attn_offset);
    first = RandInt(4);

    /* Start next to the first active player before this one. */
    if (game_mode == 0x400C || lbl_00BD4CF0) {
        for (i = 0; i < 4; i++) {
            if (i >= num)
                break;
            if ((players[i].state == 1 || players[i].state == 4) && !(players[i].anim_flag & 0x20))
                break;
        }
        if (start_mode == 1)
            found = -2;
        if (i != num && i < 4) {
            op = &players[i];
            op->floory = op->objgrp.worldmat[3][1];
            CopyMat4(op->objgrp.worldmat, pp->objgrp.worldmat);
            pp->pyr[0] = op->pyr[0];
            pp->pyr[1] = op->pyr[1];
            pp->pyr[2] = op->pyr[2];
            rad = op->rad + 0.5;
            tpos[0] = op->objgrp.coll_pos[0];
            tpos[1] = op->objgrp.coll_pos[1];
            tpos[2] = op->objgrp.coll_pos[2];
            dx = (lbl_00124E80[num][0] - lbl_00124E80[i][0]) * rad;
            dz = (lbl_00124E80[num][1] - lbl_00124E80[i][1]) * rad;
            ang = lbl_00BD12BC ? lbl_00BD12BC->pyr[1] : 0.0;
            tpos[0] += dx * cos(ang) + dz * sin(ang);
            tpos[2] += dz * cos(ang) - dx * sin(ang);
            if (try_location(op, pp, tpos, altpos, &foundalt, 1)) {
                found = i;
            } else if (start_mode == 2) {
                CopyMat4(op->objgrp.worldmat, pp->objgrp.worldmat);
                found = i;
            }
        }
    }

    /* Else try the spots around each other player, from a random one. */
    if (found == -1) {
        for (n = 0; n < 4; n++) {
            i = (first + n) % 4;
            if (i == num)
                continue;
            op = &players[i];
            if (op->state != 1 && op->state != 4 && op->state != 8)
                continue;
            if (!op->objgrp.node)
                continue;
            other = i;
            if (op->anim_flag & 0x20) {
                ppos[0] = op->savepos[0];
                ppos[1] = op->savepos[1];
                ppos[2] = op->savepos[2];
            } else {
                ppos[0] = op->objgrp.worldmat[3][0];
                ppos[1] = op->objgrp.worldmat[3][1];
                ppos[2] = op->objgrp.worldmat[3][2];
            }
            op->floor_wobj = FloorCollide(ppos, &player_floor_col, 0.5f, 4.0f, -10.0f, 1, 1);
            op->floor_surf = player_floor_col.wobj ? player_floor_col.wobj->flags : 0;
            op->floory = player_floor_col.mat[3][1];
            CopyMat3(op->objgrp.worldmat, pp->objgrp.worldmat);
            pp->objgrp.worldmat[3][0] = ppos[0];
            pp->objgrp.worldmat[3][1] = ppos[1];
            pp->objgrp.worldmat[3][2] = ppos[2];
            pp->pyr[0] = op->pyr[0];
            pp->pyr[1] = op->pyr[1];
            pp->pyr[2] = op->pyr[2];
            rad = op->rad + 0.5;
            for (j = 0; j < 16; j++) {
                tpos[0] = op->objgrp.coll_pos[0];
                tpos[1] = op->objgrp.coll_pos[1];
                tpos[2] = op->objgrp.coll_pos[2];
                tpos[0] += rad * lbl_00124EA0[j][0];
                tpos[2] += rad * lbl_00124EA0[j][1];
                if (try_location(op, pp, tpos, altpos, &foundalt, 1)) {
                    found = i;
                    break;
                }
            }
            if (found >= 0) {
                MBNodeSetParent(pp->objgrp.node, op->objgrp.node->parent);
                pp->floor_wobj = op->floor_wobj;
                break;
            }
        }
    }

    if (found < 0) {
        if (other >= 0) {
            /* No clear spot: take another player's place, or an enemy's. */
            CopyMat4(players[other].objgrp.worldmat, pp->objgrp.worldmat);
            pp->pyr[0] = players[other].pyr[0];
            pp->pyr[1] = players[other].pyr[1];
            pp->pyr[2] = players[other].pyr[2];
            if (foundalt >= 0) {
                pp->objgrp.worldmat[3][0] = altpos[0];
                pp->objgrp.worldmat[3][1] = altpos[1];
                pp->objgrp.worldmat[3][2] = altpos[2];
                if (foundalt >= 0x10000)
                    CritterDamage(CINST(foundalt & 0xFFFF), 99999.0f, -2, 0, 0, 0, 1);
                else
                    damage_enemy(&enemies[foundalt], 9999.0f, -2, 0, 0, 0, 1);
            } else {
                y = pp->objgrp.worldmat[3][1];
                pp->objgrp.worldmat[3][1] = pp->floory = FloorPos(pp->objgrp.worldmat[3], y, 0.5f, 1);
                MBNodeSetParent(pp->objgrp.node, players[other].objgrp.node->parent);
                pp->floor_wobj = players[other].floor_wobj;
                AudioEndGame(lbl_00124F20);
            }
        } else {
            /* Nobody to start beside: the level's start position. */
            CopyMat4(unitmat, mat);
            YawMat3(lbl_00BCD844, mat);
            rad = pp->rad + 0.5;
            tpos[0] = lbl_00BB4F50[0];
            tpos[1] = lbl_00BB4F50[1];
            tpos[2] = lbl_00BB4F50[2];
            y = FloorPos(tpos, lbl_00BD4B94, rad * 0.5, 1);
            if (!lbl_00BAC144) {
                ok = 0;
            } else if (fabs(y - tpos[1]) > 3.0) {
                ok = 0;
            } else {
                tpos[1] = y;
                ok = 1;
            }
            for (j = 0; j < 16 && !ok; j++) {
                tpos[0] = lbl_00BB4F50[0];
                tpos[1] = lbl_00BB4F50[1];
                tpos[2] = lbl_00BB4F50[2];
                tpos[0] += rad * lbl_00124EA0[j][0];
                tpos[2] += rad * lbl_00124EA0[j][1];
                y = FloorPos(tpos, lbl_00BD4B94, rad * 0.5, 1);
                if (!lbl_00BAC144) {
                    ok = 0;
                } else if (fabs(y - tpos[1]) > 3.0) {
                    ok = 0;
                } else {
                    tpos[1] = y;
                    ok = 1;
                }
            }
            if (!ok) {
                tpos[0] = lbl_00BD12E0[0][0];
                tpos[1] = lbl_00BD12E0[0][1];
                tpos[2] = lbl_00BD12E0[0][2];
            }
            mat[3][0] = tpos[0];
            mat[3][1] = tpos[1];
            mat[3][2] = tpos[2];
            pp->floory = mat[3][1] = FloorPos(mat[3], tpos[1], 0.5f, 1);
            CopyMat4(mat, pp->objgrp.worldmat);
            pp->pyr[0] = 0;
            pp->pyr[1] = lbl_00BCD844;
            pp->pyr[2] = 0;
        }
    } else if (game_mode == 0x400C) {
        CopyMat4(unitmat, mat);
        YawMat3(lbl_00BCD844, mat);
        CopyMat3(mat, pp->objgrp.worldmat);
        pp->pyr[0] = 0;
        pp->pyr[1] = lbl_00BCD844;
        pp->pyr[2] = 0;
    }
    pp->pmotion = 0;
    UpdatePlayerWorldMat(pp, 0);
}
