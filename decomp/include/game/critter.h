/* code\game\critter.c: the critter data file structs. Types from shell3D.pdb. */
#ifndef GAME_CRITTER_H
#define GAME_CRITTER_H

#include "shared/gdl_int.h"
#include "shared/objgrp.h"

struct atreelist;
struct mbnode;
struct atreeheader;

/* A critter file is a WAD whose entries are arrays of the structs below, used
 * in place. crit_desc, crit_addanim and crit_type have pointer slots the game
 * fills at run time; on 64-bit builds those don't fit, so CritterInitHeader
 * (critter.c) gives the header host copies of those three arrays and the
 * rest stay in the file. */

struct crit_desc {
    char name[16];                   /* 0x00 */
    char prefix[16];                 /* 0x10 */
    short etype;                     /* 0x20 */
    short model;                     /* 0x22 */
    short loaded;                    /* 0x24 */
    short didcount;                  /* 0x26 */
    struct atreelist *atreelist;     /* 0x28 */
    unsigned int dummy1;             /* 0x2C */
}; /* 0x30 */

struct crit_addanim {
    short type;                      /* 0x00, the PDB's addtoidx */
    short flags;                     /* 0x02 */
    struct atreeheader *atreehdr;    /* 0x04, set by the loader */
    struct crit_addanim *next;       /* 0x08 */
    unsigned int dummy1;             /* 0x0C */
    char desc[8];                    /* 0x10 */
    char node[8];                    /* 0x18 */
    float offset[3];                 /* 0x20 */
    float dummy2;                    /* 0x2C */
}; /* 0x30 */

struct crit_move {
    int type;                        /* 0x00 */
    unsigned int flags;              /* 0x04 */
    int priority;                    /* 0x08 */
    short seqidx;                    /* 0x0C */
    short nodeidx;                   /* 0x0E */
    char name[16];                   /* 0x10 */
    char anim[16];                   /* 0x20 */
    char colnode[16];                /* 0x30 */
    int actionframe;                 /* 0x40 */
    int actionframe2;                /* 0x44 */
    short damageidx;                 /* 0x48 */
    short damageidx2;                /* 0x4A */
    float delay;                     /* 0x4C */
    short endframe;                  /* 0x50 */
    short endframe2;                 /* 0x52 */
    short nextidx;                   /* 0x54 */
    short interrupt;                 /* 0x56 */
    short movefx;                    /* 0x58 */
    short fxframe;                   /* 0x5A */
    short movefx2;                   /* 0x5C */
    short fxframe2;                  /* 0x5E */
    float vis[8];                    /* 0x60 */
    float interval;                  /* 0x80 */
    float speed;                     /* 0x84 */
    float turn;                      /* 0x88 */
    float holdtime;                  /* 0x8C */
}; /* 0x90 */


struct crit_colnode {
    char node[16];                   /* 0x00 */
    short flags;                     /* 0x10 */
    short destroyidx;                /* 0x12 */
    short nodeidx;                   /* 0x14 */
    short zmod;                      /* 0x16 */
    float maxdist;                   /* 0x18 */
    float priority;                  /* 0x1C */
    float offset[3];                 /* 0x20 */
    float rad;                       /* 0x2C */
    char flashnode[16];              /* 0x30 */
    float damagemul;                 /* 0x40 */
    float maxdamage;                 /* 0x44 */
    float dummy1;                    /* 0x48 */
    float dummy2;                    /* 0x4C */
}; /* 0x50 */

struct crit_damage {
    short type;                      /* 0x00 */
    short flags;                     /* 0x02 */
    int dmgtype;                     /* 0x04 */
    float f[14];                     /* 0x08 */
    short fxidx;                     /* 0x40 */
    short hitfxidx;                  /* 0x42 */
    short loopfxidx;                 /* 0x44 */
    short endfxidx;                  /* 0x46 */
    float dyaw;                      /* 0x48 */
    float dummy2;                    /* 0x4C */
}; /* 0x50 */

struct crit_sfx {
    int flags;                       /* 0x00 */
    int nextfxidx;                   /* 0x04 */
    int sfxidx;                      /* 0x08 */
    int sndidx;                      /* 0x0C */
    char fxdesc[16];                 /* 0x10 */
    char snddesc[16];                /* 0x20 */
    float offset[3];                 /* 0x30 */
    float maxlen;                    /* 0x3C */
    float rate;                      /* 0x40 */
    short zmod;                      /* 0x44 */
    short alphamod;                  /* 0x46 */
    unsigned int color;              /* 0x48 */
    float scale;                     /* 0x4C */
}; /* 0x50 */

