/* struct player and what it holds by value, from shell3D.pdb (enums as
 * int). Shared by the game lanes: add only. */
#ifndef SHARED_PLAYER_H
#define SHARED_PLAYER_H

#include "shared/mb_node.h"
#include "shared/objgrp.h"

struct item;
struct worldobj;

struct P_ATTRIBUTES {
    float base_fight;                            /* 0x0 */
    float base_armor;                            /* 0x4 */
    float base_magic;                            /* 0x8 */
    float base_speed;                            /* 0xC */
    float fight;                                 /* 0x10 */
    float armor;                                 /* 0x14 */
    float magic;                                 /* 0x18 */
    float speed;                                 /* 0x1C */
    float missiledmg;                            /* 0x20 */
    float missilespd;                            /* 0x24 */
    int damagetype;                              /* 0x28 */
    int armortype;                               /* 0x2C */
    int special;                                 /* 0x30 */
    int powerused;                               /* 0x34 */
    int oldpowerused;                            /* 0x38 */
};

struct P_POWERUP {
    float timeleft;                              /* 0x0 */
    int type;                                    /* 0x4 */
    float attributeadd;                          /* 0x8 */
    int specialflags;                            /* 0xC */
};

struct PLAYERTIMERS {
    short pain;                                  /* 0x0 */
    short exit;                                  /* 0x2 */
    short stats;                                 /* 0x4 */
    short heartbeat;                             /* 0x6 */
    short name;                                  /* 0x8 */
    short move;                                  /* 0xA */
    short reflect;                               /* 0xC */
    short block;                                 /* 0xE */
    short idle1;                                 /* 0x10 */
    short idle2;                                 /* 0x12 */
};

struct P_SAVE_ATTS {
    int exp;                                     /* 0x0 */
    float health;                                /* 0x4 */
    float fight_add;                             /* 0x8 */
    float armor_add;                             /* 0xC */
    float magic_add;                             /* 0x10 */
    float speed_add;                             /* 0x14 */
};

struct P_SAVE_STATS {
    int enemies_killed;                          /* 0x0 */
    int generals_killed;                         /* 0x4 */
    int golems_killed;                           /* 0x8 */
    int bosses_killed;                           /* 0xC */
    int generators_destroyed;                    /* 0x10 */
    int gold_found;                              /* 0x14 */
    float total_playtime;                        /* 0x18 */
};

struct P_SAVE_STUFF {
    short potions;                               /* 0x0 */
    short keys;                                  /* 0x2 */
    unsigned short shards;                       /* 0x4 */
    unsigned short runes;                        /* 0x6 */
    unsigned short legend_items;                 /* 0x8 */
    short npowerups;                             /* 0xA */
    unsigned short rune_attempt1;                /* 0xC */
    unsigned short rune_attempt2;                /* 0xE */
    unsigned short legend_attempt1;              /* 0x10 */
    unsigned short legend_attempt2;              /* 0x12 */
    unsigned short boss_attempt1;                /* 0x14 */
    unsigned short boss_attempt2;                /* 0x16 */
    short garg_items[3];                         /* 0x18 */
    short crystals[8];                           /* 0x1E */
    int gold;                                    /* 0x30 */
    struct P_POWERUP powerups[32];               /* 0x34 */
    unsigned char powerup_states[32];            /* 0x234 */
};

struct P_SAVE {
    char name[8];                                /* 0x0 */
    short last_alttype;                          /* 0x8 */
    char last_color;                             /* 0xA */
    char saved;                                  /* 0xB */
    unsigned short class_unlock;                 /* 0xC */
    unsigned short leveltot;                     /* 0xE */
    struct P_SAVE_ATTS atts[16];                 /* 0x10 */
    struct P_SAVE_STATS stats[16];               /* 0x190 */
    struct P_SAVE_STUFF stuff[16];               /* 0x350 */
    unsigned char waves[16][14];                 /* 0x2890 */
    unsigned char control_scheme;                /* 0x2970 */
    unsigned char control_rumble;                /* 0x2971 */
    unsigned char control_autoattack;            /* 0x2972 */
    unsigned char control_autoaim;               /* 0x2973 */
    unsigned char help_disp[256];                /* 0x2974 */
};

