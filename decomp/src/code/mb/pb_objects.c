/* code\mb\pb_objects.c: sends an object's textures and draws it. */
#include "mb/pb_modules.h"
#include "shared/mb_node.h"

typedef struct SUBOBJECT {
    unsigned short QWC;                /* 0x0 */
    unsigned short TexIdx;             /* 0x2 */
    unsigned short LMIdx;              /* 0x4 */
    short LodK;                        /* 0x6 */
} SUBOBJECT;

typedef struct ROMOBJECT {
    float InvRad;                      /* 0x00 */
    float BndRad;                      /* 0x04 */
    unsigned int Flags;                /* 0x08 */
    int SubObjCnt;                     /* 0x0C */
    unsigned short SubObj0_QWC;        /* 0x10 */
    unsigned short SubObj0_TexIdx;     /* 0x12 */
    unsigned short SubObj0_LMIdx;      /* 0x14 */
    short SubObj0_LodK;                /* 0x16 */
    SUBOBJECT *SubObjPtr;              /* 0x18 */
    unsigned int *DataPtr;             /* 0x1C */
    int VertCount;                     /* 0x20 */
    int TriCount;                      /* 0x24 */
    int IDnum;                         /* 0x28 */
    struct OBJDEF *ObjDef;             /* 0x2C */
    int Unused[4];                     /* 0x30 */
} ROMOBJECT;

typedef enum PBOBJSTAT {
    PB_ODB_NOT_DRAWING_OBJECT = 0,
    PB_ODB_DONE = 1,
    PB_ODB_OBJ_GETTEX = 2,
    PB_ODB_OBJ_GETTEX_DONE = 3,
    PB_ODB_OBJ_DRAWING = 4,
    PB_ODB_OBJ_DRAWING_DONE = 5,
    PB_ODB_END = 6
} PBOBJSTAT;

typedef struct PB_OBJ_DEBUG {
    int sstep;                         /* 0x00 */
    int enable;                        /* 0x04 enum PB_ODB_MODE */
    int sel_modeln;                    /* 0x08 */
    int sel_modelx;                    /* 0x0C */
    int sel_objn;                      /* 0x10 */
    int sel_objx;                      /* 0x14 */
    int sel_subobj;                    /* 0x18 */
    int sel_tri;                       /* 0x1C */
    int sel_nobj;                      /* 0x20 */
    int sel_nsubobj;                   /* 0x24 */
    int sel_ntri;                      /* 0x28 */
    int mode;                          /* 0x2C enum OBJDBMODE */
    int selected;                      /* 0x30 */
    PBOBJSTAT cur_state;               /* 0x34 */
    struct mbnode *cur_node;           /* 0x38 */
    char *cur_obj;                     /* 0x3C */
    float loc_mtx[4][4];               /* 0x40 */
} PB_OBJ_DEBUG;

#define ZATR_TOPFACE 0x8000000

/* folded into AudioEndGame by the retail link: an empty debug printf */
void AudioEndGame(const char *fmt, ...);
#define printf AudioEndGame

void FatalErrorC(const char *str, unsigned int color);
unsigned int pbGetCPUTime(void);
int pbGsSyncPath(int no_block, int timeout, char *from);
int pbLoadTex(unsigned int texidx);
void pbPageEnd(int framedone);
void pbSetupPosLights(unsigned int *ptr, struct mbnode *node, float (*mtx)[4], float bnd_rad);
void pbSetDORegs(unsigned int *base, unsigned int texidx, int lodk, unsigned int lmidx,
                 unsigned int zatr_flags, int model, float (*mtx)[4], unsigned int *geom,
                 struct mbnode *node);