struct crit_vis {
    float min;                       /* 0x00 */
    float max;                       /* 0x04 */
    float ang;                       /* 0x08 */
    float arc;                       /* 0x0C */
    float dif_min;                   /* 0x10 */
    float dif_max;                   /* 0x14 */
    float maxrad;                    /* 0x18 */
    float maxdy;                     /* 0x1C */
}; /* 0x20 */

struct crit_pattern {
    char name[16];                   /* 0x00 */
    short flags;                     /* 0x10 */
    short priority;                  /* 0x12 */
    float interval;                  /* 0x14 */
    float dummy1;                    /* 0x18 */
    float dummy2;                    /* 0x1C */
    short moveidx[8];                /* 0x20 */
    struct crit_vis vis;             /* 0x30 */
}; /* 0x50 */

struct crit_type {
    char suffix[16];                /* 0x00 */
    char rootnode[16];               /* 0x10 */
    char headnode[16];               /* 0x20 */
    char eyenode[16];                /* 0x30 */
    char noskinfxnode[16];           /* 0x40 */
    short descidx;                   /* 0x50 */
    short subtype;                   /* 0x52 */
    char level;                      /* 0x54 */
    char ai;                         /* 0x55 */
    short headidx;                   /* 0x56 */
    short eyeidx;                    /* 0x58 */
    short noskinfxidx;               /* 0x5A */
    int flags;                       /* 0x5C */
    float maxheadyaw;                /* 0x60 */
    float maxeyeyaw;                 /* 0x64 */
    float maxheadpitch;              /* 0x68 */
    float maxeyepitch;               /* 0x6C */
    float initheadpitch;             /* 0x70 */
    float initeyepitch;              /* 0x74 */
    float hht;                       /* 0x78 */
    float rad;                       /* 0x7C */
    struct crit_vis vis;             /* 0x80 */
    float movecenter[3];             /* 0xA0 */
    float moverad;                   /* 0xAC */
    float y_offset;                  /* 0xB0 */
    float y_attn;                    /* 0xB4 */
    float fight;                     /* 0xB8 */
    float armor;                     /* 0xBC */
    float coll[3];                   /* 0xC0 */
    float maxyaw;                    /* 0xCC */
    float keydest[3];                /* 0xD0 */
    float coinarc;                   /* 0xDC */
    unsigned int resist;             /* 0xE0 */
    float health;                    /* 0xE4 */
    float base_exp;                  /* 0xE8 */
    float activedist;                /* 0xEC */
    float tgtdamage;                 /* 0xF0 */
    short hit1fxidx;                 /* 0xF4 */
    short hit2fxidx;                 /* 0xF6 */
    short meternpieces;              /* 0xF8 */
    short meterwidth;                /* 0xFA */
    short meterbordl;                /* 0xFC */
    short meterbordr;                /* 0xFE */
    float meterdelta[3];             /* 0x100 */
    unsigned int dummy1;             /* 0x10C */
    short nmoves;                    /* 0x110 */
    short moveidx;                   /* 0x112 */
    short npatterns;                 /* 0x114 */
    short patternidx;                /* 0x116 */
    short ncolnodes;                 /* 0x118 */
    short colnodeidx;                /* 0x11A */
    short childtype;                 /* 0x11C */
    short parenttype;                /* 0x11E */
    struct crit_desc *desc;          /* 0x120 */
    struct crit_move *moves;         /* 0x124 */
    struct crit_pattern *patterns;   /* 0x128 */
    struct crit_colnode *colnodes;   /* 0x12C */
    struct crit_header *header;      /* 0x130 */
    struct crit_addanim *addanim;    /* 0x134 */
    struct atreeheader *atreehdr;    /* 0x138 */
    unsigned int dummy2;             /* 0x13C */
}; /* 0x140 */

struct crit_header {
    int initialized;                 /* 0x00 */
#if GDL_PTR32
    char wad[12];                    /* 0x04, struct WAD */
#else
    void *wad[3];                    /* struct WAD, with 8-byte pointers */
#endif
    int ncrittypes;                  /* 0x10 */
    struct crit_type *crittypes;     /* 0x14 */
    int ncritdesc;                   /* 0x18 */
    struct crit_desc *critdesc;      /* 0x1C */
    int naddanim;                    /* 0x20 */
    struct crit_addanim *addanim;    /* 0x24 */
    int nmoves;                      /* 0x28 */
    struct crit_move *moves;         /* 0x2C */
    int npatterns;                   /* 0x30 */
    struct crit_pattern *patterns;   /* 0x34 */
    int ncolnodes;                   /* 0x38 */
    struct crit_colnode *colnodes;   /* 0x3C */
    int ndamage;                     /* 0x40 */
    struct crit_damage *damage;      /* 0x44 */
    int nsfx;                        /* 0x48 */
    struct crit_sfx *sfx;            /* 0x4C */
}; /* 0x50 */