struct player {
    int index;                                   /* 0x0 */
    int plyr_color;                              /* 0x4 */
    int type;                                    /* 0x8 */
    int alttype;                                 /* 0xC */
    int seltype;                                 /* 0x10 */
    struct OBJGRP objgrp;                        /* 0x14 */
    struct atree atree;                          /* 0x7C */
    float pyr[3];                                /* 0xC4 */
    float rootpos[3];                            /* 0xD0 */
    float savepos[3];                            /* 0xDC */
    int state;                                   /* 0xE8 */
    int pstate;                                  /* 0xEC */
    char *hidden;                                /* 0xF0 */
    struct P_ATTRIBUTES atts;                    /* 0xF4 */
    struct P_POWERUP powerups[32];               /* 0x130 */
    unsigned char powerup_states[32];            /* 0x330 */
    int npowerups;                               /* 0x350 */
    struct PLAYERTIMERS timer;                   /* 0x354 */
    int pmotion;                                 /* 0x368 */
    int action;                                  /* 0x36C */
    int daction;                                 /* 0x370 */
    struct ACTIONANIM actionlist[149];           /* 0x374 */
    struct player *partner;                      /* 0x81C */
    struct player *dpartner;                     /* 0x820 */
    char prefix[8];                              /* 0x824 */
    struct mbnode *shadow;                       /* 0x82C */
    struct mbnode *lhand;                        /* 0x830 */
    struct mbnode *rhand;                        /* 0x834 */
    struct mbnode *head;                         /* 0x838 */
    struct mbnode *glow;                         /* 0x83C */
    struct mbnode *dummy;                        /* 0x840 */
    struct mbnode *weapnode;                     /* 0x844 */
    struct atree weapfxtree;                     /* 0x848 */
    struct mbnode *shield;                       /* 0x890 */
    struct mbnode *weapspecial;                  /* 0x894 */
    struct mbnode *helmet;                       /* 0x898 */
    int specialfx;                               /* 0x89C */
    struct mbnode *cloak;                        /* 0x8A0 */
    struct mbnode *ittag;                        /* 0x8A4 */
    struct mbnode *dmgdbgnode;                   /* 0x8A8 */
    struct atree familiar;                       /* 0x8AC */
    struct atree special_anim;                   /* 0x8F4 */
    int wtreeidx;                                /* 0x93C */
    struct skinfx skinfx;                        /* 0x940 */
    int model;                                   /* 0x958 */
    int weap_texmod;                             /* 0x95C */
    float ambientadd;                            /* 0x960 */
    int weap_trail_max;                          /* 0x964 */
    int weap_trail_flag;                         /* 0x968 */
    struct mbnode *weap_trail_node[8];           /* 0x96C */
    float power;                                 /* 0x98C */
    float powcur;                                /* 0x990 */
    int next_level;                              /* 0x994 */
    int quest_item;                              /* 0x998 */
    float attn_offset[3];                        /* 0x99C */
    float coll_offset[3];                        /* 0x9A8 */
    float rad;                                   /* 0x9B4 */
    float hht;                                   /* 0x9B8 */
    float pushed[3];                             /* 0x9BC */
    float push_next[3];                          /* 0x9C8 */
    float knockback[3];                          /* 0x9D4 */
    float prevpos[3];                            /* 0x9E0 */
    float ddpos[3];                              /* 0x9EC */
    float faceang;                               /* 0x9F8 */
    float stuntime;                              /* 0x9FC */
    float movetime;                              /* 0xA00 */
    float scrnHX;                                /* 0xA04 */
    float scrnHY;                                /* 0xA08 */
    struct item *colitem;                        /* 0xA0C */
    struct item *colexit;                        /* 0xA10 */
    struct item *grabbed;                        /* 0xA14 */
    float floory;                                /* 0xA18 */
    float exit_y;                                /* 0xA1C */
    float floorslope;                            /* 0xA20 */
    int floor_surf;                              /* 0xA24 */
    struct worldobj *floor_wobj;                 /* 0xA28 */
    struct worldobj *wall_wobj;                  /* 0xA2C */
    float watery;                                /* 0xA30 */
    float damage;                                /* 0xA34 */
    int damagetype;                              /* 0xA38 */
    int pdamagetype;                             /* 0xA3C */
    float damagedir[3];                          /* 0xA40 */
    float fxhittime;                             /* 0xA4C */
    float wobjhittime;                           /* 0xA50 */
    int attack_type;                             /* 0xA54 */
    int attack_btn_held;                         /* 0xA58 */
    int attack_btn_hit;                          /* 0xA5C */
    float attack_start_time;                     /* 0xA60 */
    int attack_flag;                             /* 0xA64 */
    float attack_dang;                           /* 0xA68 */
    int attack_count;                            /* 0xA6C */
    int attack_target;                           /* 0xA70 */
    float powsub;                                /* 0xA74 */
    float bossdamage;                            /* 0xA78 */
    int kill_enemies_only;                       /* 0xA7C */
    int come_to_see;                             /* 0xA80 */
    int just_killed;                             /* 0xA84 */
    float total_damage;                          /* 0xA88 */
    int show_crystal_idx;                        /* 0xA8C */
    float show_crystal_time;                     /* 0xA90 */
    int numcoins;                                /* 0xA94 */
    int close_kill_count;                        /* 0xA98 */
    float close_kill_time;                       /* 0xA9C */
    int trans_away;                              /* 0xAA0 */
    int trans_count;                             /* 0xAA4 */
    float trans_pos[3];                          /* 0xAA8 */
    short touching_exit;                         /* 0xAB4 */
    short need_food;                             /* 0xAB6 */
    unsigned short is_it;                        /* 0xAB8 */
    short start_magic;                           /* 0xABA */
    short magic_hold_frames;                     /* 0xABC */
    short didskinfx;                             /* 0xABE */
    short specialaction;                         /* 0xAC0 */
    short halo_flag;                             /* 0xAC2 */
    short hourglass_flag;                        /* 0xAC4 */
    short step_flag;                             /* 0xAC6 */
    short anim_flag;                             /* 0xAC8 */
    short disp_flag;                             /* 0xACA */
    struct mbnode *hand_of_death;                /* 0xACC */
    struct atree mikey_obj_atree;                /* 0xAD0 */
    struct OBJGRP mikey_objgrp;                  /* 0xB18 */
    short mikey_dropped_flag;                    /* 0xB80 */
    short hand_of_death_flag;                    /* 0xB82 */
    short health_vamp_flag;                      /* 0xB84 */
    int num_approaching;                         /* 0xB88 */
    float dist_offset;                           /* 0xB8C */
    int heartbeat;                               /* 0xB90 */
    int heartbeat_max;                           /* 0xB94 */
    int milestone[5];                            /* 0xB98 */
    float speed_mul;                             /* 0xBAC */
    float turn_mul;                              /* 0xBB0 */
    float joy_mul;                               /* 0xBB4 */
    float kb_mul;                                /* 0xBB8 */
    float prev_frame;                            /* 0xBBC */
    int limscr_res;                              /* 0xBC0 */
    int disp_mode;                               /* 0xBC4 */
    int shop_x;                                  /* 0xBC8 */
    int shop_y;                                  /* 0xBCC */
    int shop_sub;                                /* 0xBD0 */
    float shop_dfight;                           /* 0xBD4 */
    float shop_darmor;                           /* 0xBD8 */
    float shop_dmagic;                           /* 0xBDC */
    float shop_dspeed;                           /* 0xBE0 */
    struct P_SAVE save;                          /* 0xBE4 */
    float health;                                /* 0x3658 */
    int keys;                                    /* 0x365C */
    int numpotions;                              /* 0x3660 */
    int exp;                                     /* 0x3664 */
    int gold;                                    /* 0x3668 */
    unsigned short shards;                       /* 0x366C */
    unsigned short runes;                        /* 0x366E */
    struct P_SAVE save_backup;                   /* 0x3670 */
    int potion_type[9];                          /* 0x60E4 */
    int lv;                                      /* 0x6108 */
    int has_played;                              /* 0x610C */
    int getname_state;                           /* 0x6110 */
    int getname_index;                           /* 0x6114 */
    int getname_char;                            /* 0x6118 */
    int mstate;                                  /* 0x611C */
    int pmstate;                                 /* 0x6120 */
    int power_bar_mode;                          /* 0x6124 */
    int power_bar_timer;                         /* 0x6128 */
    int confirm;                                 /* 0x612C */
    int port;                                    /* 0x6130 */
    int slot;                                    /* 0x6134 */
    int cur_file;                                /* 0x6138 */
    int save_file;                               /* 0x613C */
};

extern struct player players[4];

#endif
