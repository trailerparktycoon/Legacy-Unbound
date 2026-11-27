/* Module state blocks of the code\mb pb_* files that the pb-module lane
 * matches, from the PBGLOBAL_<name> types in shell3D.pdb. */
#ifndef PB_MODULES_H
#define PB_MODULES_H

#include "mb/pb_global.h"
#include "shared/mb_model.h"

struct PBGLOBAL_TEXT { int dummy; };
struct PBGLOBAL_GEOM { int dummy; };

typedef enum PBMODELSTATE { PBM_READY = 0 } PBMODELSTATE;

typedef struct PBMODELINFO {
    MODELHEADER *header;               /* 0x00 */
    unsigned int geo_size;             /* 0x04 */
    unsigned int tex_size;             /* 0x08 */
    PBMODELSTATE unready;              /* 0x0C */
} PBMODELINFO;

struct PBGLOBAL_MODEL {
    int count;                         /* 0x00 */
    PBMODELINFO info[0x15];            /* 0x04 */
};

struct PBGLOBAL_BLIT {
    float scale_x;                     /* 0x00 */
    float scale_y;                     /* 0x04 */
    int screen_left;                   /* 0x08 */
    int screen_top;                    /* 0x0C */
    int screen_width;                  /* 0x10 */
    int screen_height;                 /* 0x14 */
};

extern int video_width;
extern int video_height;
extern int video_frame_height;

typedef struct PBDIAGMENU PBDIAGMENU;
struct PBGLOBAL_DIAG {
    PBDIAGMENU *menu;                  /* 0x00 */
};

struct PBGLOBAL_ERROR;

/* pb_mem.c */
typedef struct PBSPRBUF PBSPRBUF;
struct PBSPRBUF {
    PBSPRBUF *next;                    /* 0x000 */
    unsigned char buf[0x7FC];          /* 0x004 */
};

struct PBGLOBAL_MEM {
    int spr_buf_sema_id;               /* 0x00 */
    PBSPRBUF *spr_free_head;           /* 0x04 */
    unsigned int *spr_buf_max;         /* 0x08 */
    unsigned int *spr_buf_free;        /* 0x0C */
    unsigned int *spr_top;             /* 0x10 */
};

extern PBGLOBAL_MEM pb_global_mem;

extern PBGLOBAL_ERROR pb_global_error;
extern PBGLOBAL_BLIT pb_global_blit;
extern PBGLOBAL_DIAG pb_global_diag;
extern PBGLOBAL_GEOM pb_global_geom;
extern PBGLOBAL_MODEL pb_global_model;

/* pb_global.c */
typedef struct PBGLOBAL_PTRS {
    PBWINDOW *cwin_p;                  /* 0x00 */
    PBFRAMEBUF *cfrm_p;                /* 0x04 */
    PBGLOBAL_ERROR *err;               /* 0x08 */
    PBGLOBAL_FRAME *frm;               /* 0x0C */
    PBGLOBAL_RENDER *render;           /* 0x10 */
    PBGLOBAL_WINDOW *win;              /* 0x14 */
    PBGLOBAL_ATTRIBUTE *att;           /* 0x18 */
    PBGLOBAL_SCREEN *scrn;             /* 0x1C */
    PBGLOBAL_STATS *stats;             /* 0x20 */
    PBGLOBAL_DIAG *diag;               /* 0x24 */
    PBGLOBAL_MEM *mem;                 /* 0x28 */
    PBGLOBAL_MODEL *model;             /* 0x2C */
    PBGLOBAL_TEXT *text;               /* 0x30 */
    PBGLOBAL_BLIT *blit;               /* 0x34 */
    PBGLOBAL_GEOM *geom;               /* 0x38 */
    PBGLOBAL_TEXTURE *tex;             /* 0x3C */
    PBGLOBAL_UTILS *utils;             /* 0x40 */
} PBGLOBAL_PTRS;

/* PBMODULELIST values (the enum in pb_global.h carries no names). */
#define PBML_GLOBAL_RUNNING ((PBMODULELIST)0x20000000)

extern PBGLOBAL pb_global;
extern PBGLOBAL_PTRS pbgp;
extern int pb_global_ok;

void pbInitError(void);
void pbInitMem(void);
void pbInitFrame(void);
void pbInitRender(void);
void pbInitWindow(void);
void pbInitAttribute(void);
void pbInitScreen(void);
void pbInitStats(void);
void pbInitModel(void);
void pbInitText(void);
void pbInitBlit(void);
void pbInitGeom(void);
void pbInitTexture(void);
void pbInitUtils(void);

void pbResetError(void);
void pbResetFrame(void);
void pbResetRender(void);
void pbResetWindow(void);
void pbResetAttribute(void);
void pbResetScreen(void);
void pbResetStats(void);
void pbResetDiag(void);
void pbResetMem(void);
void pbResetModel(void);
void pbResetText(void);
void pbResetBlit(void);
void pbResetGeom(void);
void pbResetTexture(void);
void pbResetUtils(void);

/* PBGLOBAL_ATTRIBUTE and the light types in it (pb_attribute.c). */
typedef struct PB_LIGHTMOD {
    float scale;
    float ambient_add;
} PB_LIGHTMOD;

typedef struct PBAMBLIGHT {
    float color[4];
} PBAMBLIGHT;

typedef struct PBDIRLIGHT {
    float color[4];
    float dir[4];
} PBDIRLIGHT;

typedef struct PBPOSLIGHTVU {
    float pos[4];
    float color[4];
} PBPOSLIGHTVU;

typedef struct PBPOSLIGHT {
    float color[4];                    /* 0x00 */
    float pos[4];                      /* 0x10 */
    float radius;                      /* 0x20 */
    float atten;                       /* 0x24 */
    struct PBPOSLIGHT *next;           /* 0x28 */
    unsigned int id;                   /* 0x2C sequence << 16 | index */
    float vu_pos[4];                   /* 0x30 */
    float vu_color[4];                 /* 0x40 */
} PBPOSLIGHT;

#define PB_NPOSLIGHTS 12

struct PBGLOBAL_ATTRIBUTE {
    char env[0xA0];                    /* 0x000 struct PBENV_PACKET */
    float zmod_multiplier;             /* 0x0A0 */
    int chrome_acos_mode;              /* 0x0A4 */
    PB_LIGHTMOD lmod_noshade;          /* 0x0A8 */
    PB_LIGHTMOD lmod_lmap;             /* 0x0B0 */
    PB_LIGHTMOD lmod_dlights;          /* 0x0B8 */
    float scale_plights;               /* 0x0C0 */
    int ndlights;                      /* 0x0C4 */
    int nplights;                      /* 0x0C8 */
    PBAMBLIGHT amb;                    /* 0x0CC */
    PBPOSLIGHT *plight_list;           /* 0x0DC */
    PBPOSLIGHT *plight_free;           /* 0x0E0 */
    PBDIRLIGHT dlights[1];             /* 0x0E4 */
    PBPOSLIGHTVU plights_vu[PB_NPOSLIGHTS];   /* 0x104 */
    float plights_radius[PB_NPOSLIGHTS];      /* 0x284 */
    PBPOSLIGHT plights[PB_NPOSLIGHTS];        /* 0x2B4 */
};

extern PBGLOBAL_ATTRIBUTE pb_global_attribute;

#endif
