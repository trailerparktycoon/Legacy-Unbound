/* code\game\items.c: what the game-go lane's items.c units share. */
#ifndef GAME_ITEMS_H
#define GAME_ITEMS_H

#include "shared/item.h"

/* struct iteminfo's PDB union is not mapped in shared/item.h yet; the info
 * table rows are 0x50 bytes, with these fields where items.c reads them. */
/* A world file holds the rows in this layout; on 64-bit builds, where header
 * is 8 bytes, WorldInfo.iteminfo is a host copy (world.1b.c). */
struct atreeheader;

struct iteminfo_row {
    int type;                                /* 0x00 */
    int subtype;                             /* 0x04 */
    short visible;                           /* 0x08; 0: never the closest item */
    unsigned char flags;                     /* 0x0A; bit 0: not placed */
    unsigned char pad0B;
    float rad;                               /* 0x0C */
    float height;                            /* 0x10 */
    float xdim;                              /* 0x14 */
    float zdim;                              /* 0x18 */
    float coloffset[3];                      /* 0x1C */
    char desc[0x10];                         /* 0x28 */
    unsigned int mbflags;                    /* 0x38 */
    int magic;                               /* 0x3C; a magic potion's damage type */
    short value;                             /* 0x40; a powerup's strength */
    char armor;                              /* 0x42 */
    unsigned char pad43;
    short health;                            /* 0x44 */
    short activetype;                        /* 0x46 */
    short activeoff;                         /* 0x48 */
    short activeon;                          /* 0x4A */
    struct atreeheader *header;              /* 0x4C */
}; /* 0x50 */

#define ITEMINFO(ip) ((struct iteminfo_row *)(ip)->info)

/* The same row past its type: the PDB's iteminfo.info union. */
struct iteminfodata {
    int subtype;                             /* 0x00 */
    short visible;                           /* 0x04 */
    unsigned char flags;                     /* 0x06 */
    unsigned char pad07;
    float rad;                               /* 0x08 */
    unsigned char pad0C[0x18];
    char desc[0x10];                         /* 0x24 */
    unsigned int mbflags;                    /* 0x34 */
    int magic;                               /* 0x38 */
    short value;                             /* 0x3C */
    char armor;                              /* 0x3E */
    unsigned char pad3F;
    short health;                            /* 0x40 */
    unsigned char pad42[6];
    struct atreeheader *header;              /* 0x48 */
}; /* 0x4C */

#define ITEMDATA(ip) ((struct iteminfodata *)&(ip)->info->info)

/* Fields of struct item's data union (0xDC) items.c uses by offset. The
 * pointer fields go through their named members (shared/item.h). */
#define ITEM_DATA_PTR(ip) ((ip)->data.trigger.target)               /* 0xDC; type 5, and 12 (shared/item.h checks) */
#define ITEM_ROT_TARGET(ip) ((ip)->data.rot.target)                 /* 0xDC; type 12 */
#define ITEM_DATA_KIND(ip) (((short *)&(ip)->data)[0])              /* 0xDC */
#define SAFEROCK_HITS(ip) (((short *)&(ip)->data)[1])               /* 0xDE */
#define ITEM_DATA_FLAGS(ip) (((unsigned short *)&(ip)->data)[2])    /* 0xE0 */
#define ITEM_DATA_LINK(ip) ((ip)->data.powerup.container)           /* 0xE8; type 1 */
#define ITEM_DATA_CONTENTS(ip) ((ip)->data.container.contents)      /* 0xE8; type 2 */
#define GEN_LEVEL(ip) (((char *)&(ip)->data)[6])                     /* 0xE2 */
#define ENEMY_ITEM_FLAGS(ip) ((ip)->data.raw[2])                    /* 0xE4 */
#define ITEM_DATA_AMT(ip) ((ip)->data.raw[1])                       /* 0xE0 */
#define ITEM_DATA_SHORT2(ip) (((short *)&(ip)->data)[2])            /* 0xE0 */
#define ITEM_DATA_SHORT8(ip) (((short *)&(ip)->data)[8])            /* 0xEC */
#define ITEM_DATA_BYTE3(ip) (((char *)&(ip)->data)[3])               /* 0xDF */
#define ITEM_DATA_BYTE7(ip) (((char *)&(ip)->data)[7])               /* 0xE3 */
#define ITEM_DATA_NEXT(ip) ((ip)->data.trigger.next)                /* 0xE4; type 5 */

/* PDB LOOKOUT, MILESTONE and locator. */
struct LOOKOUT {
    struct OBJGRP objgrp;                    /* 0x00 */
    short next;                              /* 0x68 */
    short param;                             /* 0x6A */
}; /* 0x6C */

struct MILESTONE {
    struct OBJGRP objgrp;                    /* 0x00 */
}; /* 0x68 */

struct locator {
    unsigned char type;                      /* 0x00 */
    unsigned char delay;                     /* 0x01 */
    short next;                              /* 0x02 */
    float pos[3];                            /* 0x04 */
    float pyr[3];                            /* 0x10 */
}; /* 0x1C */

#endif