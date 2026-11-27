/* struct PBWINDOW as code\mb\pb_window.c sees it, from shell3D.pdb
 * (pb_tree.h includes this one). */
#ifndef MB_PB_WINDOW_H
#define MB_PB_WINDOW_H

#include "mb/pb_global.h"

typedef struct sceGsScissor {
    unsigned __int64 SCAX0 : 11;
    unsigned __int64 pad11 : 5;
    unsigned __int64 SCAX1 : 11;
    unsigned __int64 pad27 : 5;
    unsigned __int64 SCAY0 : 11;
    unsigned __int64 pad43 : 5;
    unsigned __int64 SCAY1 : 11;
    unsigned __int64 pad59 : 5;
} sceGsScissor;

struct PBWINDOW {
    unsigned short flags;              /* 0x000 */
    unsigned char cam_dirty;           /* 0x002 */
    unsigned char proj_dirty;          /* 0x003 */
    unsigned int pad;                  /* 0x004 */
    float clip_width;                  /* 0x008 */
    float clip_height;                 /* 0x00C */
    sceGsScissor scissor;              /* 0x010 */
    float cam_pos[4];                  /* 0x018 */
    float cam_look[4];                 /* 0x028 */
    float cam_up[4];                   /* 0x038 */
    float cam_pitch;                   /* 0x048 */
    float cam_yaw;                     /* 0x04C */
    float view_angle_horiz;            /* 0x050 */
    float aspect;                      /* 0x054 */
    float near_z;                      /* 0x058 */
    float far_z;                       /* 0x05C */
    float hva_sin_x;                   /* 0x060 */
    float hva_cos_x;                   /* 0x064 */
    float hva_sin_y;                   /* 0x068 */
    float hva_cos_y;                   /* 0x06C */
    float left;                        /* 0x070 */
    float right;                       /* 0x074 */
    float top;                         /* 0x078 */
    float bottom;                      /* 0x07C */
    float projection[4][4];            /* 0x080 */
    float viewport[4][4];              /* 0x0C0 */
    float view_screen[4][4];           /* 0x100 */
    float clipport[4][4];              /* 0x140 */
    float view_clip[4][4];             /* 0x180 */
    float clip_screen[4][4];           /* 0x1C0 */
    float camera[4][4];                /* 0x200 */
    float icamera[4][4];               /* 0x240 */
    float world_npc[4][4];             /* 0x280 */
    float world_screen[4][4];          /* 0x2C0 */
    float world_clip[4][4];            /* 0x300 */
    float npc2clip[4];                 /* 0x340 */
    float clip2npc[4];                 /* 0x350 */
    float npc2screen[4][2];            /* 0x360 */
    float clip2screen[4][2];           /* 0x380 */
    float screen2clip[4][2];           /* 0x3A0 */
};

typedef union DBLWORD {
    unsigned __int64 d;
    unsigned int u32[2];
} DBLWORD;

typedef union QWORD {
    unsigned int u32[4];
    unsigned __int64 ul64[2];
    float f32[4];
} QWORD;

typedef struct VU1NEWMTXREF {
    DBLWORD dma_tag;                   /* 0x00 */
    unsigned int cycl;                 /* 0x08 */
    unsigned int flushe;               /* 0x0C */
} VU1NEWMTXREF;

typedef struct VU1NEWMTXPACKET {
    unsigned int pad0;                 /* 0x00 */
    unsigned int pad1;                 /* 0x04 */
    unsigned int pad2;                 /* 0x08 */
    unsigned int unpack;               /* 0x0C */
    float world_clip_mtx[4][4];        /* 0x10 */
    float clip2npc[4];                 /* 0x50 */
    float npc2screen[4][2];            /* 0x60 */
    float clip2screen[4][2];           /* 0x80 */
} VU1NEWMTXPACKET;

