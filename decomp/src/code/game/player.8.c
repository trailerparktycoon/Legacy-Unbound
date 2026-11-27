/* code\game\player.c, eighth part: 0x65A10-0x66030 (_load_player and
 * _set_player_default_atts). _check_player_atts (0x66030) follows in
 * player.8n.c, non-matching. */
#include "game/player.h"
#include "game/atree.h"

extern char lbl_00136A0C[];                      /* name buffer */
extern char lbl_00124B70[];
extern char lbl_00124B9C[];
extern char lbl_00124BA4[];
extern char lbl_00124BC0[];
extern char lbl_00124BC8[];
extern char lbl_00124BD0[];
extern char lbl_00124BDC[];
extern char lbl_00124BE4[];
extern char lbl_00124BEC[];
extern char lbl_00124BF8[];
extern char lbl_00124C08[];
extern char lbl_00124C10[];
extern char lbl_00124C18[];
extern char lbl_00123B60[][4];                     /* per-type model prefixes */
extern char *lbl_00123BD4[];                     /* per-colour names */
extern char *player_rhand[];
extern char *player_lhand[];
extern int player_multiple_models[];
extern char *player_sumner_desc;
extern int codes_enabled;
extern int lbl_00BD4C00;                         /* current world */
extern int lbl_00BD4BC0;                         /* current level */
extern struct atreelist *lbl_00BD4920;           /* weapon models */
extern struct mbnode *PlayerRootNode;              /* PlayerRootNode */
extern float unitmat[4][4];
extern char *PActionDesc[];
extern float fight_range[2];
extern float armor_range[2];
extern float magic_range[2];
extern float speed_range[2];
extern float missiledmg_range[2];
extern float lbl_00123EEC[2];
extern int lbl_00136240;
extern PLAYERCONTROL PlayerControl[4];

int sprintf(char *buf, const char *fmt, ...);
char *strncpy(char *dst, const char *src, unsigned int n);
int toupper(int c);
char *strcpy(char *dst, const char *src);
void FatalErrorC(const char *str, unsigned int color);
void FatalErrorf(const char *fmt, ...);
void set_hidden_player(struct player *pp);
int load_player_model(int num, struct player *pp, int color, char *hidden);
void LoadPlyrData(int index, int alttype, int doresolve);
void PlayerUpdateAtts(struct player *pp, int alttype, struct P_SAVE_ATTS *sa);
void InitPlayerMissiles(struct player *pp);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
struct anode *AtreeListInit(struct atreelist *atreelist, char *desc, struct atree *atree,
                            char *prefix, unsigned int flags);
struct anode *AtreeFindMbidxNode(struct anode *anode, int mbidx);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void InitActions(struct atree *atree, struct ACTIONANIM *list, char **desc);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent,
                           unsigned int flags);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBPsysSetDebugNode(struct mbnode *node, int a);
int AddSpecialTexmod(int dstmodel, char *dest, int srcmodel, char *source, int nframes,
                     int rate);
void reset_sel_menu(int plyr);
void *memset(void *p, int c, unsigned int n);

