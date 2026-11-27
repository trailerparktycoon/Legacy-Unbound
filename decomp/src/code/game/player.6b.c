/* code\game\player.c, sixth part, second unit: 0x64E00-0x65210
 * (_reset_players to _load_player_model). reset_players_sub (0x64980) is
 * parked: the draft below matches but for the scheduling of two
 * instructions before the fourth loop and of the state store among
 * MBNewBlit's argument pushes. It is under
 * PLAYER6B_DRAFTS, which player.6c.c defines. */
#include "game/player.h"

/* the status panel's icon blits, placed per player */
struct plyr_panelicon {
    int tex;                                     /* 0x00 */
    char *name;                                  /* 0x04 */
    int x;                                       /* 0x08 */
    int y;                                       /* 0x0C */
    int z;                                       /* 0x10 */
}; /* 0x14 */

extern char lbl_00136A0C[];                      /* name buffer */
extern unsigned short box_lx[];
extern unsigned short box_cx[4];
extern char player_desc[18][4];
extern char *player_color[];
extern int player_multiple_models[];
extern int low_res;
extern int PlayerWindowsHidden;
extern struct mbnode *MBObjectParentNode;
extern float unitmat[4][4];
extern char *potionicon_tab[5];
extern struct blitinst *ThermoBlit[2];

extern struct blitinst *lbl_00BCD700[4];
extern struct blitinst *lbl_00BCD780[4][12];
extern struct blitinst *lbl_00BCD860[4][6];
extern struct blitinst *lbl_00BCD8E0[4][7];
extern struct blitinst *lbl_00BCDB40[4][8];
extern struct blitinst *lbl_00BCDBC0[4][4];
extern struct blitinst *lbl_00136A2C[4];
extern struct blitinst *lbl_00136A3C[4];
extern struct blitinst *lbl_00BD4CC0[4];
extern struct mbnode *PlayerRootNode;
extern int It;
extern struct blitinst *lbl_00136A04;   /* the "It" marker: a pointer, so 64-bit builds clear all of it */
extern int lbl_00136A08;
extern int lbl_001369F0[5];
extern int lbl_00BCD840;
extern struct plyr_panelicon tb_info[7];
extern char lbl_00124410[8][4];
extern char lbl_00124430[8][4];

extern char lbl_00124450[];
extern char lbl_00124460[];
extern char lbl_0012446C[];
extern char lbl_00124478[];
extern char lbl_00124480[];
extern char lbl_0012448C[];
extern char lbl_0012449C[];
extern char lbl_001244B0[];
extern char lbl_001244C0[];
extern char lbl_001244C8[];
extern char lbl_001244D0[];
extern char lbl_001244E0[];
extern char lbl_001244E8[];
extern char lbl_001244F0[];
extern char lbl_00124504[];

int sprintf(char *buf, const char *fmt, ...);
void *AllocFile(const char *dir, const char *name);
int MLMReadFile(const char *dir, const char *name, int maxsize, void *dest);
struct TEXDEF;
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err);
struct blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y,
                           int width, int height);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
int MBBlitGetTex(struct blitinst *blit);
void MBBlitSetTex(struct blitinst *blit, int texidx, int texadd);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetFlags(struct blitinst *blit, int mask, int flags);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void init_got_it(void);
int SetupAtreeList(struct atreelist *list, int model, int index);
void InitTexMods(struct atreelist *list, int model);
void DoTexMods(struct atreelist *list);

void reset_players_sub(int num);

