/* code\game\camera.c: the camera slots and their targets (CAMERA, TARGET
 * and camera_data from shell3D.pdb).
 *
 * CAMERA and TARGET hold OBJGRP pointers. They are game state, not disc
 * data, so on 64-bit builds the pointers are 8 bytes and the structs are
 * bigger; every unit that indexes the camera slots must then use these
 * layouts (or pads split around the pointer fields) so the units agree.
 * The checks below hold the Xbox offsets on 32-bit builds. */
#ifndef GAME_CAMERA_H
#define GAME_CAMERA_H

#include "shared/gdl_int.h"

struct OBJGRP;

struct CAMERA {
    int state;                               /* 0x000 */
    float mat[4][4];                         /* 0x004 */
    float limit_pos[4];                      /* 0x044 */
    float limit_vel[4];                      /* 0x054 */
    float wpos[4];                           /* 0x064 */
    float old_wpos[4];                       /* 0x074 */
    float vel[4];                            /* 0x084 */
    float avel[4];                           /* 0x094 */
    float pyr[4];                            /* 0x0A4 */
    float pyr_delta[4];                      /* 0x0B4 */
    float radius;                            /* 0x0C4 */
    int trans_mode;                          /* 0x0C8 */
    int timer;                               /* 0x0CC */
    int mode;                                /* 0x0D0 */
    int flags;                               /* 0x0D4 */
    int unvib;                               /* 0x0D8 */
    float value;                             /* 0x0DC */
    float num1;                              /* 0x0E0 */
    float num2;                              /* 0x0E4 */
    float num3;                              /* 0x0E8 */
    int c_mode;                              /* 0x0EC, enum CAM_MODE */
    int pc_mode;                             /* 0x0F0 */
    struct OBJGRP *camobj;                   /* 0x0F4 */
    int a_mode;                              /* 0x0F8, enum ATN_MODE */
    int pa_mode;                             /* 0x0FC */
    int pn, en, gn, mn, ln, cn;              /* 0x100 */
    struct OBJGRP *attnobj;                  /* 0x118 */
    float offset[4];                         /* 0x11C */
    float attn[4];                           /* 0x12C */
    float old_attn[4];                       /* 0x13C */
    float delta[4];                          /* 0x14C */
    float attn_dest[4];                      /* 0x15C */
    float attn_dest_no_offset[4];            /* 0x16C */
    float cam_dest[4];                       /* 0x17C */
}; /* 0x18C */

/* PDB TARGET, the camera's 15 targets (0x38 bytes on the Xbox). */
struct TARGET {
    int state;                               /* 0x00 */
    struct OBJGRP *obj;                      /* 0x04 */
    float pos[4];                            /* 0x08 */
    float scrnHX, scrnHY, scrnFX, scrnFY;    /* 0x18 */
    float adj_scrnHX, adj_scrnHY;            /* 0x28 */
    float adj_scrnFX, adj_scrnFY;            /* 0x30 */
}; /* 0x38 */

/* PDB camera_data, a level's camera settings (level_data.camera): 0x6C
 * bytes of a world file, with no pointers. */
struct camera_data {
    short dir;                               /* 0x00 */
    short pitch_dir;                         /* 0x02 */
    float dp;                                /* 0x04 */
    float minpitch;                          /* 0x08 */
    float min[3];                            /* 0x0C */
    float max[3];                            /* 0x18 */
    char limits;                             /* 0x24 */
    char start_event;                        /* 0x25 */
    short attcam;                            /* 0x26 */
    float att_data;                          /* 0x28 */
    float minrad;                            /* 0x2C */
    float maxrad;                            /* 0x30 */
    short enemax;                            /* 0x34 */
    short special_radius;                    /* 0x36 */
    float maxpitch;                          /* 0x38 */
    float pitchsub;                          /* 0x3C */
    float pitchmul;                          /* 0x40 */
    float pitchadd;                          /* 0x44 */
    float distmuladd;                        /* 0x48 */
    float distmulfac;                        /* 0x4C */
    float distmulmin;                        /* 0x50 */
    float distmulmax;                        /* 0x54 */
    float smooth;                            /* 0x58 */
    float minyaw;                            /* 0x5C */
    float maxyaw;                            /* 0x60 */
    float bossminrad;                        /* 0x64 */
    float bossmaxrad;                        /* 0x68 */
}; /* 0x6C */

#define NUM_CAMERAS 6
#define NUM_TARGETS 15

#define GDL_CAM_OFF(type, f) ((unsigned int)(char *)&((type *)0)->f)
#if GDL_PTR32
typedef char camera_layout_check[sizeof(struct CAMERA) == 0x18C &&
    GDL_CAM_OFF(struct CAMERA, camobj) == 0xF4 &&
    GDL_CAM_OFF(struct CAMERA, attnobj) == 0x118 &&
    GDL_CAM_OFF(struct CAMERA, cam_dest) == 0x17C ? 1 : -1];
typedef char target_layout_check[sizeof(struct TARGET) == 0x38 &&
    GDL_CAM_OFF(struct TARGET, adj_scrnFY) == 0x34 ? 1 : -1];
#endif
typedef char camera_data_layout_check[sizeof(struct camera_data) == 0x6C ? 1 : -1];

#endif
