/* code\game\view.c, seventh unit: DispAnimMenu1 and DispAnimMenu2
 * (0x8ADF0-0x8AF2E), the animation pickers' lists. TextureMenu before
 * them is parked, drafted below under `#if 0`. */

#include <string.h>
#include "shared/mb_model.h"
#include "mb/pb_global.h"
#include "mb/pb_modules.h"
#include "game/view.h"

extern int lbl_0012BBCC;
extern int animseqidx;

#if 0
/* Parked: TextureMenu differs from the target in register and stack-slot
 * allocation. The target keeps the pbg pointer, the texture pick and the
 * list counter in stack slots, and its inlined MenuModD for the model
 * pick holds the zero in ebp and delay in ecx where this puts them in
 * other registers; the frame comes out 0x44 instead of 0x50. The control
 * flow and calls match. The target inlines the first MenuModD (the model
 * pick) and calls the other two; writing the first out by hand, as below,
 * reproduces that.
 * Tried in view-15: char buf[0x40] with px scoped to the GetPos block
 * puts the spilled x, g and tex in the target's slots (the frame comes
 * out 0x4c, 0x50 with buf[0x44]), but the inlined model pick still loads
 * inputdelay into eax where the target uses ecx, and the output stays
 * 1536 bytes against 1513. Taking the model info through a pointer, or
 * dropping the m local, only swaps the zero registers or grows it. */
int printf(const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
void MBSetBGColor(int r, int g, int b);
char *MBOX_GetTextureName(int packed);
int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err);
struct blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y, int width, int height);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);
void MBBlitSetFlags(struct blitinst *blit, int mask, int flags);
int MBBlitGetFlags(struct blitinst *blit);
void MBBlitSetTex(struct blitinst *blit, int tex, int frame);
void MBBlitGetPos(struct blitinst *blit, int *x, int *y, float *z);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
struct blitinst *MBRemoveBlit(struct blitinst *blit);
void MBSetTexMipK(int k);
int text_set_color(int color);
void xyechof(int x, int y, const char *fmt, ...);

extern struct mbnode *MBBlitFirstNode;
extern struct mbnode *MBBlitLastNode;
extern unsigned int bg_colors[9][3];
extern unsigned int bg_colors32[9];
extern unsigned int last_seealpha;
extern int tex_poly_mode;
extern int objanimidx;
extern unsigned int view_edges[4];
extern short screen[6][8];
extern short lbl_0012BD40[6][2];
extern int lbl_0012BBC8;
extern char lbl_0012BE80[];
extern char lbl_0012BE8C[];
extern char lbl_0012BE94[];
extern char lbl_0012BE9C[];
extern char lbl_0012BCC8[];

static int MenuModD(int val, int idx, int step, int min, int dir, int max)
{
    int up, down;

    if (inputdelay)
        return val;
    if (lbl_0012BBC8 && (view_levels[idx] & 0x100000))
        step *= 5;
    switch (dir) {
    case 1:
        down = 0x30;
        up = 0xc0;
        break;
    case 2:
        down = 0x8000000;
        up = 0x2000000;
        break;
    case 3:
        down = 0x4000000;
        up = 0x1000000;
        break;
    case 4:
        down = 0x400000;
        up = 0x800000;
        break;
    default:
        down = 3;
        up = 0xc;
        break;
    }
    if (up & view_levels[idx]) {
        val += step;
        inputdelay = nextdelay;
        if (val >= max)
            val = min;
    }
    if (down & view_levels[idx]) {
        val -= step;
        inputdelay = nextdelay;
        if (val < min)
            val = max - 1;
    }
    return val;
}

static void DispTexMenu(MODELHEADER *m, int model)
{
    int first, last, i;

    if (m->romtex_cnt < 0x26) {
        first = 0;
        last = m->romtex_cnt;
    } else {
        last = whichtex[whichmodel] + 0x13;
        if (last < 0x26)
            last = 0x26;
        if (last >= m->romtex_cnt)
            last = m->romtex_cnt;
        first = last - 0x26;
    }
    for (i = first; i < last; i++)
        xyechofc(i == whichtex[whichmodel] ? 0xFFFF00 : 0xFFFFFF, 1, 3 + i - first, lbl_0012BCC8, i,
                 MBOX_GetTextureName(model << 16 | (i & 0xffff)));
}

