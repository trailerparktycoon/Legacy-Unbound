/* code\game\psfx.c: a player's effect and sound slots. */
#ifndef GAME_PSFX_H
#define GAME_PSFX_H

#include "shared/gdl_int.h"

/* struct plyr_sfx, one player effect slot (layout from the PDB). */
struct plyr_sfx {
    int flags;                  /* 0x00 */
    int nextfxidx;              /* 0x04 */
    int sfxidx;                 /* 0x08 */
    int sndidx;                 /* 0x0C */
    char fxdesc[0x10];          /* 0x10 */
    char snddesc[0x10];         /* 0x20 */
    short zmod;                 /* 0x30 */
    short alphamod;             /* 0x32 */
    float offset[3];            /* 0x34 */
    float maxlen;               /* 0x40 */
    float radius;               /* 0x44 */
    float scale;                /* 0x48 */
    unsigned int color;         /* 0x4C */
}; /* 0x50 */

struct plyr_damage;

/* struct plyr_data, the head of a class's data file (layout from the
 * PDB; the turbo and combo fields and stat ranges after initflag are not
 * used here). */
struct plyr_data {
    short numsfx;               /* 0x00 */
    short numdamage;            /* 0x02 */
    GDL_FILEPTR(struct plyr_sfx) sfx;       /* 0x04 */
    GDL_FILEPTR(struct plyr_damage) damage; /* 0x08 */
    short turbo[10];            /* 0x0C */
    short combohit;             /* 0x20 */
    short victory;              /* 0x22 */
    int initflag;               /* 0x24 */
}; /* 0x28 of 0x48 */

/* A class's data file is a WAD, copied whole for each player that uses it
 * (LoadPlyrData), and its plyr_data record's sfx and damage slots point at
 * the WAD's other two tables. On 64-bit builds they hold those tables'
 * offsets from the record, which the accessors add back; the record keeps
 * the file's layout either way. */
typedef char plyr_data_size_check[sizeof(struct plyr_data) == 0x28 ? 1 : -1];
#define PLYRDATA_SFX(d) GDL_FILEPTR_AT0(struct plyr_sfx, d, (d)->sfx)
#define PLYRDATA_DAMAGE(d) GDL_FILEPTR_AT0(struct plyr_damage, d, (d)->damage)

void PlayerSfxClearData(struct plyr_sfx *sfx, int num);

/* An effect that spawns particles (flags & 0xF000000) keeps its parent
 * node in sndidx, -1 for none. The 32-bit builds store the pointer, as
 * the original does; it doesn't fit elsewhere, so there sndidx is a
 * handle that psfx.c's table turns back into the node. */
struct mbnode;
#if GDL_PTR32
#define PSFX_NODE_TO_SND(node) ((int)(node))
#define PSFX_SND_TO_NODE(snd) ((struct mbnode *)(snd))
#else
int psfx_node_handle(struct mbnode *node);
struct mbnode *psfx_handle_node(int snd);
#define PSFX_NODE_TO_SND(node) psfx_node_handle(node)
#define PSFX_SND_TO_NODE(snd) psfx_handle_node(snd)
#endif

#endif
