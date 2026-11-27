/* code\mb\pb_objregs.cpp: the types of its .bss (from shell3D.pdb), shared
 * by pb_objregs_whole.cpp and the C .bss units that define the variables
 * (src/bss/code/mb/pb_objregs.c, src/common/MB_tex_shift_*.c). */
#ifndef MB_PB_OBJREGS_H
#define MB_PB_OBJREGS_H

#include "shared/gdl_int.h"

typedef struct ROMTEXSHIFT {
    float uscale;
    float uadd;
    float vscale;
    float vadd;
} ROMTEXSHIFT;

typedef struct sGFXEnvironment_t {
    unsigned int TexIdx;               /* 0x00 */
    char AlphaBlendOn;                 /* 0x04 */
    char UpdateDstColor;               /* 0x05 */
    char UpdateDstAlpha;               /* 0x06 */
    int SrcAlpha;                      /* 0x08 D3DBLEND */
    int DstAlpha;                      /* 0x0C D3DBLEND */
    char AlphaTestOn;                  /* 0x10 */
    int AlphaTestFunc;                 /* 0x14 D3DCMPFUNC */
    gdl_ulong32 AlphaTestVal;          /* 0x18 DWORD */
    char ZTestOn;                      /* 0x1C */
    int ZTestFunc;                     /* 0x20 D3DCMPFUNC */
} sGFXEnvironment_t;
typedef char sGFXEnvironment_t_size_check[sizeof(sGFXEnvironment_t) == 0x24 ? 1 : -1];

typedef struct sVertInfo {
    unsigned char Color[4];            /* 0x00 */
    float UV[2][2];                    /* 0x04 */
    float Pt3d[3];                     /* 0x14 */
    char Cull;                         /* 0x20 */
    char IsAFrontFace;                 /* 0x21 */
} sVertInfo;

/* rdb is the OBJECTINFO that pb_obj_info points at: 0xF8 bytes on the
 * Xbox, 0x108 where pointers are 8 bytes (pb_objregs_whole.cpp checks it). */
#define PB_RDB_QWORDS (GDL_PTR32 ? 0x1f : 0x21)

#endif