/* This file's initialised data (.data). */
extern char *pbobjstatStr[7];
extern int pb_do_poslights;
extern PB_OBJ_DEBUG *pb_obj_debug;
extern char lbl_0012F2E4[]; /* "C:\proj\gauntlet\Code\MB\pb_objects.c:__LINE__" */
extern char lbl_0012F314[]; /* "OBJECT SINGLE STEP TIMEOUT\n" */
extern char lbl_0012F334[]; /* "STATE:    %s\n" */
extern char lbl_0012F344[]; /* "  node=   0x%08x\n" */
extern char lbl_0012F358[]; /* "  objidx= 0x%08x\n" */
extern char lbl_0012F36C[]; /* "OBJECT = '%s'\n" */
extern char lbl_0012F37C[]; /* "Status from SyncPath:\n" */
extern char lbl_0012F394[], lbl_0012F39C[]; /* "busy", "idle" */
extern char lbl_0012F3A4[]; /* "    GIF:  %s\n" */
extern char lbl_0012F3B4[], lbl_0012F3BC[];
extern char lbl_0012F3C4[]; /* "    VU1:  %s\n" */
extern char lbl_0012F3D4[], lbl_0012F3DC[];
extern char lbl_0012F3E4[]; /* "    VIF1: %s\n" */
extern char lbl_0012F3F4[], lbl_0012F3FC[];
extern char lbl_0012F404[]; /* "    DMA2: %s\n" */
extern char lbl_0012F414[], lbl_0012F41C[];
extern char lbl_0012F424[]; /* "    DMA1: %s\n" */
extern char lbl_0012F434[]; /* "===========================\n" */
extern char lbl_0012F454[]; /* "NO-ObjDef" */
extern char lbl_0012F460[]; /* "Obj Textures Larger than a page" */

/* The object single-step wait, a macro in the original (one line each). */
#define PB_OBJ_SSTEP(node, state, start, r)                                   \
    {                                                                         \
        start = pbGetCPUTime();                                               \
        while ((r = pbGsSyncPath(1, 0, lbl_0012F2E4)) != 0) {                 \
            if (pbGetCPUTime() - start > 600000000) {                         \
                start = pbGetCPUTime();                                       \
                printf(lbl_0012F314);                                         \
                printf(lbl_0012F334, pbobjstatStr[state]);                    \
                printf(lbl_0012F344, node);                                   \
                printf(lbl_0012F358, node->index);                            \
                if (((ROMOBJECT *)node->data.p)->ObjDef)                      \
                    printf(lbl_0012F36C, ((ROMOBJECT *)node->data.p)->ObjDef); \
                printf(lbl_0012F37C);                                         \
                printf(lbl_0012F3A4, (r & 0x10) ? lbl_0012F394 : lbl_0012F39C); \
                printf(lbl_0012F3C4, (r & 8) ? lbl_0012F3B4 : lbl_0012F3BC);  \
                printf(lbl_0012F3E4, (r & 4) ? lbl_0012F3D4 : lbl_0012F3DC);  \
                printf(lbl_0012F404, (r & 2) ? lbl_0012F3F4 : lbl_0012F3FC);  \
                printf(lbl_0012F424, (r & 1) ? lbl_0012F414 : lbl_0012F41C);  \
                printf(lbl_0012F434);                                         \
            }                                                                 \
        }                                                                     \
    }

static int pbSendObjTexturesSub(int model, ROMOBJECT *obj)
{
    int cnt;
    int i;
    int texidx;
    unsigned int base;
    SUBOBJECT *sub;

    if (pbg->model_p->info[model].unready)
        return 1;
    cnt = obj->SubObjCnt;
    if (cnt == 0)
        return 1;
    texidx = obj->SubObj0_TexIdx;
    sub = obj->SubObjPtr;
    base = model << 16;
    for (i = cnt; i; i--) {
        if (texidx < 0)
            texidx = 0;
        if (!pbLoadTex(base | texidx))
            return 0;
        texidx = sub->TexIdx;
        sub++;
    }
    return 1;
}

