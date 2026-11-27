/* code\mb\mb_model.c, SetupModel */

#include "mb/mb_model.h"
#include "shared/gdl_int.h"

extern char lbl_0012CDB8[];     /* "model[%d]=%s has a bad version ..." */

/* SetupModel rebases the loaded file's 4-byte offsets in place, which only
 * works where the structs' pointers are 4 bytes too. 64-bit builds read the
 * model into host-layout copies instead and bring their own SetupModel. */
#if GDL_PTR32

void SetupModel(int model, char *name)
{
    PBGLOBAL *pbg_p = pbg;
    MODELHEADER *mh = MODELS(pbg_p)->info[model].header;
    ROMOBJECT *ro;
    unsigned int i;
    int j;

    if ((unsigned int)mh->Version != 0xf00b000d)
        Errorf(lbl_0012CDB8, model, mh->ModelName, mh->Version, 0xf00b000d);
    strncpy(mh->ModelName, name, 0x20);
    mh->romobjs = (ROMOBJECT *)((char *)mh->romobjs + (int)mh);
    mh->texdefs = (TEXDEF *)((char *)mh->texdefs + (int)mh);
    mh->romtexs = (ROMTEX *)((char *)mh->romtexs + (int)mh);
    mh->objdefs = (OBJDEF *)((char *)mh->objdefs + (int)mh);
    mh->geom = (unsigned int *)((char *)mh->geom + (int)mh);
    mh->subobjs = (struct SUBOBJECT *)((char *)mh->subobjs + (int)mh);
    mh->obj_end = (unsigned int *)((char *)mh->obj_end + (int)mh);
    mh->texbits = mh->texbits + (int)mh;
    mh->ModelName[0x1f] = 0;
    mh->tex_start = (unsigned int *)((char *)mh + MODELS(pbg_p)->info[model].geo_size);
    mh->tex_end = (unsigned int *)((char *)mh + MODELS(pbg_p)->info[model].geo_size +
                                   MODELS(pbg_p)->info[model].tex_size);
    for (j = mh->texdef_cnt - 1; j >= 0; j--) {
        if (mh->texdefs[j].Name[0])
            break;
        mh->texdef_cnt--;
    }
    for (i = 0; i < mh->romobj_cnt; i++) {
        ro = &mh->romobjs[i];
        ro->ObjDef = 0;
        if (ro->SubObjCnt >= 1 && ro->SubObj0_QWC >= 1 && ro->DataPtr &&
            (ro->SubObjCnt <= 1 || ro->SubObjPtr)) {
            ro->SubObjPtr = (struct SUBOBJECT *)((char *)ro->SubObjPtr + (int)mh);
            ro->DataPtr = (unsigned int *)((char *)ro->DataPtr + (int)mh);
        } else {
            ro->SubObjCnt = 0;
        }
    }
    for (i = 0; i < mh->objdef_cnt; i++)
        mh->romobjs[mh->objdefs[i].index].ObjDef = &mh->objdefs[i];
}

#endif /* GDL_PTR32 */
