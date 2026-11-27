/* code\game\atree.c: animation trees (types from shell3D.pdb). struct atree
 * itself is in shared/objgrp.h. */
#ifndef GAME_ATREE_H
#define GAME_ATREE_H

#include "shared/objgrp.h"
#include "shared/mb_node.h"
#include "shared/gdl_int.h"

struct atreeinfo;
struct WORLDPSYS;

struct anode {
    struct mbnode *node;             /* 0x00 */
    struct anode *parent;            /* 0x04 */
    struct anode *child;             /* 0x08 */
    struct anode *next;              /* 0x0C */
    float initpos[3];                /* 0x10 */
    union {
        struct animdata *anim;
        void *p;
    } data;                          /* 0x1C */
    int type;                        /* 0x20 */
    intptr_t offset;                 /* 0x24: an address once set up */
};

struct anodeinfo {
    char mbdesc[32];                 /* 0x00 */
    float initpos[3];                /* 0x20 */
    short type;                      /* 0x2C */
    short flags;                     /* 0x2E */
    unsigned int mbflags;            /* 0x30 */
    int offset;                      /* 0x34 */
    int parentidx;                   /* 0x38 */
};

#ifndef GAME_TEXMOD_DEFINED
#define GAME_TEXMOD_DEFINED
struct texmod {
    short atree;                     /* 0x00 */
    short seqidx;                    /* 0x02 */
    char name[32];                   /* 0x04 */
    char sourcename[32];             /* 0x24 */
    int texidx;                      /* 0x44 */
    int sourceidx;                   /* 0x48 */
    short nframes;                   /* 0x4C */
    short startframe;                /* 0x4E */
    int rate;                        /* 0x50 */
    int frame;                       /* 0x54 */
};
#endif

/* The anim file (a struct atreelist) is read whole and used in place, and
 * these three structs are its layout. Their GDL_FILEPTR fields hold 4-byte
 * offsets on the disc. SetupAtreeList rebases them into pointers on the
 * 32-bit builds, as the original does; on 64-bit builds they stay offsets
 * and the ATREE* accessors below add the base. Either way the file keeps
 * its layout: the anodeinfo offsets count from the file's animheader,
 * atreeseq array and objanimheader, and action.c steps through atreeseqs
 * 0x30 bytes at a time. */
struct atreeseq {
    char name[32];                   /* 0x00 */
    short numframes;                 /* 0x20 */
    short framerate;                 /* 0x22 */
    short repeat;                    /* 0x24 */
    short fixpos;                    /* 0x26 */
    short ntexmods;                  /* 0x28 */
    short flags;                     /* 0x2A */
    /* 0x2C: on the disc an index into the list's texmods. Set up, the
     * first texmod (64-bit: its offset from this atreeseq). */
    GDL_FILEPTR(struct texmod) texmods;
};

struct atreeheader {
    GDL_FILEPTR(struct atreeseq) seq;            /* 0x00 */
    GDL_FILEPTR(struct animheader) animheader;   /* 0x04, 0 if none */
    GDL_FILEPTR(struct objanimheader) oanimheader; /* 0x08, 0 if none */
    GDL_FILEPTR(struct anodeinfo) nodeinfo;      /* 0x0C */
    int numnodes;                    /* 0x10 */
    int numseqs;                     /* 0x14 */
    char prefix[30];                 /* 0x18 */
    short model;                     /* 0x36 */
};

struct atreelist {
    short natrees;                   /* 0x00 */
    short version;                   /* 0x02: index | 0x8000 once set up */
    GDL_FILEPTR(struct atreeinfo) atreeinfo;     /* 0x04, 0 if none */
    int ntexmods;                    /* 0x08 */
    GDL_FILEPTR(struct texmod) texmods;          /* 0x0C, 0 if none */
    int npsys;                       /* 0x10 */
    GDL_FILEPTR(struct WORLDPSYS) psys;          /* 0x14, 0 if none */
};

typedef char anodeinfo_size_check[sizeof(struct anodeinfo) == 0x3C ? 1 : -1];
typedef char texmod_size_check[sizeof(struct texmod) == 0x58 ? 1 : -1];
typedef char atreeseq_size_check[sizeof(struct atreeseq) == 0x30 ? 1 : -1];
typedef char atreeheader_size_check[sizeof(struct atreeheader) == 0x38 ? 1 : -1];
typedef char atreelist_size_check[sizeof(struct atreelist) == 0x18 ? 1 : -1];

/* The set-up pointers (offsets: atreelist's and atreeheader's from the
 * struct, atreeseq's from the atreeseq). */
#define ATREELIST_INFO(l) GDL_FILEPTR_AT0(struct atreeinfo, l, (l)->atreeinfo)
#define ATREELIST_TEXMODS(l) GDL_FILEPTR_AT0(struct texmod, l, (l)->texmods)
#define ATREELIST_PSYS(l) GDL_FILEPTR_AT0(struct WORLDPSYS, l, (l)->psys)
#define ATREEHDR_SEQ(h) GDL_FILEPTR_AT(struct atreeseq, h, (h)->seq)
#define ATREEHDR_ANIM(h) GDL_FILEPTR_AT0(struct animheader, h, (h)->animheader)
#define ATREEHDR_OANIM(h) GDL_FILEPTR_AT0(struct objanimheader, h, (h)->oanimheader)
#define ATREEHDR_NODEINFO(h) GDL_FILEPTR_AT(struct anodeinfo, h, (h)->nodeinfo)
#define ATREESEQ_TEXMODS(s) GDL_FILEPTR_AT(struct texmod, s, (s)->texmods)

struct anode *AtreeNodePrevNode(struct anode *anode, struct anode *root);
void AtreeNodeInsert(struct anode *anode, struct anode *parent, struct anode *root);
int AtreeFindNodeIdx(struct anodeinfo *anodeinfo, int nanodes, char *desc, int maxlen);

/* auxanim.c */
void InitTexMod(struct texmod *texmod, int model);
void DoTexModSeqSub(struct mbnode *node, struct texmod *texmod, int frame);
void DoTexModSub(struct texmod *texmod);

#endif
