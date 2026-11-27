/* code\mb\mb_model.c, MBLoadTexturesWait to MBBackgroundLoading */

#include "mb/mb_model.h"

extern char lbl_0012CDEC[]; /* "tex %s load size (%x) > alloc size (%x)\n" */
extern char lbl_0012CE18[]; /* "=== LFIXED model[%d]=%-15s, size=0x%08x\n" */
extern char lbl_0012CE44[]; /* "model[%d]=%s load size (%x) > alloc size (%x)\n" */

void MBLoadTexturesWait(char *dir, int model)
{
    MBV_MODELINFO *info = &MODELS(pbg)->info[model];
    MODELHEADER *mh = info->header;
    unsigned int size;

    size = MLMReadFile(dir, sTexFileName, info->tex_size, mh->tex_start);
    size = (size + 0xf) & ~0xf;
    if (size > info->tex_size)
        Errorf(lbl_0012CDEC, dir, size, info->tex_size);
    pbSetupTexture(model);
}

int MBOX_LoadModelFixed(char *dir, int obj_size, int tex_size, int texcount_max,
                        int model)
{
    PBGLOBAL *pbg_p = pbg;
    MBV_MODELINFO *info;
    MODELHEADER *mh;
    unsigned int size;

    if (model < 0) {
        /* MBOX_AllocModel, inlined */
        int geosize = FileSize(dir, sGeoFileName);
        int texsize = FileSize(dir, sTexFileName);

        model = MBOX_AllocModelMem(geosize, texsize, dir);
    }
    info = &MODELS(pbg_p)->info[model];
    mh = info->header;
    info->unready = 2;
    strncpy(model_name[model], dir, 0x20);
    model_name[model][0x1f] = 0;
    size = MLMReadFile(dir, sGeoFileName, obj_size, (unsigned int *)mh);
    Errorf(lbl_0012CE18, model, dir, info->geo_size);
    if (size > info->geo_size)
        Errorf(lbl_0012CE44, model, dir, size, info->geo_size);
    strncpy(mh->ModelName, dir, 0x20);
    mh->ModelName[0x1f] = 0;
    SetupModel(model, dir);
    if (info->unready != 2)
        return model;
    info->unready = 1;
    MBLoadTexturesWait(dir, model);
    if (info->unready == 1)
        info->unready = 0;
    return model;
}

int MBOX_LoadModel(char *dir)
{
    return MBOX_LoadModelFixed(dir, 0, 0, 0, -1);
}

int MBBackgroundLoading(void)
{
    if (bg_model >= 0)
        return bg_model + 1;
    return 0;
}
