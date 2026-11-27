/* Partial views of PBGLOBAL blocks that code\mb\mb_*.c touches, laid out
 * from shell3D.pdb. pb_global.h declares these blocks as incomplete types;
 * until a full definition lands there, the mb files reach the members they
 * need through these views. Only the members used so far are named. */
#ifndef MB_PBVIEW_H
#define MB_PBVIEW_H

#include "mb/pb_global.h"

/* PBGLOBAL_FRAME */
typedef struct MBV_FRAME {
    int flags;                  /* 0x00 enum PBFRM_FLAGS */
    unsigned int frame_cnt;     /* 0x04 */
    int odd_frame;              /* 0x08 */
    PBFRAMEBUF *buf;            /* 0x0C */
    int mode;                   /* 0x10 enum PBFRAMEMODE */
    int new_mode;               /* 0x14 */
    int default_mode;           /* 0x18 */
    unsigned int clear_color;   /* 0x1C */
    int width;                  /* 0x20 */
    int height;                 /* 0x24 */
    int virtual_width;          /* 0x28 */
    int virtual_height;         /* 0x2C */
    int zmin;                   /* 0x30 */
    int zmax;                   /* 0x34 */
    float center_x;             /* 0x38 */
    float center_y;             /* 0x3C */
    int dirty;                  /* 0x40 */
    unsigned int vram_tex_base; /* 0x44 */
    int reset;                  /* 0x48 */
} MBV_FRAME;

typedef struct MBV_DIRLIGHT {
    float color[4];
    float dir[4];
} MBV_DIRLIGHT;

/* PBGLOBAL_ATTRIBUTE, up to dlights */
typedef struct MBV_ATTRIBUTE {
    char env[0xA0];             /* 0x00 struct PBENV_PACKET */
    float zmod_multiplier;      /* 0xA0 */
    int chrome_acos_mode;       /* 0xA4 */
    int lmod_noshade[2];        /* 0xA8 struct PB_LIGHTMOD */
    int lmod_lmap[2];           /* 0xB0 */
    int lmod_dlights[2];        /* 0xB8 */
    float scale_plights;        /* 0xC0 */
    int ndlights;               /* 0xC4 */
    int nplights;               /* 0xC8 */
    struct { float color[4]; } amb; /* 0xCC struct PBAMBLIGHT */
    void *plight_list;          /* 0xDC */
    void *plight_free;          /* 0xE0 */
    MBV_DIRLIGHT dlights[1];    /* 0xE4 */
} MBV_ATTRIBUTE;

/* PBGLOBAL_MODEL */
typedef struct MBV_MODELINFO {
    struct MODELHEADER *header;     /* 0x00 */
    unsigned int geo_size;          /* 0x04 */
    unsigned int tex_size;          /* 0x08 */
    int unready;                    /* 0x0C enum PBMODELSTATE */
} MBV_MODELINFO;

typedef struct MBV_MODEL {
    int count;                      /* 0x00 */
    MBV_MODELINFO info[0x15];       /* 0x04 */
} MBV_MODEL;

#define MBV_FRAME_P ((MBV_FRAME *)pbg->frame_p)
#define MBV_ATTR_P ((MBV_ATTRIBUTE *)pbg->attribute_p)

#endif
