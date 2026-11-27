/* code\mb\mb_model.c, strCopyFix to MBOX_GetTextureName and texcmp,
   MBOX_FindTexture_Sub: the whole run as one source. Each unit includes it
   and cc.py keeps only the functions in that unit's range. strCopyFix takes
   its arguments in registers (a static), so its caller MBOX_FindTexture_Sub
   is compiled with it; statics.txt exports it and objcmp from mb_model.5.c. */
#ifndef MB_MODEL_ALL_H
#define MB_MODEL_ALL_H
#include "shared/gdl_static.h"

#include "mb/mb_model.h"

extern char lbl_0012CBD0[];     /* "AAANULLOBJ" */
extern char lbl_0012CBDC[];     /* "AAANULLOBJ" */
extern char lbl_0012CBE8[];     /* "MBOX_FindObject: %s(%s)" */
extern char lbl_0012CC00[];     /* "???" */

typedef struct { char c[11]; } NAME11;

GDL_STATIC void strCopyFix(char *dst, char *src)
{
    while (*src == ' ' || *src == '\t' || *src == '\n')
        src++;
    while (*src && *src != ' ' && *src != '\t' && *src != '\n') {
        *dst = toupper(*src++);
        dst++;
    }
    *dst = 0;
}

GDL_STATIC int objcmp(const struct OBJDEF *obj1, const struct OBJDEF *obj2)
{
    if (obj1 && obj2)
        return strncmp(obj1->name, obj2->name, 0xf);
    return -1;
}

/* Non-matching (docs/matching.md, Parked): the original builds the result in
   eax, cl in edx and then moves it. */
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err)
{
    PBGLOBAL *pbg_p = pbg;
    struct OBJDEF odef;
    struct OBJDEF *obj = 0;
    MODELHEADER *mh;
    int i;
    int idx;
    int ret;

    if (model_min < 0)
        model_min = 0;
    if (model_max < 0 || model_max >= model_count)
        model_max = model_count - 1;
    if (string && *string)
        strncpy(odef.name, string, 0x10);
    else
        *(NAME11 *)odef.name = *(NAME11 *)lbl_0012CBD0;
    for (i = model_min; i <= model_max; i++) {
        if (MODELS(pbg_p)->info[i].unready == 0) {
            mh = MODELS(pbg_p)->info[i].header;
            obj = bsearch(&odef, mh->objdefs, mh->objdef_cnt, 0x18, objcmp);
            if (obj)
                break;
        }
    }
    if (!obj) {
        if (err == -1) {
            ret = -1;
            goto done;
        }
        *(NAME11 *)odef.name = *(NAME11 *)lbl_0012CBDC;
        for (i = 0; i < model_count; i++) {
            if (MODELS(pbg_p)->info[i].unready == 0) {
                mh = MODELS(pbg_p)->info[i].header;
                obj = bsearch(&odef, mh->objdefs, mh->objdef_cnt, 0x18, objcmp);
                if (obj)
                    break;
            }
        }
        if (!obj)
            FatalErrorf(lbl_0012CBE8, string, odef.name);
    }
    mh = MODELS(pbg_p)->info[i].header;
    if (mh->objdef_cnt == 0)
        idx = obj - mh->objdefs;
    else
        idx = obj->index;
    ret = (i << 16) | (idx & 0xffff);
done:
    return ret;
}

int MBOX_FindObject(char *string)
{
    return MBOX_FindObject_Sub(string, -1, -1, 0);
}

void MBOX_SetObject(struct mbnode *node, char *name)
{
    MBSetObject(node, MBOX_FindObject_Sub(name, -1, -1, 1));
}

struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent,
                              unsigned int flags)
{
    int idx = MBOX_FindObject_Sub(name, -1, -1, 1);

    return MBNewObject(idx, mat, parent, flags);
}

static int texidxcmp(const struct TEXDEF *ta, const struct TEXDEF *tb)
{
    return ta->Index - tb->Index;
}

struct TEXDEF *MBOX_GetTexDef(int tidx)
{
    PBGLOBAL *pbg_p = pbg;
    struct TEXDEF ti;
    int m = tidx >> 16;

    if (m >= model_count)
        return 0;
    if (MODELS(pbg_p)->info[m].unready)
        return 0;
    if (MODELS(pbg_p)->info[m].header->texdef_cnt == 0)
        return 0;
    ti.Index = tidx;
    return bsearch(&ti, MODELS(pbg_p)->info[m].header->texdefs,
                   MODELS(pbg_p)->info[m].header->texdef_cnt, 0x24, texidxcmp);
}

char *MBOX_GetTextureName(int tidx)
{
    struct TEXDEF *t = MBOX_GetTexDef(tidx);

    if (!t)
        return lbl_0012CC00;
    return t->Name;
}

static int texcmp(const struct TEXDEF *ta, const struct TEXDEF *tb)
{
    return strncmp(ta->Name, tb->Name, 0x1e);
}

int MBOX_FindTexture_Sub(char *name, struct TEXDEF **tex, int mbidx_min,
                         int mbidx_max, int err)
{
    PBGLOBAL *pbg_p = pbg;
    struct TEXDEF ti;
    struct TEXDEF *t = 0;
    MODELHEADER *mh;
    int i;
    int ret;

    strCopyFix(ti.Name, name);
    if (mbidx_min < 0)
        mbidx_min = 0;
    if (mbidx_max < 0 || mbidx_max >= model_count)
        mbidx_max = model_count - 1;
    for (i = mbidx_min; i <= mbidx_max; i++) {
        if (MODELS(pbg_p)->info[i].unready == 0) {
            mh = MODELS(pbg_p)->info[i].header;
            t = bsearch(&ti, mh->texdefs, mh->texdef_cnt, 0x24, texcmp);
            if (t)
                break;
        }
    }
    if (!t) {
        if (err == -1)
            return -1;
        if (tex)
            *tex = 0;
        return 0;
    }
    ret = (unsigned short)t->Index | (i << 16);
    if (tex)
        *tex = t;
    return ret;
}
#endif
