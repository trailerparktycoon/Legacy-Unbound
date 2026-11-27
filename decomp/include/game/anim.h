/* code\game\anim.c and anim_play.c: skeletal animation playback. Types
 * from shell3D.pdb. */
#ifndef GAME_ANIM_H
#define GAME_ANIM_H

#include "shared/gdl_int.h"

struct atreeseq;
struct objanimheader;
struct anim;
struct animseqinfo;

struct animseqinfo {
    unsigned short type;             /* 0x00 */
    unsigned short size;             /* 0x02 */
    unsigned int animidx;            /* 0x04 */
};

/* In an anim or world file, used in place. The GDL_FILEPTR fields are
 * offsets from the header on the disc; SetupAnimHeader rebases them on the
 * 32-bit builds, and on 64-bit builds they stay offsets that the ANIMHDR_*
 * accessors add the header's address to (the anodeinfo offsets of type 1
 * nodes count from the header too, so it stays where the file has it). */
struct animheader {
    GDL_FILEPTR(float) CompressAng;              /* 0x00 */
    GDL_FILEPTR(float) CompressPos;              /* 0x04 */
    GDL_FILEPTR(float) CompressUnit;             /* 0x08 */
    GDL_FILEPTR(struct anim) blocks;             /* 0x0C */
    GDL_FILEPTR(struct animseqinfo) seqs;        /* 0x10 */
    int numseqs;                     /* 0x14 */
    int numobjs;                     /* 0x18 */
};

typedef char animheader_size_check[sizeof(struct animheader) == 0x1C ? 1 : -1];

#define ANIMHDR_COMPRESSANG(h) GDL_FILEPTR_AT(float, h, (h)->CompressAng)
#define ANIMHDR_COMPRESSPOS(h) GDL_FILEPTR_AT(float, h, (h)->CompressPos)
#define ANIMHDR_COMPRESSUNIT(h) GDL_FILEPTR_AT(float, h, (h)->CompressUnit)
#define ANIMHDR_BLOCKS(h) GDL_FILEPTR_AT(struct anim, h, (h)->blocks)
#define ANIMHDR_SEQS(h) GDL_FILEPTR_AT(struct animseqinfo, h, (h)->seqs)

struct animinfo {
    struct atreeseq *seqheader;      /* 0x00 */
    struct animheader *animheader;   /* 0x04 */
    struct objanimheader *oanimheader; /* 0x08 */
    short numseqs;                   /* 0x0C */
    short animseq;                   /* 0x0E */
    short numframes;                 /* 0x10 */
    char setpanim;                   /* 0x12 */
    unsigned char flags;             /* 0x13 */
    float transfrac;                 /* 0x14 */
    float frame;                     /* 0x18 */
    short animseq0;                  /* 0x1C */
    short active;                    /* 0x1E */
    float starttime;                 /* 0x20 */
    float transtime;                 /* 0x24 */
    float animscale;                 /* 0x28 */
    float seqscale;                  /* 0x2C */
    float atime;                     /* 0x30 */
    short repeat;                    /* 0x34 */
    unsigned short stage;            /* 0x36 */
};

struct tanimdata {
    float tpyr[4];                   /* 0x00 */
    float tpos[4];                   /* 0x10 */
    float tscale[4];                 /* 0x20 */
};

struct animdata {
    struct animseqinfo *seq;         /* 0x00 */
    int used;                        /* 0x04 */
    short pidx;                      /* 0x08 */
    short nidx;                      /* 0x0A */
    int keycount;                    /* 0x0C */
    float ppyr[4];                   /* 0x10 */
    float npyr[4];                   /* 0x20 */
    float xpyr[4];                   /* 0x30 */
    float ppos[4];                   /* 0x40 */
    float npos[4];                   /* 0x50 */
    float xpos[4];                   /* 0x60 */
    float pscale[4];                 /* 0x70 */
    float nscale[4];                 /* 0x80 */
    float xscale[4];                 /* 0x90 */
};

void InitAnimInvDeltaTable(void);
int InitAnim(struct animinfo *info, int seq, int transframe, float transtime, int active);

#endif
