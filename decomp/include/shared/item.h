/* struct item (world item instances) and the Items table (layouts from the
 * PDB). Add-only. */
#ifndef SHARED_ITEM_H
#define SHARED_ITEM_H

#include "shared/objgrp.h"
#include "shared/gdl_int.h"

struct iteminfo {
    int type;                        /* 0x00; enum item_type */
    union {
        int raw[2];                  /* PDB union not mapped yet */
    } info;                          /* 0x04 */
}; /* 0x0C */

struct worldobj;
struct item;

/* The members of struct item's data union (PDB), one for each item type
 * that keeps state there. On 32-bit builds they are the PDB layouts. Items
 * are host-only (SetItem fills them from the world's iteminst records), so
 * on 64-bit builds each pointer becomes a real pointer field after the
 * Xbox's 0x14 bytes, and its Xbox slot is a 4-byte hole: every other field
 * keeps its Xbox offset, which the by-offset accessors (game/items.h and
 * items_all.h) rely on. Read and write pointers through the named fields
 * only, never through raw[] or an offset. */
#if GDL_PTR32
#define GDL_ITEM_PTR(type, name) type *name
#else
#define GDL_ITEM_PTR(type, name) unsigned int name##_slot
#endif

struct containerdata {                       /* type 2 */
    short index;                             /* 0x00 */
    short timer;                             /* 0x02 */
    float yaw;                               /* 0x04 */
    GDL_ITEM_PTR(struct mbnode, attatch);    /* 0x08 */
    GDL_ITEM_PTR(struct item, contents);     /* 0x0C */
    short value;                             /* 0x10 */
    short temp;                              /* 0x12 */
#if !GDL_PTR32
    struct mbnode *attatch;
    struct item *contents;
#endif
}; /* 0x14 */

struct triggerdata {                         /* type 5 */
    GDL_ITEM_PTR(struct worldobj, target);   /* 0x00 */
    short flags;                             /* 0x04 */
    char id;                                 /* 0x06 */
    char nextid;                             /* 0x07 */
    GDL_ITEM_PTR(struct item, next);         /* 0x08 */
    float rad;                               /* 0x0C */
    short idletime;                          /* 0x10 */
    short camid;                             /* 0x12 */
#if !GDL_PTR32
    struct worldobj *target;
    struct item *next;
#endif
}; /* 0x14 */

struct enemydata {                           /* type 4 */
    short etype;                             /* 0x00 */
    char strength;                           /* 0x02 */
    char ai;                                 /* 0x03 */
    float ang;                               /* 0x04 */
    unsigned int flags;                      /* 0x08 */
    float rad;                               /* 0x0C */
    short interval;                          /* 0x10 */
    short pickup;                            /* 0x12 */
}; /* 0x14 */

struct gendata {                             /* type 3 */
    short etype;                             /* 0x00 */
    char numenemies;                         /* 0x02 */
    char maxenemies;                         /* 0x03 */
    char num_generated;                      /* 0x04 */
    char tail;                               /* 0x05 */
    char strength;                           /* 0x06 */
    char ai;                                 /* 0x07 */
    short counter;                           /* 0x08 */
    unsigned char flags;                     /* 0x0A */
    unsigned char interval;                  /* 0x0B */
    float genratio;                          /* 0x0C */
    float ang;                               /* 0x10 */
}; /* 0x14 */

struct exitdata {                            /* type 9 */
    short wave;                              /* 0x00 */
    int onexit;                              /* 0x04 */
}; /* 0x08 */

struct transdata {                           /* type 11 */
    int id;                                  /* 0x00 */
    int destid;                              /* 0x04 */
    GDL_ITEM_PTR(struct item, dest);         /* 0x08 */
#if !GDL_PTR32
    struct item *dest;
#endif
}; /* 0x0C */

struct rotdata {                             /* type 12 */
    GDL_ITEM_PTR(struct worldobj, target);   /* 0x00 */
    float speed;                             /* 0x04 */
    float delta;                             /* 0x08 */
    float curang;                            /* 0x0C */
#if !GDL_PTR32
    unsigned int pad10[2];                   /* target where a trigger's is */
    struct worldobj *target;
#endif
}; /* 0x10 */

struct sounddata {                           /* type 13 */
    float radius;                            /* 0x00 */
    int sound;                               /* 0x04 */
    GDL_ITEM_PTR(struct mbnode, parent);     /* 0x08 */
    short musicarea;                         /* 0x0C */
    short active;                            /* 0x0E */
    short fade;                              /* 0x10 */
    short flags;                             /* 0x12 */
#if !GDL_PTR32
    struct mbnode *parent;
#endif
}; /* 0x14 */

struct obsticledata {                        /* type 10 */
    short subtype;                           /* 0x00 */
    short strength;                          /* 0x02 */
    short flash;                             /* 0x04 */
    short timer;                             /* 0x06 */
    float vel[3];                            /* 0x08 */
}; /* 0x14 */

struct trapdata {                            /* type 8 */
    float damage;                            /* 0x00 */
    short interval;                          /* 0x04 */
}; /* 0x08 */

struct powerupdata {                         /* type 1 */
    unsigned int properties;                 /* 0x00 */
    int value;                               /* 0x04 */
    float duration;                          /* 0x08 */
    GDL_ITEM_PTR(struct item, container);    /* 0x0C */
    short nograb;                            /* 0x10 */
    short dummy;                             /* 0x12 */
#if !GDL_PTR32
    struct item *container;
#endif
}; /* 0x14 */

struct item {
    struct iteminfo *info;                   /* 0x00 */
    struct OBJGRP objgrp;                    /* 0x04 */
    struct atree atree;                      /* 0x6C */
    float coll_offset[3];                    /* 0xB4 */
    short ctriidx;                           /* 0xC0 */
    short nctris;                            /* 0xC2 */
    short active;                            /* 0xC4 */
    short activetime;                        /* 0xC6 */
    char action;                             /* 0xC8 */
    char paction;                            /* 0xC9 */
    char daction;                            /* 0xCA */
    char opener;                             /* 0xCB */
    char minplayers;                         /* 0xCC */
    char minoff;                             /* 0xCD */
    unsigned char playermask;                /* 0xCE */
    signed char armor;                       /* 0xCF */
    short health;                            /* 0xD0 */
    short gridnext;                          /* 0xD2 */
    float visrad;                            /* 0xD4 */
    float fxhittime;                         /* 0xD8 */
    union {
        int raw[5];                  /* by offset: scalar fields only */
        struct containerdata container;
        struct triggerdata trigger;
        struct enemydata enemy;
        struct gendata gen;
        struct exitdata exit;
        struct transdata trans;
        struct rotdata rot;
        struct sounddata sound;
        struct obsticledata obsticle;
        struct trapdata trap;
        struct powerupdata powerup;
    } data;                          /* 0xDC */
}; /* 0xF0 */

#if !GDL_PTR32
#include <stddef.h>
/* print_item_info reads triggers' and rotators' targets as one field. */
typedef char item_target_check[offsetof(struct triggerdata, target) ==
                               offsetof(struct rotdata, target) ? 1 : -1];
#endif
#if GDL_PTR32
typedef char item_data_size_check[sizeof(((struct item *)0)->data) == 0x14 ? 1 : -1];
typedef char item_size_check[sizeof(struct item) == 0xF0 ? 1 : -1];
#endif

extern struct item *Items;           /* PDB 0xC44C58 */
extern int NumItems;

#endif
