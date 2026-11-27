/* struct enemy and the enemies table (layouts from the PDB; enums are int
 * with the PDB enum named in a comment). Add-only. */
#ifndef SHARED_ENEMY_H
#define SHARED_ENEMY_H

#include "shared/objgrp.h"

struct item;
struct worldobj;
struct mbnode;

struct E_ATTRIBUTES {
    float invspeed;                          /* 0x00 */
    float fight;                             /* 0x04 */
    float armor;                             /* 0x08 */
    int damagetype;                          /* 0x0C */
    int armortype;                           /* 0x10 */
}; /* 0x14 */

struct enemy {
    int type;  /* enum e_e_tpye */           /* 0x00 */
    struct OBJGRP objgrp;                    /* 0x04 */
    struct atree atree;                      /* 0x6C */
    int state;  /* enum state */             /* 0xB4 */
    struct E_ATTRIBUTES atts;                /* 0xB8 */
    int action;                              /* 0xCC */
    int daction;                             /* 0xD0 */
    struct ACTIONANIM actionlist[33];        /* 0xD4 */
    struct mbnode *shadow;                   /* 0x1DC */
    int specialfx;                           /* 0x1E0 */
    struct skinfx skinfx;                    /* 0x1E4 */
    short gridnext;                          /* 0x1FC */
    short area;                              /* 0x1FE */
    float health;                            /* 0x200 */
    short damage_count;                      /* 0x204 */
    short org_lvl;                           /* 0x206 */
    int attack_timer;                        /* 0x208 */
    int stun_timer;                          /* 0x20C */
    float trans[3];                          /* 0x210 */
    float flooroffset;                       /* 0x21C */
    float attn_offset[3];                    /* 0x220 */
    float coll_offset[3];                    /* 0x22C */
    float rad;                               /* 0x238 */
    float hht;                               /* 0x23C */
    float pyr[3];                            /* 0x240 */
    float ang;                               /* 0x24C */
    float angbak;                            /* 0x250 */
    float anghit;                            /* 0x254 */
    float genang_offset;                     /* 0x258 */
    float pushed[3];                         /* 0x25C */
    float pushang;                           /* 0x268 */
    float pushmag2;                          /* 0x26C */
    int push_cnt;                            /* 0x270 */
    short closest;                           /* 0x274 */
    short prev_closest;                      /* 0x276 */
    float close_dist;                        /* 0x278 */
    float actual_dist;                       /* 0x27C */
    short moved;                             /* 0x280 */
    short stopped;                           /* 0x282 */
    int coll_pnum;                           /* 0x284 */
    int coll_enenum;                         /* 0x288 */
    struct item *coll_ip;                    /* 0x28C */
    struct item *generator;                  /* 0x290 */
    float floory;                            /* 0x294 */
    struct worldobj *floor_wobj;             /* 0x298 */
    int floor_surf;                          /* 0x29C */
    float damage;                            /* 0x2A0 */
    int damagetype;                          /* 0x2A4 */
    float damagedir[3];                      /* 0x2A8 */
    float fxhittime[5];                      /* 0x2B4 */
    int fxhitidx;                            /* 0x2C8 */
    short attack_index;                      /* 0x2CC */
    short attack_count;                      /* 0x2CE */
    int attack_flag;                         /* 0x2D0 */
    short endurance;                         /* 0x2D4 */
    short watchdog;                          /* 0x2D6 */
    short birth_style;                       /* 0x2D8 */
    short visible;                           /* 0x2DA */
    short visactive;                         /* 0x2DC */
    short recognized;                        /* 0x2DE */
    float dest[3];                           /* 0x2E0 */
    float birth_pos[3];                      /* 0x2EC */
    unsigned int sensor;                     /* 0x2F8 */
    float view;                              /* 0x2FC */
    float sight;                             /* 0x300 */
    float xspd;                              /* 0x304 */
    float zspd;                              /* 0x308 */
    float prev_dir;                          /* 0x30C */
    short algorithm;                         /* 0x310 */
    short old_ai;                            /* 0x312 */
    short prev_ai;                           /* 0x314 */
    short mode1;                             /* 0x316 */
    short mode2;                             /* 0x318 */
    int flag1;                               /* 0x31C */
    int flag2;                               /* 0x320 */
    int counter1;                            /* 0x324 */
    int counter2;                            /* 0x328 */
    int skip_itemcol;                        /* 0x32C */
    unsigned int ai_flags;                   /* 0x330 */
    int prev_enemy;                          /* 0x334 */
    int next_enemy;                          /* 0x338 */
    int guard_mode;                          /* 0x33C */
    int guard_closest;                       /* 0x340 */
    float guard_dist;                        /* 0x344 */
    int plr_ms;                              /* 0x348 */
    int ms_idx;                              /* 0x34C */
    int max_msidx;                           /* 0x350 */
    int route;                               /* 0x354 */
    int dead_end;                            /* 0x358 */
    int count;                               /* 0x35C */
    int lost;                                /* 0x360 */
    short collided;                          /* 0x364 */
    short stuck_count;                       /* 0x366 */
    int operation_speed;                     /* 0x368 */
    int operation_count;                     /* 0x36C */
    int lv;                                  /* 0x370 */
    int play;                                /* 0x374 */
    float idle_time;                         /* 0x378 */
    float idle_secs;                         /* 0x37C */
    float idle_frac;                         /* 0x380 */
    struct item *gotitem;                    /* 0x384 */
    int alpha;                               /* 0x388 */
    float prev_frame;                        /* 0x38C */
    int anim_done;                           /* 0x390 */
}; /* 0x394 */

extern struct enemy enemies[];       /* PDB 0xC450E0 */
extern int NumEnemies;

#endif
