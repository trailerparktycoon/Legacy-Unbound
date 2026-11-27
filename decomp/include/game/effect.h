/* code\game\sfx.c: struct effect, an Effects[] slot, as shell3D.pdb has it
 * (0xF0 bytes on the Xbox). Units that name only a few fields include this
 * instead of keeping padded copies, so a 64-bit build lays the slot out
 * the same way everywhere (the atree and the pointers grow there). */
#ifndef GAME_EFFECT_H
#define GAME_EFFECT_H

#include "shared/objgrp.h"

struct mbnode;
struct polyinst;
struct item;

struct effect {
    float lightcolor[4];                     /* 0x00 */
    float lightrad;                          /* 0x10 */
    struct mbnode *node;                     /* 0x14 */
    struct atree atree;                      /* 0x18 */
    int type;                                /* 0x60 enum fx_type */
    int flags;                               /* 0x64 */
    float endtime;                           /* 0x68 */
    float maxtime;                           /* 0x6C */
    float minendtime;                        /* 0x70 */
    float morphtime;                         /* 0x74 */
    float webtime;                           /* 0x78 */
    float damagedelay;                       /* 0x7C */
    float vel[3];                            /* 0x80 */
    float pyrvel[3];                         /* 0x8C */
    float colrad;                            /* 0x98 */
    float mindp;                             /* 0x9C */
    float weight;                            /* 0xA0 */
    float dragx;                             /* 0xA4 */
    float dragz;                             /* 0xA8 */
    float damage;                            /* 0xAC */
    float hitscale;                          /* 0xB0 */
    int damagetype;                          /* 0xB4 enum DMG_TYPE */
    float damageradius;                      /* 0xB8 */
    short owner;                             /* 0xBC */
    short fxhit;                             /* 0xBE */
    short fxmorph;                           /* 0xC0 */
    short fxmorph2;                          /* 0xC2 */
    short hitcount;                          /* 0xC4 */
    short debugcount;                        /* 0xC6 */
    float fxfade;                            /* 0xC8 */
    int hit_audio;                           /* 0xCC */
    int wall_sound;                          /* 0xD0 */
    struct polyinst *streak;                 /* 0xD4 */
    float streakfwdmul;                      /* 0xD8 */
    float streakscale;                       /* 0xDC */
    struct mbnode *dmgdebug;                 /* 0xE0 */
    struct mbnode *targetnode;               /* 0xE4 */
    short childfx;                           /* 0xE8 */
    short id;                                /* 0xEA */
    struct item *additem;                    /* 0xEC */
}; /* 0xF0 */
#if !defined(__LP64__) && !defined(_WIN64)
typedef char effect_size_check[sizeof(struct effect) == 0xF0 ? 1 : -1];
#endif

#endif