void load_player(int plyr, struct player *pp)
{
    int color;
    int type;
    int level;
    int idx;
    struct anode *an;
    struct mbnode *node;
    char tmp[16];
    char *s;

    if (pp->objgrp.node)
        FatalErrorC(lbl_00124B70, 0x800000);
    if (codes_enabled > 0)
        set_hidden_player(pp);
    if (pp->hidden) {
        pp->model = load_player_model(plyr, pp, plyr, pp->hidden);
    } else {
        if (lbl_00BCDA00[plyr].type == pp->alttype
            && lbl_00BCDA00[plyr].color == pp->plyr_color
            && lbl_00BCDA00[plyr].hidden == 0
            && lbl_00BCDA00[plyr].level == pp->lv / 10)
            pp->model = lbl_00BCDA00[plyr].model;
        else
            pp->model = load_player_model(plyr, pp, -1, 0);
    }
    color = pp->plyr_color;
    type = pp->alttype;
    LoadPlyrData(plyr, type, 0);
    if (lbl_00BD4920)
        InitPlayerMissiles(pp);
    type = pp->alttype;
    if (pp->hidden) {
        s = pp->hidden;
        strcpy(tmp, s);
        for (s = tmp; *s; s++)
            *s = toupper(*s);
    } else {
        strcpy(tmp, lbl_00123BD4[color]);
    }
    sprintf(lbl_00136A0C, lbl_00124B9C, lbl_00123B60[type], tmp);
    strncpy(pp->prefix, lbl_00136A0C, 8);
    pp->objgrp.node = MBNewNode(PlayerRootNode, unitmat, 1);
    pp->objgrp.flags = 0;
    pp->atree.root = AtreeListInit(lbl_00BCDA00[plyr].animmem, lbl_00123B60[pp->type],
                                   &pp->atree, lbl_00136A0C, 0x800);
    if (!pp->atree.root)
        FatalErrorf(lbl_00124BA4, lbl_00123B60[pp->type]);
    MBNodeSetParent(pp->atree.root->node, pp->objgrp.node);
    InitActions(&pp->atree, pp->actionlist, PActionDesc);
    if (game_mode != 0x4012 && game_mode != 0x400D && game_mode != 0x400F
        && game_mode != 0x4016)
        LoadPlyrData(plyr, pp->alttype, 1);
    pp->dmgdbgnode = 0;
    sprintf(lbl_00136A0C, lbl_00124BC0, pp->prefix, player_rhand[type]);
    an = AtreeFindMbidxNode(pp->atree.root,
                            MBOX_FindObject_Sub(lbl_00136A0C, pp->model, pp->model, 1));
    if (an)
        pp->rhand = an->node;
    else
        pp->rhand = 0;
    sprintf(lbl_00136A0C, lbl_00124BC8, pp->prefix, player_lhand[type]);
    an = AtreeFindMbidxNode(pp->atree.root,
                            MBOX_FindObject_Sub(lbl_00136A0C, pp->model, pp->model, 1));
    if (an)
        pp->lhand = an->node;
    else
        pp->lhand = 0;
    sprintf(lbl_00136A0C, lbl_00124BD0, pp->prefix);
    idx = MBOX_FindObject_Sub(lbl_00136A0C, pp->model, pp->model, -1);
    if (idx >= 0 && (an = AtreeFindMbidxNode(pp->atree.root, idx))) {
        pp->glow = an->node;
        MBTreeSetFlags(an->node, 0x800810, 0);
    } else {
        pp->glow = 0;
    }
    sprintf(lbl_00136A0C, lbl_00124BDC, pp->prefix);
    an = AtreeFindMbidxNode(pp->atree.root,
                            MBOX_FindObject_Sub(lbl_00136A0C, pp->model, pp->model, 1));
    if (an)
        pp->head = an->node;
    else
        pp->head = 0;
    sprintf(lbl_00136A0C, lbl_00124BE4, pp->prefix);
    an = AtreeFindMbidxNode(pp->atree.root,
                            MBOX_FindObject_Sub(lbl_00136A0C, pp->model, pp->model, 1));
    if (an)
        pp->dummy = an->node;
    else
        pp->dummy = 0;
    if (lbl_00BD4920) {
        if (pp->lv >= 50)
            level = 2;
        else
            level = pp->lv >= 10;
        if (!player_multiple_models[pp->alttype] && pp->alttype < 8 && !pp->hidden)
            sprintf(lbl_00136A0C, lbl_00124BF8, lbl_00123BD4[color], level + 1);
        else
            sprintf(lbl_00136A0C, lbl_00124BEC);
        idx = MBOX_FindObject_Sub(lbl_00136A0C, pp->model, pp->model, 1);
        pp->weapnode = MBNewObject(idx, 0, pp->rhand, 0x810);
        pp->weap_texmod = -1;
        if (pp->type == 7) {
            pp->weapnode->flags |= 0x4000000;
            pp->weap_texmod = AddSpecialTexmod(pp->model, lbl_00124C10,
                                               lbl_00BCDA00[plyr].model2,
                                               lbl_00124C08, 5, 1);
        }
    }
    pp->weapspecial = 0;
    pp->shield = 0;
    pp->helmet = 0;
    pp->familiar.root = 0;
    pp->special_anim.root = 0;
    pp->weapfxtree.root = 0;
    pp->cloak = 0;
    pp->specialfx = -1;
    pp->ittag = 0;
    pp->hand_of_death = 0;
    pp->health_vamp_flag = 0;
    pp->mikey_dropped_flag = 0;
    pp->hand_of_death_flag = 0;
    pp->mikey_obj_atree.root = 0;
    pp->mikey_objgrp.node = 0;
    idx = MBOX_FindObject_Sub(lbl_00124C18, pp->model, pp->model, 1);
    pp->shadow = MBNewObject(idx, unitmat, 0, 0x880);
    pp->shadow->zmod = -36;
    pp->ambientadd = 0;
    node = pp->rhand;
    if (node || (node = pp->lhand) || (node = pp->head))
        MBPsysSetDebugNode(node, 0);
    MBTreeSetFlags(pp->objgrp.node, 2, 0);
    if (pp->shadow) {
        if (lbl_00BD4C00 == 12 && lbl_00BD4BC0 == 8) {
            MBTreeSetFlags(pp->shadow, 2, 1);
            return;
        }
        MBTreeSetFlags(pp->shadow, 2, 0);
    }
}

void set_player_default_atts(struct player *pp)
{
    int i;
    int alt = pp->alttype;
    int idx = pp->index;

    for (i = 0; i < 16; i++) {
        LoadPlyrData(idx, i, 0);
        pp->save.atts[i].fight_add = 0;
        pp->save.atts[i].armor_add = 0;
        pp->save.atts[i].magic_add = 0;
        pp->save.atts[i].speed_add = 0;
    }
    PlayerUpdateAtts(pp, alt, 0);
}
