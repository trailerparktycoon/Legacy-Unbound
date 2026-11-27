/* Model and texture headers of the code\mb model files (layouts from the
 * PDB). Pointer members whose types are not written yet are void *. */
#ifndef SHARED_MB_MODEL_H
#define SHARED_MB_MODEL_H

#include "shared/gdl_int.h"

typedef struct ROMTEX {
    unsigned char Format;           /* 0x00 */
    char LodK;                      /* 0x01 */
    unsigned char MipMaps;          /* 0x02 */
    unsigned char Width64;          /* 0x03 */
    unsigned short WidthLog2;       /* 0x04 */
    unsigned short HeightLog2;      /* 0x06 */
    unsigned short Flags;           /* 0x08 */
    unsigned short TexPalIndex;     /* 0x0A */
    GDL_FILEPTR(unsigned int) TexBase; /* 0x0C: from MODELHEADER.tex_start */
    unsigned short TexPalCnt;       /* 0x10 */
    unsigned short TexShiftIdx;     /* 0x12 */
    unsigned short NumFrames;       /* 0x14 */
    unsigned short Width;           /* 0x16 */
    unsigned short Height;          /* 0x18 */
    unsigned short Size;            /* 0x1A */
    struct TEXDEF *TexDef;          /* 0x1C */
    unsigned int TEX0[2];           /* 0x20 */
    unsigned int MIPTBP1[2];        /* 0x28 */
    unsigned int MIPTBP2[2];        /* 0x30 */
    unsigned short vram_addr[2];    /* 0x38 */
    unsigned short clut_addr[2];    /* 0x3C */
} ROMTEX;

typedef struct OBJDEF {
    char name[0x10];                /* 0x00 */
    float bndrad;                   /* 0x10 */
    short index;                    /* 0x14 */
    short nframes;                  /* 0x16 */
} OBJDEF;

typedef struct TEXDEF {
    char Name[0x1E];                /* 0x00 */
    short Index;                    /* 0x1E */
    unsigned short Width;           /* 0x20 */
    unsigned short Height;          /* 0x22 */
} TEXDEF;

typedef struct MODELHEADER {
    char DirName[0x20];             /* 0x00 */
    char ModelName[0x20];           /* 0x20 */
    void *Version;                  /* 0x40 */
    unsigned int romobj_cnt;        /* 0x44 */
    unsigned int romtex_cnt;        /* 0x48 */
    unsigned int objdef_cnt;        /* 0x4C */
    unsigned int texdef_cnt;        /* 0x50 */
    struct ROMOBJECT *romobjs;      /* 0x54 */
    ROMTEX *romtexs;                /* 0x58 */
    struct OBJDEF *objdefs;         /* 0x5C */
    struct TEXDEF *texdefs;         /* 0x60 */
    struct SUBOBJECT *subobjs;      /* 0x64 */
    unsigned int *geom;             /* 0x68 */
    unsigned int *obj_end;          /* 0x6C */
    unsigned int *tex_start;        /* 0x70 */
    unsigned int *tex_end;          /* 0x74 */
    unsigned char *texbits;         /* 0x78 */
    unsigned short lmtex_first;     /* 0x7C */
    unsigned short lmtex_num;       /* 0x7E */
    unsigned int *texinfo;          /* 0x80 */
    unsigned int Unused[7];         /* 0x84 */
} MODELHEADER;

#endif
