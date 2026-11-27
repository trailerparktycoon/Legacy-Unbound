/* The PS2 emulation layer's global state (code\mb\pb_*.c), from the
 * PBGLOBAL types in shell3D.pdb. Each pb module has a PBGLOBAL_<name>
 * block that its pbInit<name> hooks into pbg. */
#ifndef PB_GLOBAL_H
#define PB_GLOBAL_H

enum PBMODULELIST { PB_MODULE_LIST_FORCE_INT = 0x7fffffff };
typedef enum PBMODULELIST PBMODULELIST;

typedef struct PBGLOBAL_ERROR PBGLOBAL_ERROR;
typedef struct PBGLOBAL_FRAME PBGLOBAL_FRAME;
typedef struct PBGLOBAL_RENDER PBGLOBAL_RENDER;
typedef struct PBGLOBAL_WINDOW PBGLOBAL_WINDOW;
typedef struct PBGLOBAL_ATTRIBUTE PBGLOBAL_ATTRIBUTE;
typedef struct PBGLOBAL_SCREEN PBGLOBAL_SCREEN;
typedef struct PBGLOBAL_STATS PBGLOBAL_STATS;
typedef struct PBGLOBAL_DIAG PBGLOBAL_DIAG;
typedef struct PBGLOBAL_MEM PBGLOBAL_MEM;
typedef struct PBGLOBAL_MODEL PBGLOBAL_MODEL;
typedef struct PBGLOBAL_TEXT PBGLOBAL_TEXT;
typedef struct PBGLOBAL_BLIT PBGLOBAL_BLIT;
typedef struct PBGLOBAL_GEOM PBGLOBAL_GEOM;
typedef struct PBGLOBAL_TEXTURE PBGLOBAL_TEXTURE;
typedef struct PBGLOBAL_UTILS PBGLOBAL_UTILS;
typedef struct PBWINDOW PBWINDOW;
typedef struct PBFRAMEBUF PBFRAMEBUF;

typedef struct PBGLOBAL {
    PBMODULELIST initialized;          /* 0x00 */
    PBWINDOW *cwin_p;                  /* 0x04 */
    PBFRAMEBUF *cfrm_p;                /* 0x08 */
    PBGLOBAL_ERROR *error_p;           /* 0x0C */
    PBGLOBAL_FRAME *frame_p;           /* 0x10 */
    PBGLOBAL_RENDER *render_p;         /* 0x14 */
    PBGLOBAL_WINDOW *window_p;         /* 0x18 */
    PBGLOBAL_ATTRIBUTE *attribute_p;   /* 0x1C */
    PBGLOBAL_SCREEN *screen_p;         /* 0x20 */
    PBGLOBAL_STATS *stats_p;           /* 0x24 */
    PBGLOBAL_DIAG *diag_p;             /* 0x28 */
    PBGLOBAL_MEM *mem_p;               /* 0x2C */
    PBGLOBAL_MODEL *model_p;           /* 0x30 */
    PBGLOBAL_TEXT *text_p;             /* 0x34 */
    PBGLOBAL_BLIT *blit_p;             /* 0x38 */
    PBGLOBAL_GEOM *geom_p;             /* 0x3C */
    PBGLOBAL_TEXTURE *texture_p;       /* 0x40 */
    PBGLOBAL_UTILS *utils_p;           /* 0x44 */
} PBGLOBAL;

extern PBGLOBAL *pbg;

/* Each module's block. They are uninitialised globals in the original;
 * declared extern here so the matching build keeps .bss as one asm block. */
extern PBGLOBAL_RENDER pb_global_render;
extern PBGLOBAL_SCREEN pb_global_screen;
extern PBGLOBAL_STATS pb_global_stats;
extern PBGLOBAL_TEXT pb_global_text;
extern PBGLOBAL_UTILS pb_global_utils;

#endif