/* The texture picker: pad picks model and texture, shows the pick and its
 * list, and returns 1 when the user leaves. */
int TextureMenu(void)
{
    PBGLOBAL *g;
    MODELHEADER *m;
    ROMTEX *tex;
    char buf[0x30];
    int x, px, i, prev, model, color, t;

    g = pbg;
    x = 0;
    tex = 0;
    if (!view_bgblit) {
        t = MBOX_FindTexture_Err(lbl_0012BE80, 0, 1);
        view_bgblit = MBNewBlit(MBBlitFirstNode, t, 0, 0, 0x200, 0x180);
        MBBlitSetZ(view_bgblit, -1.0f);
    }
    if (view_bgblit)
        MBBlitSetColor(view_bgblit, bg_colors32[bgcolor]);
    if (last_seealpha)
        ((ROMTEX *)last_seealpha)->Flags &= ~2;
    if (tex_poly_mode >= 2) {
        if (!view_mipblits[0]) {
            MBSetTexMipK(0);
            for (i = 0; i < 6; i++) {
                view_mipblits[i] = MBNewBlit(MBBlitLastNode, 0, screen[i][0], screen[i][1], lbl_0012BD40[i][0],
                                             lbl_0012BD40[i][1]);
                MBBlitSetFlags(view_mipblits[i], -1, 0x1000200);
            }
        }
        if (view_blit) {
            MBRemoveBlit(view_blit);
            view_blit = 0;
        }
    } else {
        if (!view_blit) {
            view_blit = MBNewBlit(MBBlitLastNode, 0, 0x100, 0x40, -2, -2);
            MBBlitSetFlags(view_blit, -1, 0x1000000);
            bgcolor = 0;
        }
        if (view_mipblits[0]) {
            for (i = 0; i < 6; i++)
                MBRemoveBlit(view_mipblits[i]);
            view_mipblits[0] = 0;
        }
    }
    MBSetBGColor(bg_colors[bgcolor][0], bg_colors[bgcolor][1], bg_colors[bgcolor][2]);
    model = whichmodel;
    if (!inputdelay) {
        int step = 1;
        if (lbl_0012BBC8 && (view_levels[0] & 0x100000))
            step = 5;
        if (view_levels[0] & 0xc) {
            model += step;
            inputdelay = nextdelay;
            if (model >= mbmodels)
                model = 0;
        }
        if (view_levels[0] & 3) {
            model -= step;
            inputdelay = nextdelay;
            if (model < 0)
                model = mbmodels - 1;
        }
    }
    m = g->model_p->info[model].header;
    prev = whichtex[model];
    whichmodel = model;
    if (!g->model_p->info[model].unready) {
        whichtex[model] = MenuModD(prev, 0, 1, 0, 1, m->romtex_cnt);
        whichtex[model] = MenuModD(whichtex[model], 0, 10, 0, 4, m->romtex_cnt);
        if (whichtex[model] != prev) {
            printf(lbl_0012BE8C, MBOX_GetTextureName(model << 16 | (whichtex[model] & 0xffff)));
            objanimidx = 0;
        }
        if (tex_poly_mode >= 2) {
            for (i = 0; i < 6; i++)
                MBBlitSetTex(view_mipblits[i], whichmodel << 16 | (whichtex[whichmodel] & 0xffff), 0);
        } else if (view_blit) {
            MBBlitSetTex(view_blit, whichmodel << 16 | (whichtex[whichmodel] & 0xffff), 0);
        }
    }
    for (i = 0; i < mbmodels; i++) {
        sprintf(buf, lbl_0012BE94, i);
        xyechofc(i == whichmodel ? 0xFFFF00 : 0xFFFFFF, x, 2, buf);
        x += 4;
    }
    if (m->ModelName[0])
        xyechofc(0xFFFF00, 0x3d - strlen(m->ModelName), 3, m->ModelName);
    if (!g->model_p->info[whichmodel].unready) {
        DispTexMenu(m, whichmodel);
        color = text_set_color(0xFFFFFF);
        if (m->romtex_cnt > 0) {
#if GDL_PTR32
            tex = (ROMTEX *)((char *)m->romtexs + whichtex[whichmodel] * 0x40);
#else
            /* ROMTEX holds pointers: wider than 0x40 on 64-bit builds. */
            tex = (ROMTEX *)m->romtexs + whichtex[whichmodel];
#endif
            if (tex && last_seealpha) {
                text_set_color(0xFF0000);
                xyechof(0x1e, 0x2b, lbl_0012BE9C);
            }
            text_set_color(color);
        } else {
            text_set_color(color);
            tex = 0;
        }
    }
    if (view_blit) {
        MBBlitGetPos(view_blit, &px, &x, 0);
        if (view_levels[1] & 3)
            px--;
        if (view_levels[1] & 0xc)
            px++;
        if (view_levels[1] & 0x30)
            x++;
        if (view_levels[1] & 0xc0)
            x--;
        MBBlitSetPos(view_blit, px, x, -1.0f);
    }
    if (view_levels[0] & 0x1000000) {
        if (tex_poly_mode == 1)
            tex_poly_mode = 2;
        else if (tex_poly_mode == 3)
            tex_poly_mode = 0;
    } else {
        if (tex_poly_mode == 0)
            tex_poly_mode = 1;
        else if (tex_poly_mode == 2)
            tex_poly_mode = 3;
    }
    if ((view_edges[1] & 0x4000000) && view_blit)
        MBBlitSetFlags(view_blit, -1, MBBlitGetFlags(view_blit) ^ 0x100);
    if (view_edges[1] & 0x2000000)
        last_seealpha = last_seealpha ? 0 : (unsigned int)tex;
    if (view_levels[0] & 0x8000000) {
        MBTreeInit();
        view_blit = 0;
        view_bgblit = 0;
        view_polys[0] = 0;
        view_mipblits[0] = 0;
        last_seealpha = 0;
        return 1;
    }
    if (last_seealpha) {
        tex->Flags |= 2;
        last_seealpha = (unsigned int)tex;
    }
    return 0;
}

