/* code\game\sfx.c: the Effects[] slots. */
#ifndef GAME_SFX_H
#define GAME_SFX_H

#include "shared/objgrp.h"

struct fxnode;
struct item;

/* Effects[] entry, 0xF0 bytes (partial layout). The fields game/effect.h
 * (the PDB's layout) has as pointers or as the atree are those types here
 * too, so a 64-bit build places every field where effect.h does. */
struct effect {
    float vec[3];               /* 0x00 */
    char pad0c[4];
    float light;                /* 0x10 */
    struct fxnode *node;        /* 0x14 */
    struct atree atree;         /* 0x18 */
    int type;                   /* 0x60 */
    unsigned int flags;         /* 0x64 */
    char pad68[0x0c];
    float morph;                /* 0x74: the PDB's morphtime */
    char pad78[4];
    float dmgpos;               /* 0x7c: damagedelay */
    float dir[3];               /* 0x80 */
    float vel[3];               /* 0x8c */
    float speed;                /* 0x98 */
    float size;                 /* 0x9c */
    float target;               /* 0xa0: weight */
    char padA4[8];
    float damage;               /* 0xac */
    char padB0[4];
    unsigned int dmgflags;      /* 0xb4 */
    float dmgval;               /* 0xb8: damageradius */
    short owner;                /* 0xbc */
    short hit;                  /* 0xbe */
    short morphA;               /* 0xc0 */
    short morphB;               /* 0xc2 */
    char padC4[8];
    int hitA;                   /* 0xcc */
    int hitB;                   /* 0xd0 */
    void *poly;                 /* 0xd4 */
    float streak;               /* 0xd8: streakfwdmul */
    float streakval;            /* 0xdc */
    struct fxnode *dmgnode;     /* 0xe0 */
    union {
        int hittarget;          /* 0xe4: the PDB's targetnode */
        struct fxnode *targetnode;
    };
    char padE8[4];
    struct item *additem;       /* 0xec */
};
#if !defined(__LP64__) && !defined(_WIN64)
typedef char sfx_effect_size_check[sizeof(struct effect) == 0xF0 ? 1 : -1];
#endif

extern struct effect Effects[];

#endif
