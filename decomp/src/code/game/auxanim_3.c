/* code\game\auxanim.c, a third run: InitTexMod to InitPsysData
 * (0x1ACF0-0x1B020), with the file's .bss (0x133A60-0x133C20) as statics;
 * statics.txt exports them for auxanim.c and the asm. A real static
 * texmod_scrollidx lets cl keep it in a register across the ROMTEX stores. */
#include "shared/gdl_static.h"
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

GDL_STATIC int special_texmod_num = 0;
GDL_STATIC int texmod_scrollidx = 0;
GDL_STATIC struct texmod special_texmods[5] = {0};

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

void InitTexMod(struct texmod *texmod, int model)
{
    int texidx;
    int src;
    int idx;
    ROMTEX *tex;
    if (texmod->sourceidx == -4 || texmod->sourceidx == -5)
        texmod->texidx = 0;
    if (texmod->texidx >= 0)
        texidx = (texmod->texidx & 0xFFFF) | (model << 16);
    else
        texidx = MBOX_FindTexture_Sub(texmod->name, 0, model, model, 1);
    if (!texidx) {
        ((void (*)())AudioEndGame)(lbl_00118AE0, texmod->name, texmod->sourcename);
        texmod->texidx = -1;
        return;
    }
    texmod->texidx = texidx;
    if (texmod->sourceidx < 0) {
        switch (texmod->sourceidx) {
        case -6:
            MBGetRomTexture(texidx);
            MBOX_FindTexture(texmod->sourcename, 0);
            break;
        case -1:
            src = MBOX_FindTexture(texmod->sourcename, 0);
            MBCopyTexture(src, texidx);
            texmod->sourceidx = src;
            break;
        case -3:
        case -2:
            if (texmod->atree == -1) {
                tex = MBGetRomTexture(texidx);
                if (tex->Flags & 0x40) {
                    texmod->seqidx = tex->TexShiftIdx;
                } else {
                    if (texmod_scrollidx >= 0x40) {
                        ((void (*)())AudioEndGame)(lbl_00118B04, texmod_scrollidx);
                    } else {
                        idx = texmod_scrollidx++;
                        tex->TexShiftIdx = idx;
                        tex->Flags |= 0x40;
                        MB_tex_shift_tex[idx].uadd = 0.0f;
                        MB_tex_shift_tex[idx].vadd = 0.0f;
                        MB_tex_shift_tex[idx].uscale = 1.0f;
                        MB_tex_shift_tex[idx].vscale = 1.0f;
                        texmod->seqidx = idx;
                    }
                }
            }
            break;
        case -5:
        case -4:
            break;
        }
    } else {
        if (!(texmod->sourceidx & 0xFFFF0000))
            texmod->sourceidx = (texmod->sourceidx & 0xFFFF) | (model << 16);
        MBSetRomTexture(texidx, MBGetRomTexture(texmod->sourceidx));
    }
}

int AddSpecialTexmod(int dstmodel, char *dest, int srcmodel, char *source, int nframes, int rate)
{
    int i;
    struct texmod *t;
    for (i = 0; i < special_texmod_num; i++) {
        if (special_texmods[i].texidx < 0)
            break;
    }
    if (i >= special_texmod_num) {
        if (special_texmod_num >= 5) {
            ((void (*)())AudioEndGame)(lbl_00118B20, special_texmod_num);
            return -1;
        }
        i = special_texmod_num++;
    }
    t = &special_texmods[i];
    t->texidx = MBOX_FindTexture_Sub(dest, 0, dstmodel, dstmodel, 1);
    t->sourceidx = MBOX_FindTexture_Sub(source, 0, srcmodel, srcmodel, 1);
    t->nframes = nframes;
    t->rate = rate;
    t->startframe = 0;
    t->frame = 0;
    return i;
}

void DelSpecialTexmod(int idx)
{
    if (idx >= 0 && idx < special_texmod_num)
        special_texmods[idx].texidx = -1;
}

void DoSpecialTexmods(void)
{
    int i, texidx;
    struct texmod *t;
    for (i = 0; i < special_texmod_num; i++) {
        t = &special_texmods[i];
        if (t->rate <= 0 || AFrame % t->rate == 0) {
            texidx = t->texidx;
            if (texidx >= 0)
                MBSetRomTexture(texidx, MBGetRomTexture(t->sourceidx + t->frame));
            if (++t->frame >= t->nframes)
                t->frame = 0;
        }
    }
}

void *InitPsysData(struct mbnode *parent, struct WORLDPSYS *wpsys, float *e_dir)
{
    float Tmp_e_dir[3];
    void *psys;
    Tmp_e_dir[0] = e_dir[0];
    Tmp_e_dir[1] = e_dir[1];
    Tmp_e_dir[2] = e_dir[2];
    psys = MBNewWorldPsys(0, parent, wpsys, 1, 0, Tmp_e_dir);
    parent->flags |= 1;
    return psys;
}
