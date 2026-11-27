/* code\mb\mb_poly.cpp: polygon instances (layouts from the PDB). */
#ifndef MB_POLY_H
#define MB_POLY_H

struct mbnode;

typedef struct PolyVert {
    float Pos[4];               /* 0x00 */
    unsigned short x;           /* 0x10 */
    unsigned short y;           /* 0x12 */
    unsigned int z;             /* 0x14 */
    unsigned short s;           /* 0x18 */
    unsigned short t;           /* 0x1A */
    unsigned short used;        /* 0x1C */
    unsigned short dummy;       /* 0x1E */
} PolyVert;

typedef struct polyheader polyheader;

typedef struct polyinst {
    short nverts;               /* 0x00 */
    unsigned short hide;        /* 0x02 */
    int texidx;                 /* 0x04 */
    unsigned int argb;          /* 0x08 */
    short zmod;                 /* 0x0C */
    short dzmod;                /* 0x0E */
    int vertidx;                /* 0x10 */
    PolyVert *verts;            /* 0x14 */
    struct polyinst *prev;      /* 0x18 */
    struct polyinst *next;      /* 0x1C */
    polyheader *header;         /* 0x20 */
} polyinst;

struct polyheader {
    polyinst *polys;            /* 0x00 */
    PolyVert *vertlist;         /* 0x04 */
    int maxverts;               /* 0x08 */
    int numverts;               /* 0x0C */
};

extern polyinst PolyInstanceList[0x80];
extern int NumPolyVerts;
extern int NumPolyInsts;
extern PolyVert PolyVertPool[0x200];
extern int NumPolyHeaders;
extern short PolyTypeZMod;
extern struct mbnode *MBPolyDefaultNode;
extern polyheader PolyHeaderList[0x10];

#endif