#endif

struct animlist1 {
    short count;
    char *names;    /* 0x24 bytes each */
};

struct animlist2 {
    char *names;    /* 0x30 bytes each */
    int pad[4];
    int count;
};

/* Lists the atree names, a window of 38 around the pick. */
void DispAnimMenu1(struct animlist1 *a)
{
    int first, last, i, cnt;

    cnt = a->count;
    if (cnt < 0x26) {
        first = 0;
        last = cnt;
    } else {
        last = whichatree[lbl_0012BBCC] + 0x13;
        if (last < 0x26)
            last = 0x26;
        if (last >= cnt)
            last = cnt;
        first = last - 0x26;
    }
    if (a->names && first < last) {
        for (i = first; i < last; i++) {
            if (i == whichatree[lbl_0012BBCC])
                xyechofc(0xFFFF00, 1, 3 + i - first, a->names + i * 0x24);
            else
                xyechofc(0xFFFFFF, 1, 3 + i - first, a->names + i * 0x24);
        }
    }
}

/* Lists the animation sequence names, a window of 38 around the pick. */
void DispAnimMenu2(struct animlist2 *a)
{
    int first, last, i;

    if (a->count < 0x26) {
        first = 0;
        last = a->count;
    } else {
        last = animseqidx + 0x13;
        if (last < 0x26)
            last = 0x26;
        if (last >= a->count)
            last = a->count;
        first = last - 0x26;
    }
    for (i = first; i < last; i++) {
        if (i == animseqidx)
            xyechofc(0xFFFF00, 0x12, 3 + i - first, a->names + i * 0x30);
        else
            xyechofc(0xFFFFFF, 0x12, 3 + i - first, a->names + i * 0x30);
    }
}
