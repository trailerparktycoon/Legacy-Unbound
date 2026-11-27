/* code\game\player.c: declarations only player.c's units need (types from
 * shell3D.pdb). */
#ifndef GAME_PLAYER_H
#define GAME_PLAYER_H

#include "shared/player.h"
#include "shared/playercontrol.h"

struct blitinst;
struct atreelist;

/* one player's models: the character and its second model (weapon or
 * shield), with their animation lists and the sizes reserved for them */
struct playermodelinfo {
    int type;                                    /* 0x00 alttype loaded */
    int color;                                   /* 0x04 */
    int level;                                   /* 0x08 */
    char *hidden;                                /* 0x0C */
    int model;                                   /* 0x10 */
    int atree;                                   /* 0x14 */
    int geosize;                                 /* 0x18 */
    int animsize;                                /* 0x1C */
    int texsize;                                 /* 0x20 */
    struct atreelist *animmem;                   /* 0x24 */
    int anim2size;                               /* 0x28 */
    int atree2;                                  /* 0x2C */
    struct atreelist *anim2mem;                  /* 0x30 */
    int model2;                                  /* 0x34 */
    int atree3;                                  /* 0x38 */
    int geo2size;                                /* 0x3C */
    int anim3size;                               /* 0x40 */
    int tex2size;                                /* 0x44 */
    struct atreelist *anim3mem;                  /* 0x48 */
}; /* 0x4C */

struct _mini_inv_state {
    int selection;                               /* 0x0 */
    int state;                                   /* 0x4 */
    int transition_counter;                      /* 0x8 */
    int center_x[2];                             /* 0xC */
    int center_y[2];                             /* 0x14 */
    int depth_z[2];                              /* 0x1C */
    char *label_string;                          /* 0x24 */
};

typedef struct GOT_IT {
    int mode;                                    /* 0x0 */
    int who;                                     /* 0x4 */
    int what;                                    /* 0x8 enum item_subtype */
    int value;                                   /* 0xC */
    int timer;                                   /* 0x10 */
    struct blitinst *bkpic;                      /* 0x14 */
    struct blitinst *pic;                        /* 0x18 */
} GOT_IT;

struct mini_inv_item {
    int type;                                    /* 0x0 */
    int specialflags;                            /* 0x4 */
    char *name;                                  /* 0x8 */
};

extern struct mini_inv_item mini_inv_items[];
extern int mini_inv_item_count;
extern int mini_inv_model;
extern struct _mini_inv_state mini_inventory_states[4];
extern GOT_IT got_it[24];
extern struct playermodelinfo lbl_00BCDA00[4];  /* the player models */

extern int game_mode;
extern int paused;
extern int vb_elapsed;

int MBOX_LoadModelFixed(char *name, int a, int b, int c, int d);
void ShopLoadData(void);
#include "game/fontmsg.h"
void DrawGlowText(int x, int y, float scale, char *str);
void AudioCursorV(void);
void AudioCursorH(void);
void AudioCursorSelect(void);
void UpdateObjOffsets(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void UpdateObjWorldMat(struct OBJGRP *obj);
struct blitinst *MBRemoveBlit(struct blitinst *blit);

int mini_inventory_find_next_selectable_item(int plyr);
int mini_inventory_find_previous_selectable_item(int plyr);
void mini_inventory_set_selection_info(int plyr, int selected_item);
void mini_inventory_draw_label(int plyr);

#endif