int pbSendObjTextures(struct mbnode *node)
{
    int subtex;
    unsigned int start;
    int r;

    int res = 1;
    int texidx = -1;
    struct OBJDEF *objdef;

    objdef = ((ROMOBJECT *)node->data.p)->ObjDef;
    pb_obj_debug->cur_state = PB_ODB_OBJ_GETTEX;
    pb_obj_debug->cur_node = node;
    pb_obj_debug->cur_obj = objdef ? (char *)objdef : lbl_0012F454;
    if (pb_obj_debug->sstep && pb_obj_debug->sstep >= 4 && pb_obj_debug->sstep >= 3 && pb_obj_debug->sstep >= 2)
        PB_OBJ_SSTEP(node, PB_ODB_OBJ_GETTEX, start, r)

    switch (node->texchangeidx) {
    case -3:
    case -2:
        subtex = 0;
        texidx = node->texaltidx;
        break;
    case -1:
        subtex = 1;
        break;
    case -4:
        subtex = 1;
        texidx = node->texaltidx;
        break;
    default:
        subtex = 1;
        texidx = node->texaltidx;
        break;
    }
    if (texidx != -1) {
        res = pbLoadTex(texidx);
        if (!res) {
            pbPageEnd(0);
            res = pbLoadTex(texidx);
        }
    }
    if (res && subtex) {
        res = pbSendObjTexturesSub(node->index >> 16, node->data.p);
        if (!res) {
            pbPageEnd(0);
            if (texidx != -1)
                res = pbLoadTex(texidx);
            if (texidx == -1 || res)
                res = pbSendObjTexturesSub(node->index >> 16, node->data.p);
            if (!res)
                FatalErrorC(lbl_0012F460, 0x800000);
        }
    }

    pb_obj_debug->cur_state = PB_ODB_OBJ_GETTEX_DONE;
    if (pb_obj_debug->sstep && pb_obj_debug->sstep >= 3 && pb_obj_debug->sstep >= 2)
        PB_OBJ_SSTEP(node, PB_ODB_OBJ_GETTEX_DONE, start, r)
    return res;
}

static int pbObjTexSub(struct mbnode *node, int texidx, int model, unsigned int *zatr_flags)
{
    int ret;
    int idx = node->texchangeidx;

    *zatr_flags &= ~0x80000;
    switch (idx) {
    case -2:
        ret = node->texaltidx;
        break;
    case -4:
        ret = (model << 16) | (texidx & 0xffff);
        *zatr_flags |= ZATR_TOPFACE;
        break;
    case -3:
        ret = node->texaltidx;
        *zatr_flags |= 0x80000;
        break;
    case -1:
        ret = (model << 16) | (texidx & 0xffff);
        break;
    default:
        if (texidx == idx)
            ret = node->texaltidx;
        else
            ret = (model << 16) | (texidx & 0xffff);
        break;
    }
    return ret;
}

int pbDrawObject(float (*mtx)[4], struct mbnode *node, unsigned int *buffer)
{
    unsigned int zatr_flags;
    unsigned int *geom;
    int texidx;
    int so_cnt;
    int lmidx;
    int lodk;
    int model;
    int qwc;
    ROMOBJECT *obj;
    SUBOBJECT *sub;

    if (node->index == 0)
        return 0;
    model = node->index >> 16;
    obj = node->data.p;
    if (pbg->model_p->info[model].unready)
        return 0;
    if (obj->SubObjCnt) {
        {
            zatr_flags = node->flags & 0x1090d7c0;
            texidx = pbObjTexSub(node, obj->SubObj0_TexIdx, model, &zatr_flags);
            lodk = obj->SubObj0_LodK;
            geom = obj->DataPtr;
            lmidx = obj->SubObj0_LMIdx;
            if (obj->Flags & 0x100)
                zatr_flags |= 0x20000;
            if (zatr_flags & 0x8000)
                zatr_flags |= 0x20000;
            if (pb_do_poslights)
                pbSetupPosLights(0, node, mtx, obj->BndRad);
            pbSetDORegs(0, texidx, lodk, lmidx, zatr_flags, model, mtx, geom, node);
            so_cnt = obj->SubObjCnt - 1;
            if (so_cnt) {
                sub = obj->SubObjPtr;
                qwc = obj->SubObj0_QWC;
                do {
                    geom += qwc * 4;
                    texidx = pbObjTexSub(node, sub->TexIdx, model, &zatr_flags);
                    qwc = sub->QWC;
                    pbSetDORegs(0, texidx, sub->LodK, sub->LMIdx, zatr_flags, model, 0, geom, 0);
                    sub++;
                } while (--so_cnt);
            }
        }
    }
    return 0;
}
