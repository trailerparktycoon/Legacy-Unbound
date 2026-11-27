/* code\game\items.c, twelfth part: 0x510D0-0x511B0 (use_key,
 * player_collis_exit and player_collis_trans). */
/* shared/player.h carries its own copies of OBJGRP and atree. */
#include "shared/player.h"
#define SHARED_OBJGRP_H
#include "game/items.h"
#include "shared/world.h"
#include "shared/mb_node.h"
#include "shared/gamedefs.h"

#define printf ((void (*)())AudioEndGame)

/* Fields of an exit's or a transporter's data (struct item 0xDC). */
#define EXIT_WAVE(ip) (((short *)&(ip)->data)[0])                   /* 0xDC */
#define TRANS_LINK(ip) ((ip)->data.trans.dest)          /* 0xE4 */

extern int skip_wave;
extern int game_mode;

/* Communal globals, by address (the .bss past the file statics is
 * reordered against the PDB). */
/* Options.unlimited (0xBD4D24), read as its low byte. Bit 0: keys not needed. */
#define lbl_00BD4D24 (*(unsigned char *)&Options.unlimited)
extern int lbl_00136240;                 /* all exits open */
extern char lbl_0011EA98[];              /* the hidden exit's object */
extern char lbl_0011EAA4[];              /* exit object name format */
extern char lbl_0011EAB8[];              /* exit object not found */

void AudioEndGame(void);
void NewHelp(int num, int pnum, float *pos);
int PlayerWaves(struct player *pp, int wld);
int WorldOpen(int wld);
int PlayerHasRune(int pidx, int runeidx);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void AtreeDelete(struct atree *atree);
void MBRemoveNode(struct mbnode *node, int delchildren);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent,
                              unsigned int flags);
int sprintf(char *buf, const char *fmt, ...);
struct worldobj *FindWorldObject(char *desc);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);

int use_key(struct player *pp)
{
    if (pp->keys > 0) {
        pp->keys--;
        return -1;
    }
    return (lbl_00BD4D24 & 1) ? -1 : 0;
}

int player_collis_exit(struct player *p_ptr)
{
    int ret = 0;
    struct item *ip;

    if (skip_wave)
        ret = -1;
    ip = p_ptr->colexit;
    if (ip && ip->info->type == 9 && ip->info->info.raw[0] != 0x32)
        ret = EXIT_WAVE(ip);
    if ((game_mode & 0x8000) && ret)
        NewHelp(0x61, p_ptr->index, p_ptr->objgrp.attn_pos);
    return ret;
}

struct item *player_collis_trans(struct player *p_ptr)
{
    struct item *link = 0;

    if (p_ptr->colexit && p_ptr->colexit->info->type == 11) {
        link = TRANS_LINK(p_ptr->colexit);
        if (link->active == -1 || link->minoff || !(link->active & 0x4000))
            link = 0;
    }
    return link;
}