#ifdef PLAYER6B_DRAFTS
void reset_players_sub(int num)
{
    int tex;
    int x;
    int i;

    lbl_00BCD860[num][0] = MBNewBlit(0, 0, box_lx[num], 0x130, 0x80, -1);
    lbl_00BCD860[num][1] = MBNewBlit(0, 0, box_lx[num], 0x140, 0x80, -1);
    lbl_00BCD860[num][2] = MBNewBlit(0, 0, box_lx[num], 0x140, 0x80, -1);
    lbl_00BCD860[num][3] = MBNewBlit(0, 0, box_lx[num], 0x158, 0x94, -1);
    lbl_00BCD860[num][4] = MBNewBlit(0, 0, box_lx[num] + 8, 0x148, 0x14, 0x14);
    lbl_00BCD860[num][5] = MBNewBlit(0, 0, box_lx[num], 0x148, 0x14, 0x14);
    for (i = 0; i < 6; i++) {
        MBBlitSetHide(lbl_00BCD860[num][i], 1);
        MBBlitSetZ(lbl_00BCD860[num][i], 64000.0f);
    }
    for (i = 0; i < 12; i++) {
        sprintf(lbl_00136A0C, lbl_00124450, lbl_00124410[i / 3], i % 3 + 1);
        tex = MBOX_FindTexture_Err(lbl_00136A0C, 0, 1);
        lbl_00BCD780[num][i] = MBNewBlit(0, tex, box_lx[num] + i / 3 + i * 8 + 15,
                                         0x132, -1, -1);
        MBBlitSetHide(lbl_00BCD780[num][i], 1);
        MBBlitSetZ(lbl_00BCD780[num][i], 64000.0f);
    }
    for (i = 0; i < 8; i++) {
        sprintf(lbl_00136A0C, lbl_00124460, lbl_00124430[i]);
        tex = MBOX_FindTexture_Err(lbl_00136A0C, 0, 1);
        lbl_00BCDB40[num][i] = MBNewBlit(0, tex, box_lx[num] + i * 12 + 12, 300,
                                         -1, -1);
        MBBlitSetHide(lbl_00BCDB40[num][i], 1);
        MBBlitSetZ(lbl_00BCDB40[num][i], 64000.0f);
    }
    for (i = 0; i < 4; i++) {
        lbl_00BCDBC0[num][i] = MBNewBlit(0, 0, box_lx[num] + 26, i * 3 + 0x142,
                                         -1, -1);
        MBBlitSetHide(lbl_00BCDBC0[num][i], 1);
        MBBlitSetZ(lbl_00BCDBC0[num][i], 64000.0f);
    }
    for (i = 0; i < 7; i++) {
        lbl_00BCD8E0[num][i] = MBOX_NewBlit(tb_info[i].name,
                                            tb_info[i].x + num * 128,
                                            tb_info[i].y);
        tb_info[i].tex = MBBlitGetTex(lbl_00BCD8E0[num][i]);
        MBBlitSetHide(lbl_00BCD8E0[num][i], 1);
        MBBlitSetZ(lbl_00BCD8E0[num][i], (float)tb_info[i].z);
    }
    x = box_cx[num] - 64;
    mini_inventory_states[num].state = 0;
    mini_inventory_states[num].selection = -1;
    players[num].power_bar_mode = 0;
    mini_inventory_states[num].transition_counter = -1;
    mini_inventory_states[num].center_x[0] = x + 12;
    mini_inventory_states[num].center_y[0] = 0x14F;
    mini_inventory_states[num].center_x[1] = x;
    mini_inventory_states[num].center_y[1] = 0x143;
    mini_inventory_states[num].depth_z[0] = 0xF9F1;
    mini_inventory_states[num].depth_z[1] = 0xF9F2;
    mini_inventory_states[num].label_string = 0;
    lbl_00BCD700[num] = MBNewBlit(0, 0, box_cx[num] - 14, -0x143, -1, -1);
    tex = MBOX_FindTexture_Err(lbl_0012446C, 0, 1);
    MBBlitSetTex(lbl_00BCD700[num], tex, 0);
    MBBlitSetHide(lbl_00BCD700[num], 1);
    MBBlitSetZ(lbl_00BCD700[num], 64000.0f);
    if (low_res)
        MBBlitSetFlags(lbl_00BCD700[num], -1, 0x100);
    players[num].is_it = 0;
    lbl_00136A2C[num] = MBNewBlit(0, 0, box_lx[num] + 8, 0x154, 0x10, 0x10);
    tex = MBOX_FindTexture_Err(lbl_00124478, 0, 1);
    MBBlitSetTex(lbl_00136A2C[num], tex, 0);
    MBBlitSetHide(lbl_00136A2C[num], 1);
    MBBlitSetZ(lbl_00136A2C[num], 64000.0f);
    lbl_00136A3C[num] = MBNewBlit(0, 0, box_lx[num] + 0x68, 0x152, 0x10, 0x10);
    MBBlitSetHide(lbl_00136A3C[num], 1);
    MBBlitSetZ(lbl_00136A3C[num], 64000.0f);
    players[num].objgrp.node = 0;
    players[num].index = num;
}
#endif

