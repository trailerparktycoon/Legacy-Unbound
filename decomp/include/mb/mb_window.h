/* The code\mb window (struct window in shell3D.pdb) and the PBWINDOW
 * members the mb files reach, laid out from the PDB. */
#ifndef MB_WINDOW_H
#define MB_WINDOW_H

#include "mb/pb_global.h"

typedef struct window {
    float wwidth;               /* 0x00 */
    float wheight;              /* 0x04 */
    float hcenter;              /* 0x08 */
    float vcenter;              /* 0x0C */
    float invunitscale;         /* 0x10 */
    float width;                /* 0x14 */
    float height;               /* 0x18 */
    float hviewang;             /* 0x1C */
    float vviewang;             /* 0x20 */
    float hvam;                 /* 0x24 */
    float vvam;                 /* 0x28 */
    float rhvam;                /* 0x2C */
    float rvvam;                /* 0x30 */
    float hcos;                 /* 0x34 */
    float vcos;                 /* 0x38 */
    float left;                 /* 0x3C */
    float right;                /* 0x40 */
    float top;                  /* 0x44 */
    float bot;                  /* 0x48 */
    float sleft;                /* 0x4C */
    float sright;               /* 0x50 */
    float stop;                 /* 0x54 */
    float sbot;                 /* 0x58 */
    float frontclip;            /* 0x5C */
    float backclip;             /* 0x60 */
    float worldcammat[4][4];    /* 0x64 */
    float invcammat[4][4];      /* 0xA4 */
    float cammat[4][4];         /* 0xE4 */
    int startobj;               /* 0x124 */
    int zmod;                   /* 0x128 */
    float zmodfactor;           /* 0x12C */
    int grDepthBufferFunc;      /* 0x130 */
    float lightmultiplier;      /* 0x134 */
    float lodbias;              /* 0x138 */
    int widx;                   /* 0x13C */
    int active;                 /* 0x140 */
    float xscale;               /* 0x144 */
    float yscale;               /* 0x148 */
    float zscale;               /* 0x14C */
    float pmat[4][4];           /* 0x150 */
    float vp_xoffset;           /* 0x190 */
    float vp_yoffset;           /* 0x194 */
    float vp_zoffset;           /* 0x198 */
    float vp_xscale;            /* 0x19C */
    float vp_yscale;            /* 0x1A0 */
    float vp_zscale;            /* 0x1A4 */
} window;

extern window *MboxWinPtr;

/* PBWINDOW (pbg->cwin_p) */
typedef struct MBV_WINDOW {
    unsigned short flags;       /* 0x00 */
    unsigned char cam_dirty;    /* 0x02 */
    unsigned char proj_dirty;   /* 0x03 */
    unsigned int pad;           /* 0x04 */
    float clip_width;           /* 0x08 */
    float clip_height;          /* 0x0C */
    int scissor[2];             /* 0x10 struct sceGsScissor */
    float cam_pos[4];           /* 0x18 */
    float cam_look[4];          /* 0x28 */
    float cam_up[4];            /* 0x38 */
    float cam_pitch;            /* 0x48 */
    float cam_yaw;              /* 0x4C */
    float view_angle_horiz;     /* 0x50 */
    float aspect;               /* 0x54 */
    float near_z;               /* 0x58 */
    float far_z;                /* 0x5C */
    float hva_sin_x;            /* 0x60 */
    float hva_cos_x;            /* 0x64 */
    float hva_sin_y;            /* 0x68 */
    float hva_cos_y;            /* 0x6C */
    float left;                 /* 0x70 */
    float right;                /* 0x74 */
    float top;                  /* 0x78 */
    float bottom;               /* 0x7C */
    float projection[4][4];     /* 0x80 */
    float viewport[4][4];       /* 0xC0 */
    float view_screen[4][4];    /* 0x100 */
    float clipport[4][4];       /* 0x140 */
    float view_clip[4][4];      /* 0x180 */
    float clip_screen[4][4];    /* 0x1C0 */
    float camera[4][4];         /* 0x200 */
    float icamera[4][4];        /* 0x240 */
    float world_npc[4][4];      /* 0x280 */
    float world_screen[4][4];   /* 0x2C0 */
    float world_clip[4][4];     /* 0x300 */
} MBV_WINDOW;

#define MBV_CWIN_P ((MBV_WINDOW *)pbg->cwin_p)

#endif