typedef struct VU1INITPACKET {
    DBLWORD dma_tag;                   /* 0x000 */
    unsigned int flush;                /* 0x008 */
    unsigned int base;                 /* 0x00C */
    unsigned int offset;               /* 0x010 */
    unsigned int cycl;                 /* 0x014 */
    unsigned int pad1;                 /* 0x018 */
    unsigned int unpack1;              /* 0x01C */
    float world_clip_mtx[4][4];        /* 0x020 */
    float clip2npc[4];                 /* 0x060 */
    float npc2screen[4][2];            /* 0x070 */
    float clip2screen[4][2];           /* 0x090 */
    float normal_light_mtx[4][4];      /* 0x0B0 */
    float light_color_mtx[4][4];       /* 0x0F0 */
    unsigned int unpack2;              /* 0x130 */
    unsigned int frame;                /* 0x134 */
    unsigned int clip_jump;            /* 0x138 */
    unsigned int mscnt;                /* 0x13C */
    unsigned int pad2;                 /* 0x140 */
    unsigned int pad3;                 /* 0x144 */
    unsigned int pad4;                 /* 0x148 */
    unsigned int direct;               /* 0x14C */
    QWORD gif_tag;                     /* 0x150 */
    QWORD scanmsk;                     /* 0x160 */
    QWORD fogcol;                      /* 0x170 */
    QWORD dimx;                        /* 0x180 */
    QWORD pabe;                        /* 0x190 */
    QWORD fba_1;                       /* 0x1A0 */
    QWORD fba_2;                       /* 0x1B0 */
    QWORD scissor_1;                   /* 0x1C0 */
    QWORD scissor_2;                   /* 0x1D0 */
} VU1INITPACKET;

typedef enum PBWINDBMODE { PBWINDB_FORCE_INT = 0x7fffffff } PBWINDBMODE;

typedef struct PBWINDEBUG {
    PBWINDBMODE enable;                /* 0x00 */
    int no_view_cull;                  /* 0x04 */
    int scissor_fullscreen;            /* 0x08 */
    float win_scrn_scale;              /* 0x0C */
    float clip_scrn_scale;             /* 0x10 */
    unsigned int win_box_color;        /* 0x14 */
    unsigned int clip_box_color;       /* 0x18 */
    int enable_clip_box;               /* 0x1C */
    float x_scale;                     /* 0x20 */
    float y_scale;                     /* 0x24 */
    float x_offset;                    /* 0x28 */
    float y_offset;                    /* 0x2C */
} PBWINDEBUG;

typedef struct PROJCALCINFO {
    float view_angle_horiz;            /* 0x00 */
    float hva_ang_x;                   /* 0x04 */
    float hva_sin_x;                   /* 0x08 */
    float hva_cos_x;                   /* 0x0C */
    float hva_tan_x;                   /* 0x10 */
    float hva_cot_x;                   /* 0x14 */
    float hva_ang_y;                   /* 0x18 */
    float hva_sin_y;                   /* 0x1C */
    float hva_cos_y;                   /* 0x20 */
    float hva_tan_y;                   /* 0x24 */
    float hva_cot_y;                   /* 0x28 */
    float pr_sx;                       /* 0x2C */
    float pr_sy;                       /* 0x30 */
    float pr_a;                        /* 0x34 */
    float pr_b;                        /* 0x38 */
    float vp_sx;                       /* 0x3C */
    float vp_sy;                       /* 0x40 */
    float vp_sz;                       /* 0x44 */
    float vp_tx;                       /* 0x48 */
    float vp_ty;                       /* 0x4C */
    float vp_tz;                       /* 0x50 */
    float cs_sx;                       /* 0x54 */
    float cs_sy;                       /* 0x58 */
    float cs_sz;                       /* 0x5C */
    float cs_tx;                       /* 0x60 */
    float cs_ty;                       /* 0x64 */
    float cs_tz;                       /* 0x68 */
    float cp_sx;                       /* 0x6C */
    float cp_sy;                       /* 0x70 */
    float cp_sz;                       /* 0x74 */
    float cp_tx;                       /* 0x78 */
    float cp_ty;                       /* 0x7C */
    float cp_tz;                       /* 0x80 */
    float frm_width;                   /* 0x84 */
    float frm_height;                  /* 0x88 */
    float left_x;                      /* 0x8C */
    float right_x;                     /* 0x90 */
    float top_y;                       /* 0x94 */
    float bottom_y;                    /* 0x98 */
    float win_width;                   /* 0x9C */
    float win_height;                  /* 0xA0 */
    float clip_width;                  /* 0xA4 */
    float clip_height;                 /* 0xA8 */
    float center_x;                    /* 0xAC */
    float center_y;                    /* 0xB0 */
    float aspect;                      /* 0xB4 */
    float zmin;                        /* 0xB8 */
    float zmax;                        /* 0xBC */
    float FarPlane;                    /* 0xC0 */
    float NearPlane;                   /* 0xC4 */
} PROJCALCINFO;

