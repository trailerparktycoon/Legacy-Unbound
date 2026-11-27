/* code\game\gauntworld.c: world and level data. Types from shell3D.pdb. */
#ifndef SHARED_GAUNTWORLD_H
#define SHARED_GAUNTWORLD_H

#include "shared/gdl_int.h"

struct camera_data;
struct audio_data;
struct map_data;
struct bosscam_data;

struct fog_data {
    unsigned char type;                      /* 0x0 */
    unsigned char color[3];                  /* 0x1 */
    float intensity;                         /* 0x4 */
    float density;                           /* 0x8 */
    float min;                               /* 0xC */
    float max;                               /* 0x10 */
    float nearw;                             /* 0x14 */
    float farw;                              /* 0x18 */
};
struct level_data {
    int flags;                               /* 0x0 */
    short enabled;                           /* 0x4 */
    short setup;                             /* 0x6 */
    char name[4];                            /* 0x8 */
    short wavetime;                          /* 0xC */
    short dummy;                             /* 0xE */
    char prep[4];                            /* 0x10 */
    char title[16];                          /* 0x14 */
    char audbank[16];                        /* 0x24 */
    char movie[16];                          /* 0x34 */
    int bosstype;                            /* 0x44 */
    int earlyenemies;                        /* 0x48 */
    short enemytype[6];                      /* 0x4C */
    short camidx;                            /* 0x58 */
    short audidx;                            /* 0x5A */
    short mapidx;                            /* 0x5C */
    struct camera_data *camera;              /* 0x60 */
    struct audio_data *audio;                /* 0x64 */
    struct map_data *mapdata;                /* 0x68 */
    struct bosscam_data *bosscam;            /* 0x6C */
    struct fog_data fog;                     /* 0x70 */
    short bosscamidx;                        /* 0x8C */
    short maxenemies;                        /* 0x8E */
    short rune;                              /* 0x90 */
    short legend;                            /* 0x92 */
    float musicvol;                          /* 0x94 */
    float soundvol;                          /* 0x98 */
    float plevel;                            /* 0x9C */
    float xpmul;                             /* 0xA0 */
    float damagemul;                         /* 0xA4 */
    float difficulty;                        /* 0xA8 */
    float ene_health;                        /* 0xAC */
    float ene_speed;                         /* 0xB0 */
    float ene_visrad;                        /* 0xB4 */
    float ene_attack;                        /* 0xB8 */
    float ene_damage;                        /* 0xBC */
    float ene_mrate;                         /* 0xC0 */
    float ene_mspeed;                        /* 0xC4 */
    float ene_macc;                          /* 0xC8 */
    float gen_health;                        /* 0xCC */
    float gen_rate;                          /* 0xD0 */
    float gen_max;                           /* 0xD4 */
    float trap_rate;                         /* 0xD8 */
    float trap_damage;                       /* 0xDC */
    int shop_maxgold;                        /* 0xE0 */
    int shop_maxkills;                       /* 0xE4 */
    int shop_maxexp;                         /* 0xE8 */
    float ambient;                           /* 0xEC */
    float lightdir[3];                       /* 0xF0 */
    float lightcolor_fp[3];                  /* 0xFC */
    float lightinten;                        /* 0x108 */
};

/* A world data file (a WAD) holds level_data and world_data records in
 * these layouts, with 4-byte pointer slots the game fills (0x10C and 0x38
 * bytes). On 64-bit builds LoadWorldData (gauntworld.3.c) gives world_data
 * and its levels host copies; the other tables have no pointers and stay
 * in the file. */
#define LEVEL_DATA_DISC 0x10C
#define WORLD_DATA_DISC 0x38
typedef char level_data_size_check[(!GDL_PTR32 || sizeof(struct level_data) == LEVEL_DATA_DISC) ? 1 : -1];

extern struct level_data *level_data;

struct enemy_data;

struct audio_data {
    char bank[16];                           /* 0x0 */
    short entersnd;                          /* 0x10 */
    short hitsnd;                            /* 0x12 */
    int namesnd;                             /* 0x14 */
    char stream[16];                         /* 0x18 */
    short nareas;                            /* 0x28 */
    short stereo;                            /* 0x2A */
    short nparts[8];                         /* 0x2C */
};

struct sound_data {
    char desc[16];                           /* 0x0 */
    int idx;                                 /* 0x10 */
    short vol;                               /* 0x14 */
    short pri;                               /* 0x16 */
};

struct world_data {
    int type;                                /* 0x0, enum WAVETYPE */
    char wavename[16];                       /* 0x4 */
    short bosskey;                           /* 0x14 */
    short curlevel;                          /* 0x16 */
    short numlevels;                         /* 0x18 */
    short numsounds;                         /* 0x1A */
    struct level_data *levels;               /* 0x1C */
    struct enemy_data *enemies;              /* 0x20 */
    struct camera_data *cameras;             /* 0x24 */
    struct audio_data *audio;                /* 0x28 */
    struct sound_data *sounds;               /* 0x2C */
    struct map_data *maps;                   /* 0x30 */
    struct bosscam_data *bosscams;           /* 0x34 */
};

extern struct world_data *world_data;        /* PDB 0x18FBC0 */

typedef char world_data_size_check[(!GDL_PTR32 || sizeof(struct world_data) == WORLD_DATA_DISC) ? 1 : -1];
#if !GDL_PTR32
#include <stddef.h>
/* The parts the copies take as they are. */
typedef char level_data_plain_check[offsetof(struct level_data, camera) == 0x60 &&
    offsetof(struct level_data, lightinten) - offsetof(struct level_data, fog) == 0x108 - 0x70 ? 1 : -1];
typedef char world_data_plain_check[offsetof(struct world_data, levels) >= 0x1C &&
    offsetof(struct world_data, numsounds) == 0x1A ? 1 : -1];
#endif

/* PDB struct enemy_data, 0x18 bytes. */
struct enemy_data {
    int type;                                /* 0x00 */
    int subtype;                             /* 0x04 */
    char audname[8];                         /* 0x08 */
    char desc[8];                            /* 0x10 */
}; /* 0x18 */

/* The current level's eight enemy types and their data. */
extern int EnemyType[8];
extern struct enemy_data *EnemyData[8];

#endif
