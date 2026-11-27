/* Types for code\mb\mb_objects.c, laid out from shell3D.pdb (PBWINDEBUG
 * comes from mb/pb_window.h). */
#ifndef MB_OBJECTS_H
#define MB_OBJECTS_H

#include "shared/mb_node.h"
#include "mb/pb_window.h"

typedef struct ViewObject {
    float mat[4][4];            /* 0x00 */
    float distsq;               /* 0x40 */
    struct mbnode *node;        /* 0x44 */
    int clipmask;               /* 0x48 */
} ViewObject;

typedef struct ROMOBJECT {
    float InvRad;               /* 0x00 */
    float BndRad;               /* 0x04 */
    unsigned int Flags;         /* 0x08 */
    int SubObjCnt;              /* 0x0C */
    unsigned short SubObj0_QWC; /* 0x10 */
    unsigned short SubObj0_TexIdx; /* 0x12 */
    unsigned short SubObj0_LMIdx;  /* 0x14 */
    short SubObj0_LodK;         /* 0x16 */
    struct SUBOBJECT *SubObjPtr; /* 0x18 */
    unsigned int *DataPtr;      /* 0x1C */
    int VertCount;              /* 0x20 */
    int TriCount;               /* 0x24 */
    int IDnum;                  /* 0x28 */
    struct OBJDEF *ObjDef;      /* 0x2C */
    int Unused[4];              /* 0x30 */
} ROMOBJECT;

/* MBGLOBAL (MboxGlobal) */
typedef struct MBGLOBAL {
    int FrameCtr;               /* 0x00 */
    int ClipMask;               /* 0x04 */
    int ZoomX;                  /* 0x08 */
    int ZoomY;                  /* 0x0C */
    int ZoomOffX;               /* 0x10 */
    int ZoomOffY;               /* 0x14 */
} MBGLOBAL;

#endif