void reset_players(void)
{
    int i;

    It = -1;
    lbl_00136A04 = 0;
    for (i = 0; i < 4; i++)
        reset_players_sub(i);
    for (i = 0; i < 4; i++)
        lbl_00BD4CC0[i] = 0;
    for (i = 0; i < 2; i++)
        ThermoBlit[i] = 0;
    PlayerRootNode = MBNewNode(MBObjectParentNode, unitmat, 1);
    init_got_it();
    lbl_00BCD840 = 0;
    PlayerWindowsHidden = 0;
    lbl_00136A08 = MBOX_FindTexture(lbl_00124480, 0);
    for (i = 0; i < 5; i++)
        lbl_001369F0[i] = MBOX_FindTexture(potionicon_tab[i], 0);
}

void SetupPlayerTexMods(int i)
{
    if (lbl_00BCDA00[i].type >= 0) {
        InitTexMods(lbl_00BCDA00[i].animmem, lbl_00BCDA00[i].model);
        InitTexMods(lbl_00BCDA00[i].anim2mem, lbl_00BCDA00[i].model);
        InitTexMods(lbl_00BCDA00[i].anim3mem, lbl_00BCDA00[i].model2);
    }
}

void DoPlayerTexMods(int i)
{
    if (lbl_00BCDA00[i].type >= 0) {
        DoTexMods(lbl_00BCDA00[i].animmem);
        DoTexMods(lbl_00BCDA00[i].anim2mem);
        DoTexMods(lbl_00BCDA00[i].anim3mem);
    }
}

int load_player_model_sub(int num, struct player *pp, int color, char *hidden,
                          struct playermodelinfo *pinfo)
{
    int type;
    int basetype;
    int level;
    int model;

    color = players[num].plyr_color;
    type = pp->alttype;
    level = pp->lv / 10;
    basetype = type;
    if (type >= 8)
        basetype = type - 8;
    if (hidden)
        sprintf(lbl_00136A0C, lbl_0012448C, player_desc[type], hidden);
    else if (player_multiple_models[type])
        sprintf(lbl_00136A0C, lbl_0012449C, player_desc[type], player_color[color],
                level);
    else
        sprintf(lbl_00136A0C, lbl_001244B0, player_desc[type], player_color[color]);
    model = MBOX_LoadModelFixed(lbl_00136A0C, pinfo->geosize, 0, 0, pinfo->model);
    if (pinfo->anim2size > 0)
        MLMReadFile(lbl_00136A0C, lbl_001244C0, pinfo->anim2size, pinfo->anim2mem);
    else
        pinfo->anim2mem = AllocFile(lbl_00136A0C, lbl_001244C8);
    pinfo->atree2 = SetupAtreeList(pinfo->anim2mem, model, pinfo->atree2);
    pinfo->model = model;
    pinfo->type = type;
    pinfo->color = color;
    pinfo->level = level;
    pinfo->hidden = hidden;
    sprintf(lbl_00136A0C, lbl_001244D0, player_desc[basetype]);
    if (pinfo->animsize > 0)
        MLMReadFile(lbl_00136A0C, lbl_001244E0, pinfo->animsize, pinfo->animmem);
    else
        pinfo->animmem = AllocFile(lbl_00136A0C, lbl_001244E8);
    pinfo->atree = SetupAtreeList(pinfo->animmem, model, pinfo->atree);
    return model;
}

int load_player_model(int num, struct player *pp, int color, char *hidden)
{
    int model;
    int model2;
    int basetype;

    color = players[num].plyr_color;
    model = load_player_model_sub(num, pp, color, hidden, &lbl_00BCDA00[num]);
    basetype = pp->alttype;
    if (basetype >= 8)
        basetype -= 8;
    if (color < 0 || color >= 4)
        color = num;
    sprintf(lbl_00136A0C, lbl_001244F0, player_desc[basetype], player_color[color]);
    model2 = MBOX_LoadModelFixed(lbl_00136A0C, lbl_00BCDA00[num].geo2size, 0, 0,
                                 lbl_00BCDA00[num].model2);
    lbl_00BCDA00[num].model2 = model2;
    MLMReadFile(lbl_00136A0C, lbl_00124504, lbl_00BCDA00[num].anim3size,
                lbl_00BCDA00[num].anim3mem);
    lbl_00BCDA00[num].atree3 = SetupAtreeList(lbl_00BCDA00[num].anim3mem, model2,
                                              lbl_00BCDA00[num].atree3);
    InitTexMods(lbl_00BCDA00[num].animmem, lbl_00BCDA00[num].model);
    InitTexMods(lbl_00BCDA00[num].anim2mem, lbl_00BCDA00[num].model);
    InitTexMods(lbl_00BCDA00[num].anim3mem, lbl_00BCDA00[num].model2);
    return model;
}