/* pb_frame.c's state block and frame buffer packet. */
typedef enum PBFRM_FLAGS { PBFRM_FLAGS_FORCE_INT = 0x7fffffff } PBFRM_FLAGS;
typedef enum PBFRAMEMODE { PBFRAMEMODE_FORCE_INT = 0x7fffffff } PBFRAMEMODE;

struct PBFRAMEBUF {
    unsigned __int64 dma_tag;          /* 0x00 */
    unsigned __int64 pad;              /* 0x08 */
    unsigned __int64 gif_tag[2];       /* 0x10 */
    unsigned __int64 c1_frame[2];      /* 0x20 */
    unsigned __int64 c1_zbuf[2];       /* 0x30 */
    unsigned __int64 c1_xyoffset[2];   /* 0x40 */
    unsigned __int64 c1_scissor[2];    /* 0x50 */
    unsigned __int64 c1_fba[2];        /* 0x60 */
    unsigned __int64 c2_frame[2];      /* 0x70 */
    unsigned __int64 c2_zbuf[2];       /* 0x80 */
    unsigned __int64 c2_xyoffset[2];   /* 0x90 */
    unsigned __int64 c2_scissor[2];    /* 0xA0 */
    unsigned __int64 c2_fba[2];        /* 0xB0 */
    unsigned __int64 prmodecont[2];    /* 0xC0 */
    unsigned __int64 colclamp[2];      /* 0xD0 */
    unsigned __int64 dthe[2];          /* 0xE0 */
    unsigned __int64 dimx[2];          /* 0xF0 */
    unsigned __int64 scanmsk[2];       /* 0x100 */
    unsigned __int64 fogcol[2];        /* 0x110 */
    unsigned __int64 pabe[2];          /* 0x120 */
    unsigned __int64 texa[2];          /* 0x130 */
    unsigned __int64 clr_test[2];      /* 0x140 */
    unsigned __int64 clr_prim[2];      /* 0x150 */
    unsigned __int64 clr_rgbaq[2];     /* 0x160 */
    unsigned __int64 clr_xyz2a[2];     /* 0x170 */
    unsigned __int64 clr_xyz2b[2];     /* 0x180 */
    unsigned __int64 c1_test[2];       /* 0x190 */
    unsigned __int64 c2_test[2];       /* 0x1A0 */
    unsigned __int64 end_packet[2];    /* 0x1B0 */
    unsigned __int64 o__pmode[2];      /* 0x1C0 */
    unsigned __int64 o__smode2;        /* 0x1D0 */
    unsigned __int64 o__bgcolor;       /* 0x1D8 */
    unsigned __int64 o1_dispfb;        /* 0x1E0 */
    unsigned __int64 o1_display;       /* 0x1E8 */
    unsigned __int64 o2_dispfb;        /* 0x1F0 */
    unsigned __int64 o2_display;       /* 0x1F8 */
};

struct PBGLOBAL_FRAME {
    PBFRM_FLAGS flags;                 /* 0x00 */
    unsigned int frame_cnt;            /* 0x04 */
    int odd_frame;                     /* 0x08 */
    PBFRAMEBUF *buf;                   /* 0x0C */
    PBFRAMEMODE mode;                  /* 0x10 */
    PBFRAMEMODE new_mode;              /* 0x14 */
    PBFRAMEMODE default_mode;          /* 0x18 */
    unsigned int clear_color;          /* 0x1C */
    int width;                         /* 0x20 */
    int height;                        /* 0x24 */
    int virtual_width;                 /* 0x28 */
    int virtual_height;                /* 0x2C */
    int zmin;                          /* 0x30 */
    int zmax;                          /* 0x34 */
    float center_x;                    /* 0x38 */
    float center_y;                    /* 0x3C */
    int dirty;                         /* 0x40 */
    unsigned int vram_tex_base;        /* 0x44 */
    int reset;                         /* 0x48 */
};

#endif
