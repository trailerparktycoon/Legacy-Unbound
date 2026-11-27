// code\mb\mb_blit.cpp, MBBlitSetCrop (between the parked MBBlitGetPos and MBBlitSetTex).
extern "C" {
#include "shared/mb_node.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"
}

#undef Errorf
#define Errorf ((void (*)(...))AudioEndGame)

// A temp quad's slot; the PDB has no type for TempQuadList (0x24 bytes per
// entry), though the code writes a blitinst through it.
struct tempquad { unsigned int w[9]; };

extern "C" {
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
// Called with the texture index only in this file.
ROMTEX *MBGetRomTexture(unsigned int texidx);

extern float unitmat[4][4];
extern int MBKeepTempBlits;
extern int DidTempBlits;
extern int DidTempQuads;
extern int NumTempQuads;
extern int NumTempBlits;
extern int NumBlitInsts;
extern blitinst BlitInstanceList[0x180];
extern tempquad TempQuadList[0x100];
extern struct mbnode *MBBlitFirstNode;
extern struct mbnode *MBBlitDefaultNode;
extern struct mbnode *MBBlitLastNode;

extern char lbl_0012CA60[];
extern char lbl_0012CA8C[];
}

extern "C" void MBBlitSetCrop(blitinst *blit, float left, float right, float top, float bot)
{
    ROMTEX *rt = MBGetRomTexture(blit->tex_idx);
    unsigned int flags = blit->flags;
    float tex_width, tex_height;

    short t;

    if (flags & 0x20) {
        t = (short)left;
        left = right;
        right = t;
    }
    if (flags & 0x80) {
        t = (short)top;
        top = bot;
        bot = t;
    }
    tex_width = rt->Width;
    tex_height = rt->Height;
    if (left >= 0.0f)
        blit->s_left = left * tex_width * 16.0 + 0.5;
    if (right >= 0.0f)
        blit->s_right = tex_width * right * 16.0 + 0.5;
    if (top >= 0.0f)
        blit->t_top = tex_height * top * 16.0 + 0.5;
    if (bot >= 0.0f)
        blit->t_bot = tex_height * bot * 16.0 + 0.5;
}
