/* code\game\view.c, ObjectMenu (0x8A280-0x8A75D): the object browser.
 * Non-matching (config/xbox/nonmatching.txt): the logic and calls are the
 * target's and the code fits the range exactly, but cl here stores
 * whichmodel before the second MenuModD call's register arguments instead
 * of after them, stores inputdelay before the step add in the inlined third
 * call, loads objdefs after the object index where the target loads it
 * first, increments objanimidx before loading the frame count, and copies
 * objpos[0] into the node with integer moves where the target goes through
 * the FPU (as in AnimMenu, view.14.c); the rest is register choice.
 * MenuModD is the PDB static of the fourth unit, repeated here so cl passes
 * its register arguments; objfix drops this copy. */

#include <string.h>
#include "shared/mb_model.h"
#include "mb/pb_global.h"
#include "mb/pb_modules.h"
#include "mb/mb_objects.h"
#include "game/view.h"

int printf(const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
void MBSetBGColor(int r, int g, int b);
void MBSetAmbient(float inten, float *color);
void MBAddLight(float *dir, float inten, float *color);
void MBWindowViewport(float left, float right, float top, float bottom);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, unsigned int flags);
int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err);
struct blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y, int width, int height);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
void MBSetObject(struct mbnode *node, int mbidx);
void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
void CreatePYRMatrix(float (*mat)[4], const float *pyr);
int text_set_color(int color);
void xyechof(int x, int y, const char *fmt, ...);
void DispObjMenu(MODELHEADER *mh);
void mod_objpos(void);

extern struct mbnode *MBBlitFirstNode;
extern unsigned __int64 AuxLevels;
extern float unitmat[4][4];
extern unsigned int bg_colors[9][3];
extern unsigned int bg_colors32[9];
extern int objanimidx;
extern unsigned int view_rep_edges[4];
extern int lbl_0012BBC8;
extern int lbl_0012BC24; /* lastmodel */
extern int lbl_0012BC28; /* lastobj */
extern char lbl_0012BC2C[];
extern char lbl_0012BC38[];
extern char lbl_0012BC44[];
extern char lbl_0012BC4C[];
extern char lbl_0012BC54[];
extern char lbl_0012BC5C[];
extern char lbl_0012BC98[];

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

/* Browses the models' objects: pad picks model and object, shows the pick
 * with its statistics, and returns 1 when the user leaves. */
int ObjectMenu(void)
{
    PBGLOBAL *g;
    MODELHEADER *m;
    ROMOBJECT *ro;
    struct mbnode *node;
    char desc[0x40];
    int x, i, prev, idx, color, mdl;

    g = pbg;
    x = 0;
    if (!objnode) {
        MBSetAmbient(0.8f, 0);
        MBAddLight(0, 1.0f, 0);
        MBWindowViewport(0.0f, 0.0f, 0.0f, 0.0f);
        objnode = MBOX_NewObject(lbl_0012BC2C, unitmat, 0, 0);
        bgcolor = 1;
        objanimidx = 0;
        i = MBOX_FindTexture_Err(lbl_0012BC38, 0, 1);
        view_bgblit = MBNewBlit(MBBlitFirstNode, i, 0, 0, 0x200, 0x180);
        MBBlitSetZ(view_bgblit, -1.0f);
    }
    MBSetBGColor(bg_colors[bgcolor][0], bg_colors[bgcolor][1], bg_colors[bgcolor][2]);
    if (view_bgblit)
        MBBlitSetColor(view_bgblit, bg_colors32[bgcolor]);
    mdl = MenuModD(whichmodel, 0, 1, 0, 0, mbmodels);
    m = g->model_p->info[mdl].header;
    prev = whichobject[mdl];
    whichmodel = mdl;
    whichobject[mdl] = MenuModD(prev, 0, 1, 0, 1, m->objdef_cnt);
    whichobject[mdl] = MenuModD(whichobject[mdl], 0, 10, 0, 4, m->objdef_cnt);
    if (whichobject[mdl] != prev) {
        printf(lbl_0012BC44, m->objdefs[whichobject[mdl]].name);
        objanimidx = 0;
    }
    idx = MBOX_FindObject_Sub(m->objdefs[whichobject[whichmodel]].name, whichmodel, whichmodel, 1) + objanimidx;
    if (whichmodel != lbl_0012BC24 || whichobject[whichmodel] != lbl_0012BC28) {
        lbl_0012BC24 = whichmodel;
        lbl_0012BC28 = whichobject[whichmodel];
    }
    MBSetObject(objnode, idx);
    if (AuxLevels & 1) {
        MBTreeSetAltTex(objnode, -2, TexWhite, 1);
        texwhiteon = 1;
    } else if (texwhiteon) {
        MBTreeSetAltTex(objnode, -1, 0, 1);
        texwhiteon = 0;
    }
    if (view_rep_edges[0] & 0x1000000) {
        if (++objanimidx > m->objdefs[whichobject[whichmodel]].nframes)
            objanimidx = 0;
    }
    mod_objpos();
    CreatePYRMatrix(objnode->mat, objpyr);
    node = objnode;
    node->mat[3][0] = objpos[0];
    node->mat[3][1] = objpos[1];
    node->mat[3][2] = objpos[2];
    for (i = 0; i < mbmodels; i++) {
        sprintf(desc, lbl_0012BC4C, i);
        xyechofc(i == whichmodel ? 0xFFFF00 : 0xFFFFFF, x, 2, desc);
        x += 4;
    }
    color = text_set_color(0xFFFFFF);
    if (m->ModelName[0])
        xyechofc(0xFFFF00, 0x39 - strlen(m->ModelName), 3, lbl_0012BC54, m->ModelName, whichmodel);
    ro = (ROMOBJECT *)objnode->data.p;
    xyechof(2, 0x2b, lbl_0012BC5C, ro->BndRad, ro->VertCount, ro->TriCount,
            objnode->index & 0xffff, ro->ObjDef ? ro->ObjDef - m->objdefs : -1, ro->IDnum);
    xyechof(2, 0x2c, lbl_0012BC98, objpos[0], objpos[1], objpos[2], objpyr[0], objpyr[1], objpyr[2]);
    text_set_color(color);
    DispObjMenu(m);
    if (view_levels[0] & 0x8000000) {
        MBTreeInit();
        objnode = 0;
        view_bgblit = 0;
        return 1;
    }
    return 0;
}