/* A critter in play (PDB struct crit_inst, 0xAE0 bytes on the Xbox). The
 * game allocates these, so pointer fields may widen on 64-bit builds; the
 * offsets in the comments hold on 32-bit builds only, and are checked there
 * below. */
struct item;
struct LOOKOUT;

struct crit_target {
    int pidx;                        /* 0x00 */
    float dp;                        /* 0x04 */
    float dist;                      /* 0x08 */
    float testdist;                  /* 0x0C */
    float invanger;                  /* 0x10 */
    float dpos[4];                   /* 0x14 */
}; /* 0x24 */

/* PDB __unnamed, crit_inst's playerDamage rows (fields unnamed here). */
struct crit_pdamage {
    float f[4];                      /* 0x00 */
}; /* 0x10 */

/* An added anim tree (PDB struct crit_animinst, 0x54 bytes on the Xbox):
 * the pool is CritterAnimInsts, chained from crit_inst.addaniminst. */
struct crit_animinst {
    struct atree atree;              /* 0x00 */
    struct mbnode *root;             /* 0x48 */
    int seqblockidx;                 /* 0x4C */
    struct crit_animinst *next;      /* 0x50 */
}; /* 0x54 */

struct crit_colnode_inst {
    struct crit_colnode *colnode;    /* 0x00 */
    struct mbnode *mbnode;           /* 0x04 */
    struct mbnode *flashnode;        /* 0x08 */
    float worldmat[4][4];            /* 0x0C */
    struct mbnode *dmgdbgnode;       /* 0x4C */
    int flashwhite;                  /* 0x50 */
    float maxdamage;                 /* 0x54 */
    float damage;                    /* 0x58 */
}; /* 0x5C */

struct crit_inst {
    short index;                     /* 0x00 */
    short id;                        /* 0x02 */
    struct crit_type *type;          /* 0x04 */
    int state;                       /* 0x08 enum CRIT_STATE */
    struct OBJGRP objgrp;            /* 0x0C */
    struct atree atree;              /* 0x74 */
    struct crit_animinst *addaniminst; /* 0xBC */
    struct mbnode *root;             /* 0xC0 */
    struct mbnode *shadow;           /* 0xC4 */
    struct mbnode *headnode;         /* 0xC8 */
    struct mbnode *eyenode;          /* 0xCC */
    struct mbnode *movenode;         /* 0xD0 */
    struct mbnode *dmgdbgnode;       /* 0xD4 */
    struct mbnode *coldbgnode;       /* 0xD8 */
    struct mbnode *noskinfxnode;     /* 0xDC */
    struct skinfx skinfx;            /* 0xE0 */
    float inityaw;                   /* 0xF8 */
    float curyaw;                    /* 0xFC */
    float headyaw;                   /* 0x100 */
    float eyeyaw;                    /* 0x104 */
    float headpitch;                 /* 0x108 */
    float eyepitch;                  /* 0x10C */
    float difficulty;                /* 0x110 */
    float invdifficulty;             /* 0x114 */
    short move;                      /* 0x118 */
    short dmove;                     /* 0x11A */
    short pattern;                   /* 0x11C */
    short dpattern;                  /* 0x11E */
    short patidx;                    /* 0x120 */
    short didtrans;                  /* 0x122 */
    short tgtpidx;                   /* 0x124 */
    short dtgtpidx;                  /* 0x126 */
    short grabpidx;                  /* 0x128 */
    short ntargets;                  /* 0x12A */
    struct crit_target targets[4];   /* 0x12C */
    struct crit_pdamage playerDamage[4]; /* 0x1BC */
    float tgtpos[4];                 /* 0x1FC */
    short didaction;                 /* 0x20C */
    short didfx;                     /* 0x20E */
    unsigned int seqblockidx;        /* 0x210 */
    float holdtime;                  /* 0x214 */
    float movetime[64];              /* 0x218 */
    float patterntime[32];           /* 0x318 */
    float nodemat[4][4];             /* 0x398 */
    float initmat[4][4];             /* 0x3D8 */
    float initpos[4];                /* 0x418 */
    float prevpos[4];                /* 0x428 */
    float floorpos[4];               /* 0x438 */
    int hitwall;                     /* 0x448 */
    short meteridx;                  /* 0x44C */
    char nkids;                      /* 0x44E */
    char activekids;                 /* 0x44F */
    struct atree geometer;           /* 0x450 */
    struct mbnode *geometer_bar;     /* 0x498 */
    float movecenter[4];             /* 0x49C */
    float moverad;                   /* 0x4AC */
    float health;                    /* 0x4B0 */
    float dmgtaken;                  /* 0x4B4 */
    int dmgtype;                     /* 0x4B8 */
    float dmgdir[4];                 /* 0x4BC */
    float kbvel[4];                  /* 0x4CC */
    float dmgtime;                   /* 0x4DC */
    short fxhitidx[4];               /* 0x4E0 */
    float fxhittime[4];              /* 0x4E8 */
    struct crit_colnode_inst colnodes[16]; /* 0x4F8 */
    short hitnodeidx;                /* 0xAB8 */
    short killfxidx;                 /* 0xABA */
    short flashwhite;                /* 0xABC */
    short addambient;                /* 0xABE */
    int freezetex;                   /* 0xAC0 */
    short freezetime;                /* 0xAC4 */
    short blindtime;                 /* 0xAC6 */
    float maxfballtime;              /* 0xAC8 */
    struct item *gotitem;            /* 0xACC */
    float visrad;                    /* 0xAD0 */
    struct LOOKOUT *waypoint;        /* 0xAD4 */
    struct crit_inst *child;         /* 0xAD8 */
    struct crit_inst *parent;        /* 0xADC */
}; /* 0xAE0 */

