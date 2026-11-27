/* code\game\view.c, AnimMenu (0x8AF30-0x8B6B1): the animation picker.
 * Non-matching (config/xbox/nonmatching.txt): the logic and calls are the
 * target's and the code fits the range exactly, but the target keeps 1 in
 * esi and 0 in ebp from the prologue on (cl here puts the 0 in ebx and uses
 * immediate 1s), so the list index, atree list and sequence index land in
 * other registers; cl also reassociates the frame step, f * (30.0 / rate),
 * into (f / rate) * 30.0. MenuModD is the PDB static of the fourth unit,
 * repeated here so cl passes its register arguments (cl inlines the first
 * call, as the target does); objfix drops this copy. */

#include <string.h>
#include "shared/mb_model.h"
#include "mb/pb_global.h"
#include "mb/pb_modules.h"
#include "game/atree.h"
#include "game/anim.h"
#include "game/view.h"

struct vec3 {
    float x, y, z;
};

struct atreeinfo {
    char name[32];                   /* 0x00 */
    int offset;                      /* 0x20: the header, from the list */
};

int printf(const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
void MBSetAmbient(float inten, float *color);
void MBAddLight(float *dir, float inten, float *color);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, unsigned int flags);
void MBSetBGColor(int r, int g, int b);
int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err);
struct blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y, int width, int height);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);
void InitTexMods(struct atreelist *list, int model);
void AtreeDelete(struct atree *atree);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree, char *prefix, int flags);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
int AnimateATreeFrame(struct atree *atree, int seq, int frame, int update);
void MBTreeSetAmbientAdd(struct mbnode *node, int add, int subtree);
void DoTexMods(struct atreelist *list);
void mod_objpos(void);
void CreatePYRMatrix(float (*mat)[4], const float *pyr);
void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
int text_set_color(int color);
void xyechof(int x, int y, const char *fmt, ...);
void DispAnimMenu1(struct atreelist *atreelist);
void DispAnimMenu2(struct atreeheader *header);

extern struct mbnode *MBBlitFirstNode;
extern unsigned int bg_colors[9][3];
extern unsigned int bg_colors32[9];
extern float unitmat[4][4];
extern float objinitpos[3];
extern int natreelists;
extern int NumAtreeList;
extern struct atreelist *AtreeListList[24];
extern int AtreeListModel[24];
extern char lbl_00BEDCA0[24][16];
#define AtreeListPrefix lbl_00BEDCA0
extern struct atree atree;
extern int anim_frame[0x100];
extern struct atreeheader *oldheader;
extern float atree_frame;
extern float ambient_add;
extern int animseqidx;
extern int objanimidx;
extern unsigned int view_rep_edges[4];
extern unsigned __int64 AuxLevels;
extern int break_wait;
extern int paused;
extern float SPF;
extern int lbl_0012BBC8;
extern int lbl_0012BBCC;
extern char lbl_0012BEB4[];
extern char lbl_0012BEC0[];
extern char lbl_0012BECC[];
extern char lbl_0012BED8[];
extern char lbl_0012BEDC[];
extern char lbl_0012BF04[];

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

/* The animation picker: pad picks the atree list, the atree and its
 * sequence, plays it on the model and returns 1 when the user leaves. */
