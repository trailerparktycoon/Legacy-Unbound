/* code\game\player.c: whole-file source for inactivate_player, kill_player
 * and abort_player (0x6A190-0x6A3F0); player.24.c and player.24b.c include
 * it and cc.py drops what lies outside the unit. All three inline the same
 * teardown of a player in the world. They call the register-argument statics
 * end_see_thru, kill_got_it and drop_keys, which are copied here;
 * symbols_manual.txt names them, so cc.py drops the copies. */
#include "game/player.h"
#include "game/gamemain.h"
#include "shared/item.h"
#include "game/items.h"

extern int lbl_00BD4C00;                         /* CurWorld */
extern int lbl_00BD4BC0;                         /* the level within the world */
extern int lbl_00BED088;                         /* BossType */
extern float lbl_00BB4F50[3];                    /* where a player last died */
extern float unitmat[4][4];
extern char lbl_00124C84[];
extern char lbl_00124C88[];
extern struct blitinst *lbl_00BCD8E0[4][7];
extern struct atree lbl_00BD49A0[4];
extern struct mbnode *lbl_00BD4930[4];
extern struct item *lbl_00BD4980[4];
extern struct mbnode *lbl_00BD48E0[4];
extern struct mbnode *lbl_00BD13A0[4];

void controls_remove_active_player(int p);
void del_target(struct OBJGRP *objgrp);
void remove_player_geo(int plyr);
void kill_death_sound(void);
void setup_player_display(int plyr);
void clear_player(int plyr, int flag);
void MBBlitSetHide(struct blitinst *blit, int hide);
void PlayerRestoreState(int pnum);
void PlayersSetWaveDied(int plyr, int world, int level);
void AtreeDelete(struct atree *atree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void CopyMat4(float (*src)[4], float (*dst)[4]);
struct item *AddItem(int type, int subtype, char *desc, float (*mat)[4]);

static void end_see_thru(int plyr)
{
    struct item *ip;

    if (lbl_00BD49A0[plyr].root)
        AtreeDelete(&lbl_00BD49A0[plyr]);
    MBTreeSetFlags(lbl_00BD4930[plyr], 1, 0);
    ip = lbl_00BD4980[plyr];
    if (ip && ip->objgrp.node) {
        MBNodeSetParent(ip->objgrp.node, lbl_00BD48E0[plyr]);
        MBTreeSetAlpha(ip->objgrp.node, 0, 1);
        CopyMat3(lbl_00BD13A0[plyr]->mat, ip->objgrp.node->mat);
        ip->objgrp.node->mat[3][0] = lbl_00BD13A0[plyr]->mat[3][0];
        ip->objgrp.node->mat[3][1] = lbl_00BD13A0[plyr]->mat[3][1];
        ip->objgrp.node->mat[3][2] = lbl_00BD13A0[plyr]->mat[3][2];
    }
    lbl_00BD4980[plyr] = 0;
}

static void kill_got_it(int who)
{
    int i;

    for (i = 0; i < 24; i++) {
        if (got_it[i].who == who) {
            got_it[i].mode = 0;
            if (got_it[i].bkpic) {
                MBRemoveBlit(got_it[i].bkpic);
                got_it[i].bkpic = 0;
            }
            if (got_it[i].pic) {
                MBRemoveBlit(got_it[i].pic);
                got_it[i].pic = 0;
            }
        }
    }
}

static void drop_keys(struct player *pp)
{
    float mat[4][4];
    struct item *item;

    if (pp->keys > 0 && lbl_00BD4C00 != 13) {
        CopyMat4(unitmat, mat);
        mat[3][0] = lbl_00BB4F50[0];
        mat[3][1] = lbl_00BB4F50[1];
        mat[3][2] = lbl_00BB4F50[2];
        CopyMat4(pp->objgrp.worldmat, mat);
        if (lbl_00BED088 < 0) {
            item = AddItem(1, 2, pp->keys == 1 ? lbl_00124C84 : lbl_00124C88, mat);
            if (item)
                ITEM_DATA_AMT(item) = pp->keys;
        }
    }
    pp->keys = 0;
}

/* The teardown the three functions inline. The powerups are cleared a word
 * at a time: memset sets up its rep stosd in another order. */
#define REMOVE_PLAYER(pp, num)                                       \
    do {                                                             \
        del_target(&(pp)->objgrp);                                   \
        end_see_thru(num);                                           \
        kill_got_it(num);                                            \
        drop_keys(pp);                                               \
        remove_player_geo(num);                                      \
        kill_death_sound();                                          \
        {                                                            \
            int *word = (int *)(pp)->powerups;                       \
            int k;                                                   \
                                                                     \
            for (k = 0; k < 128; k++)                                \
                word[k] = 0;                                         \
        }                                                            \
        (pp)->npowerups = 0;                                         \
        (pp)->atts.special = 0;                                      \
    } while (0)

void inactivate_player(int num)
{
    struct player *pp = &players[num];
    int i;

    pp->has_played = 0;
    pp->state = 0;
    pp->mstate = 0;
    pp->pmstate = 0;
    controls_remove_active_player(num);
    pp->timer.stats = 180;
    if (pp->objgrp.node)
        REMOVE_PLAYER(pp, num);
    if (game_mode & 0x4000) {
        setup_player_display(num);
        for (i = 0; i < 7; i++)
            MBBlitSetHide(lbl_00BCD8E0[num][i], 1);
    }
    clear_player(num, 1);
}

void kill_player(int num)
{
    struct player *pp = &players[num];

    if (lbl_00BD4C00 == 13) {
        pp->state = 1;
        PlayerRestoreState(num);
        return;
    }
    PlayersSetWaveDied(num, lbl_00BD4C00, lbl_00BD4BC0);
    pp->state = 11;
    pp->mstate = 1;
    setup_player_display(num);
    pp->health = 0;
    if (pp->objgrp.node) {
        lbl_00BB4F50[0] = pp->objgrp.worldmat[3][0];
        lbl_00BB4F50[1] = pp->objgrp.worldmat[3][1];
        lbl_00BB4F50[2] = pp->objgrp.worldmat[3][2];
        REMOVE_PLAYER(pp, num);
    }
    setup_player_display(num);
}

void abort_player(int num)
{
    struct player *pp = &players[num];

    if (!pp->state)
        return;
    if (pp->objgrp.node)
        REMOVE_PLAYER(pp, num);
    pp->quest_item = 0;
    pp->health = 0;
    pp->state = 11;
    pp->mstate = 1;
    setup_player_display(num);
}
