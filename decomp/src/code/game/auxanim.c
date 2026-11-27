/* code\game\auxanim.c: InitOAnimList to ResetTexmods (0x1A700-0x1A830). */
#include "shared/mb_node.h"
#include "shared/mb_model.h"

struct objanim {
    char mbdesc[32];   /* 0x00 */
    int mbidx;         /* 0x20 */
    short nframes;     /* 0x24 */
    short startframe;  /* 0x26 */
}; /* 0x28 */

struct objanimheader {
    int oanims;        /* 0x00: offset of the objanim array from the header */
    int numoanims;     /* 0x04 */
};

#ifndef GAME_TEXMOD_DEFINED
#define GAME_TEXMOD_DEFINED
struct texmod {
    short atree;          /* 0x00 */
    short seqidx;         /* 0x02 */
    char name[32];        /* 0x04 */
    char sourcename[32];  /* 0x24 */
    int texidx;           /* 0x44 */
    int sourceidx;        /* 0x48 */
    short nframes;        /* 0x4C */
    short startframe;     /* 0x4E */
    int rate;             /* 0x50 */
    int frame;            /* 0x54 */
}; /* 0x58 */
#endif

struct ROMTEXSHIFT {
    float uscale;
    float uadd;
    float vscale;
    float vadd;
};

struct WORLDPSYS;

/* auxanim.c file statics, defined in auxanim_2.c (statics.txt). */
extern int special_texmod_num;
extern int texmod_scrollidx;
extern struct texmod special_texmods[5];

extern unsigned int AFrame;
extern struct ROMTEXSHIFT MB_tex_shift_tex[0x40];

extern char lbl_00118A8C[];
extern char lbl_00118AB4[];
extern char lbl_00118AE0[];
extern char lbl_00118B04[];
extern char lbl_00118B20[];

int abs(int n);
void AudioEndGame(void);
void FatalErrorC(char *fmt, int code);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
int MBOX_FindTexture_Sub(char *name, struct TEXDEF **tex, int mbidx_min, int mbidx_max, int err);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
void MBTreeSetFlags(struct mbnode *node, int flags, int mask);
void MBTreeClearFlags(struct mbnode *node, int flags, int mask);
void MBSetObject(struct mbnode *node, int idx);
void MBClearTexscroll(void);
void MBTreeSetUVScaleAdd(struct mbnode *node, float uscale, float uadd, float vscale, float vadd, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
ROMTEX *MBGetRomTexture(int idx);
void MBSetRomTexture(int idx, ROMTEX *tex);
void MBCopyTexture(unsigned int srcidx, unsigned int dstidx);
/* mb_particle.cpp. The name is a pointer: passed as an int 0, 64-bit
 * Windows set only the low half of its stack slot. */
void *MBNewWorldPsys(float (*mtx)[4], struct mbnode *parent, struct WORLDPSYS *wpsys,
                    int dynamic, char *name, float *dir);

void InitOAnimList(struct objanimheader *header, int model)
{
    struct objanim *o;
    int i;
    if (!header)
        FatalErrorC(lbl_00118A8C, 0x804060);
    o = (struct objanim *)((char *)header + header->oanims);
    for (i = 0; i < header->numoanims; i++, o++) {
        if (o->mbdesc[0]) {
            o->mbidx = MBOX_FindObject_Sub(o->mbdesc, model, model, -1);
            if (o->mbidx == -1)
                ((void (*)())AudioEndGame)(lbl_00118AB4, o->mbdesc, i);
        } else {
            o->mbidx = -1;
        }
    }
}

void DoObjAnimation(struct objanim *oanim, struct mbnode *node, int seq, int frame)
{
    struct objanim *o = &oanim[seq];
    int last, idx;
    if (o->mbidx < 0) {
        MBTreeSetFlags(node, 1, 0);
        return;
    }
    MBTreeClearFlags(node, 1, 0);
    last = o->startframe + o->nframes - 1;
    if (frame >= o->startframe && frame <= last)
        idx = o->mbidx - o->startframe + frame;
    else if (o->startframe == last)
        idx = o->mbidx;
    else
        idx = 0;
    MBSetObject(node, idx);
}

void ResetTexmods(void)
{
    texmod_scrollidx = 0;
    special_texmod_num = 0;
    MBClearTexscroll();
}
