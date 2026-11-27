/* struct OBJGRP and struct atree: the transform group and animation tree
 * every game object embeds, plus struct ACTIONANIM and struct skinfx that
 * player and enemy both hold (layouts from the PDB). Each type is defined
 * here only, so any set of the shared headers compiles together. Add-only. */
#ifndef SHARED_OBJGRP_H
#define SHARED_OBJGRP_H

#include "game/anim.h"

struct mbnode;
struct anode;
struct anodeinfo;

struct OBJGRP {
    float worldmat[4][4];            /* 0x00; row 3 is the position */
    float attn_pos[4];               /* 0x40 */
    float coll_pos[4];               /* 0x50 */
    struct mbnode *node;             /* 0x60 */
    int flags;                       /* 0x64 */
}; /* 0x68 */

struct atree {
    struct anode *root;              /* 0x00 */
    struct animinfo animinfo;        /* 0x04 */
    int nanodes;                     /* 0x3C */
    struct anode *firstanode;        /* 0x40 */
    struct anodeinfo *anodeinfo;     /* 0x44 */
}; /* 0x48 */

struct ACTIONANIM {
    int animidx;                     /* 0x00 */
    int nframes;                     /* 0x04 */
}; /* 0x08 */

struct skinfx {
    float nframes;                   /* 0x00 */
    float frame;                     /* 0x04 */
    float rate;                      /* 0x08 */
    int texidx;                      /* 0x0C */
    int repeat;                      /* 0x10 */
    float ambientadd;                /* 0x14 */
}; /* 0x18 */

#endif