/* The sixteen instances (src/common/CritterInsts.c). Index them as an
 * array: the stride is 0xAE0 only on 32-bit builds. */
extern struct crit_inst CritterInsts[16];

/* The added anim tree pool (PDB CritterAnimInsts; one entry on the Xbox,
 * src/common/SafeRockItemIdx.c), typed so 64-bit builds size it for their
 * wider entries. */
#define CritterAnimInsts lbl_00BEACE0
#define CRIT_MAX_ANIMINSTS 1
extern struct crit_animinst CritterAnimInsts[CRIT_MAX_ANIMINSTS];

#if GDL_PTR32
#include <stddef.h>
typedef char crit_animinst_size_check[sizeof(struct crit_animinst) == 0x54 ? 1 : -1];
typedef char crit_target_size_check[sizeof(struct crit_target) == 0x24 ? 1 : -1];
typedef char crit_colnode_inst_size_check[sizeof(struct crit_colnode_inst) == 0x5C ? 1 : -1];
typedef char crit_inst_size_check[sizeof(struct crit_inst) == 0xAE0 ? 1 : -1];
typedef char crit_inst_atree_check[offsetof(struct crit_inst, atree) == 0x74 ? 1 : -1];
typedef char crit_inst_skinfx_check[offsetof(struct crit_inst, skinfx) == 0xE0 ? 1 : -1];
typedef char crit_inst_initpos_check[offsetof(struct crit_inst, initpos) == 0x418 ? 1 : -1];
typedef char crit_inst_geometer_check[offsetof(struct crit_inst, geometer) == 0x450 ? 1 : -1];
typedef char crit_inst_health_check[offsetof(struct crit_inst, health) == 0x4B0 ? 1 : -1];
typedef char crit_inst_colnodes_check[offsetof(struct crit_inst, colnodes) == 0x4F8 ? 1 : -1];
typedef char crit_inst_freezetime_check[offsetof(struct crit_inst, freezetime) == 0xAC4 ? 1 : -1];
typedef char crit_inst_gotitem_check[offsetof(struct crit_inst, gotitem) == 0xACC ? 1 : -1];
typedef char crit_inst_parent_check[offsetof(struct crit_inst, parent) == 0xADC ? 1 : -1];
#endif

/* The file layouts, and the parts before the first pointer, which are the
 * same in the host structs (critter.c copies them). */
#define CRIT_DESC_DISC 0x30
#define CRIT_ADDANIM_DISC 0x30
#define CRIT_TYPE_DISC 0x140
typedef char crit_desc_size_check[(!GDL_PTR32 || sizeof(struct crit_desc) == CRIT_DESC_DISC) ? 1 : -1];
typedef char crit_addanim_size_check[(!GDL_PTR32 || sizeof(struct crit_addanim) == CRIT_ADDANIM_DISC) ? 1 : -1];
typedef char crit_type_size_check[(!GDL_PTR32 || sizeof(struct crit_type) == CRIT_TYPE_DISC) ? 1 : -1];
typedef char crit_header_size_check[(!GDL_PTR32 || sizeof(struct crit_header) == 0x50) ? 1 : -1];
#if !GDL_PTR32
#include <stddef.h>
typedef char crit_desc_plain_check[offsetof(struct crit_desc, atreelist) == 0x28 ? 1 : -1];
typedef char crit_addanim_plain_check[offsetof(struct crit_addanim, atreehdr) >= 0x04 ? 1 : -1];
typedef char crit_type_plain_check[offsetof(struct crit_type, desc) == 0x120 ? 1 : -1];
#endif

#endif
