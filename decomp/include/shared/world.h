/* struct WORLDINFO, the loaded world's tables and bounds, and the
 * WorldInfo global (layouts from the PDB). Add-only. */
#ifndef SHARED_WORLD_H
#define SHARED_WORLD_H

struct worldobj;
struct coltri;
struct GRIDROW;
struct GRIDENTRY;
struct iteminfo;
struct iteminst;
struct locator;
struct atreelist;
struct worldanim;
struct animheader;
struct animdata;
struct WORLDPSYS;
struct mbnode;

/* struct worldobj, an object in a world's object tree. A world file holds
 * them in this layout (0x3C bytes, 4-byte pointer slots); on 64-bit builds
 * InitWorldInfo (world.1b.c) gives WorldInfo host copies instead. */
struct worldobj {
    char desc[0x10];                 /* 0x00 */
    int flags;                       /* 0x10 */
    short triggertype;               /* 0x14 */
    char triggerstate;               /* 0x16 */
    char ptriggerstate;              /* 0x17 */
    struct worldobj *parent;         /* 0x18 */
    float pos[3];                    /* 0x1C */
    struct mbnode *nodeptr;          /* 0x28 */
    short nextidx;                   /* 0x2C */
    short childidx;                  /* 0x2E */
    float rad;                       /* 0x30 */
    char checked;                    /* 0x34 */
    char nocol;                      /* 0x35 */
    short nctris;                    /* 0x36 */
    int ctriidx;                     /* 0x38 */
};

/* The 0x3C layout holds for 32-bit pointers (the Xbox); 64-bit ports skip it. */
typedef char worldobj_size_check[(sizeof(void *) != 4 || sizeof(struct worldobj) == 0x3C) ? 1 : -1];

struct WORLDINFO {
    int inited;                      /* 0x00 */
    struct worldobj *wobjs;          /* 0x04 */
    struct coltri *ctris;            /* 0x08 */
    struct GRIDROW *gridrow;         /* 0x0C */
    struct GRIDENTRY *grid;          /* 0x10 */
    char *gridobjlist;               /* 0x14 */
    float worldmin[3];               /* 0x18 */
    float worldmax[3];               /* 0x24 */
    float worldsize[3];              /* 0x30 */
    float worldcenter[3];            /* 0x3C */
    float gridsize;                  /* 0x48 */
    float invgridsize;               /* 0x4C */
    int gridnumx;                    /* 0x50 */
    int gridnumz;                    /* 0x54 */
    int checknum;                    /* 0x58 */
    char *coltrichecked;             /* 0x5C */
    int nwobjs;                      /* 0x60 */
    int nctris;                      /* 0x64 */
    struct iteminfo *iteminfo;       /* 0x68 */
    struct iteminst *iteminst;       /* 0x6C */
    struct locator *locators;        /* 0x70 */
    int niteminfos;                  /* 0x74 */
    int niteminsts;                  /* 0x78 */
    int nlocators;                   /* 0x7C */
    struct atreelist *atreelist;     /* 0x80 */
    int model;                       /* 0x84 */
    int whitetex;                    /* 0x88 */
    struct worldanim *worldanims;    /* 0x8C */
    int nworldanims;                 /* 0x90 */
    struct animheader *animheader;   /* 0x94 */
    struct animdata *animdata;       /* 0x98 */
    struct WORLDPSYS *worldpsys;     /* 0x9C */
    int nworldpsys;                  /* 0xA0 */
}; /* 0xA4 */

extern struct WORLDINFO WorldInfo;   /* PDB 0xC0F6A0 */

struct animseqinfo;

/* struct worldanim, one animated world object (0x10 bytes in a world
 * file; host copies on 64-bit builds, as for worldobj). */
struct worldanim {
    short wobjidx;                   /* 0x00 */
    short nframes;                   /* 0x02 */
    unsigned short flags;            /* 0x04 */
    short state;                     /* 0x06 */
    float frame;                     /* 0x08 */
    struct animseqinfo *seqinfo;     /* 0x0C */
}; /* 0x10 */

/* struct WORLDHEADER, the head of a world file. */
struct WORLDHEADER {
    int nwobjs;                      /* 0x00 */
    int wobjoffset;                  /* 0x04 */
    int nctris;                      /* 0x08 */
    int ctrioffset;                  /* 0x0C */
    int ngridentries;                /* 0x10 */
    int gridentryoffset;             /* 0x14 */
    int ngridlistvals;               /* 0x18 */
    int gridlistoffset;              /* 0x1C */
    int gridrowoffset;               /* 0x20 */
    float worldmin[3];               /* 0x24 */
    float worldmax[3];               /* 0x30 */
    float gridsize;                  /* 0x3C */
    int gridnumx;                    /* 0x40 */
    int gridnumz;                    /* 0x44 */
    int niteminfos;                  /* 0x48 */
    int iteminfooffset;              /* 0x4C */
    int niteminsts;                  /* 0x50 */
    int iteminstoffset;              /* 0x54 */
    int nlocators;                   /* 0x58 */
    int locatoroffset;               /* 0x5C */
    int worldformat;                 /* 0x60 */
    int animheaderoffset;            /* 0x64 */
    int nworldanims;                 /* 0x68 */
    int worldanimoffset;             /* 0x6C */
    int nworldpsys;                  /* 0x70 */
    int worldpsysoffset;             /* 0x74 */
}; /* 0x78 */

/* The world and collision-world globals (communal; addresses from the
 * PDB at the delta WorldInfo and WorldBase take). */
extern struct mbnode *CurWorldRoot;
extern struct mbnode *WorldRoot;
extern struct worldobj *ColWorldBase;
extern struct mbnode *ColWorldRoot;
extern struct WORLDINFO ColWorldInfo;
extern struct WORLDHEADER *WorldHeader;
extern struct WORLDHEADER *ColWorldHeader;

/* struct GRIDROW, one z row of the collision grid: the x cells first to
 * last, whose entries start at offset in WorldInfo.grid. */
struct GRIDROW {
    unsigned short first;            /* 0x00 */
    unsigned short last;             /* 0x02 */
    unsigned int offset;             /* 0x04 */
}; /* 0x08 */

/* struct GRIDENTRY, one grid cell: its object-list byte offset in the
 * low 22 bits, its object count in the high 10. */
struct GRIDENTRY {
    unsigned int count_offset;       /* 0x00 */
}; /* 0x04 */

#endif