int AnimMenu(void)
{
    struct atreelist *atreelist;
    struct atreeheader *header;
    struct atreeinfo *info;
    MODELHEADER *m;
    struct mbnode *node;
    char desc[0x40], tbuf[0x40];
    int x, i, prev, list, changed, color, saved;
    short rate;
    float f;

    x = 0;
    if (!objnode) {
        MBSetAmbient(0.8f, 0);
        MBAddLight(0, 1.0f, 0);
        ambient_add = 0;
        objnode = MBOX_NewObject(lbl_0012BEB4, unitmat, 0, 0);
        natreelists = NumAtreeList;
        *(struct vec3 *)objinitpos = *(struct vec3 *)objstartpos;
        *(struct vec3 *)objpos = *(struct vec3 *)objstartpos;
        bgcolor = 1;
        lbl_0012BBCC = 1;
        animseqidx = 0;
        oldheader = 0;
        atree.root = 0;
        atree_frame = -1.0f;
        memset(anim_frame, 0, sizeof(anim_frame));
    }
    if (!view_bgblit) {
        i = MBOX_FindTexture_Err(lbl_0012BEC0, 0, 1);
        view_bgblit = MBNewBlit(MBBlitFirstNode, i, 0, 0, 0x200, 0x180);
        MBBlitSetZ(view_bgblit, -1.0f);
    }
    if (view_bgblit)
        MBBlitSetColor(view_bgblit, bg_colors32[bgcolor]);
    MBSetBGColor(bg_colors[bgcolor][0], bg_colors[bgcolor][1], bg_colors[bgcolor][2]);
    prev = lbl_0012BBCC;
    list = MenuModD(prev, 0, 1, 0, 0, natreelists);
    atreelist = AtreeListList[list];
    lbl_0012BBCC = list;
    if (list != prev) {
        if (!atreelist)
            goto none;
        animseqidx = whichseq[list];
        if (AtreeListModel[list] >= 0 && atreelist->natrees)
            InitTexMods(atreelist, AtreeListModel[list]);
        info = (struct atreeinfo *)atreelist->atreeinfo;
        atree_frame = -1.0f;
        printf(lbl_0012BECC, info[whichatree[lbl_0012BBCC]].name);
        objanimidx = 0;
    }
    if (atreelist && atreelist->natrees) {
        info = (struct atreeinfo *)atreelist->atreeinfo;
        if (info) {
            header = (struct atreeheader *)((char *)atreelist + info[whichatree[lbl_0012BBCC]].offset);
            i = MenuModD(animseqidx, 0, 1, 0, 1, header->numseqs);
        } else {
            header = 0;
            i = 0;
        }
        animseqidx = i;
        if (i != whichseq[lbl_0012BBCC]) {
            whichseq[lbl_0012BBCC] = i;
            atree_frame = (float)anim_frame[i];
        }
    } else {
none:
        header = 0;
        whichatree[lbl_0012BBCC] = 0;
    }
    if (atreelist && header) {
        changed = 0;
        if (view_rep_edges[0] & 0x1000000) {
            if (++whichatree[lbl_0012BBCC] >= atreelist->natrees)
                whichatree[lbl_0012BBCC] = 0;
            changed = 1;
        }
        if (view_rep_edges[0] & 0x4000000) {
            if (--whichatree[lbl_0012BBCC] < 0)
                whichatree[lbl_0012BBCC] = atreelist->natrees - 1;
            changed = 1;
        }
        if (changed) {
            info = (struct atreeinfo *)atreelist->atreeinfo;
            header = (struct atreeheader *)((char *)atreelist + info[whichatree[lbl_0012BBCC]].offset);
            if (animseqidx >= header->numseqs) {
                animseqidx = 0;
                whichseq[lbl_0012BBCC] = 0;
                atree_frame = (float)anim_frame[0];
            }
        }
    }
    if (!atree.root || header != oldheader) {
        if (atree.root)
            AtreeDelete(&atree);
        if (header) {
            saved = break_wait;
            atree.root = AtreeInit(header, &atree, (AuxLevels & 1) ? 0 : AtreeListPrefix[lbl_0012BBCC], 0);
            if (break_wait)
                break_wait = saved;
            MBNodeSetParent(atree.root->node, objnode);
        } else {
            atree.root = 0;
        }
        oldheader = header;
        atree_frame = -1.0f;
    }
    if (header) {
        if (!paused) {
            f = SPF * 30.0;
            rate = atree.animinfo.seqheader[animseqidx].framerate;
            if (rate > 0)
                f = 30.0 / rate * f;
            atree_frame += f;
            if (atree_frame < 0.0)
                atree_frame = 0;
        }
        atree.animinfo.repeat = 1;
        if (atree.animinfo.numframes <= atree_frame)
            atree_frame = 0;
        if (atree_frame >= 0.0)
            AnimateATreeFrame(&atree, animseqidx, (int)atree_frame, 2);
        MBTreeSetAmbientAdd(atree.root->node, (int)(ambient_add * 255.0), 1);
        if (atreelist)
            DoTexMods(atreelist);
    }
    anim_frame[animseqidx] = (int)atree_frame;
    mod_objpos();
    CreatePYRMatrix(objnode->mat, objpyr);
    node = objnode;
    node->mat[3][0] = objpos[0];
    node->mat[3][1] = objpos[1];
    node->mat[3][2] = objpos[2];
    if (view_rep_edges[0] & 0x400000)
        ambient_add += 0.05;
    if (view_rep_edges[0] & 0x800000)
        ambient_add -= 0.05;
    if (AuxLevels & 1) {
        MBTreeSetAltTex(node, -2, TexWhite, 1);
        texwhiteon = 1;
    } else if (texwhiteon) {
        MBTreeSetAltTex(node, -1, 0, 1);
        texwhiteon = 0;
    }
    for (i = 0; i < natreelists; i++) {
        sprintf(tbuf, lbl_0012BED8, i);
        xyechofc(i == lbl_0012BBCC ? 0xFFFF00 : 0xFFFFFF, x, 2, tbuf);
        x += 3;
    }
    color = text_set_color(0xFFFFFF);
    if (header) {
        m = pbg->model_p->info[whichmodel].header;
        if (m->ModelName[0])
            xyechofc(0xFFFF00, 0x3d - strlen(m->ModelName), 3, m->ModelName);
        i = ((struct atreeseq *)header->seq)[animseqidx].framerate;
    } else {
        i = 0;
    }
    sprintf(desc, lbl_0012BEDC, atree.animinfo.frame, atree.animinfo.numframes - 1, i);
    xyechof(2, 0x2b, desc);
    sprintf(desc, lbl_0012BF04, objpos[0], objpos[1], objpos[2], objpyr[0], objpyr[1], objpyr[2]);
    xyechof(2, 0x2c, desc);
    text_set_color(color);
    if (atreelist)
        DispAnimMenu1(atreelist);
    if (header)
        DispAnimMenu2(header);
    if (view_levels[0] & 0x8000000) {
        MBTreeInit();
        objnode = 0;
        view_bgblit = 0;
        return 1;
    }
    return 0;
}
