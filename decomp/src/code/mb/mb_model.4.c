/* code\mb\mb_model.c, MBOX_BGLoadModelStart */

#include "mb/mb_model.h"

extern char lbl_0012CE74[]; /* "MBOX_BGLoadModelStart: bg_model >= 0" */
extern char lbl_0012CE9C[]; /* "============ BGLOAD model[%d]=%s alloc=%x\n" */
extern char lbl_0012CEC8[]; /* "MBOX loading(%d): %s/objects.ps2 [Time=%d]\n" */
extern char lbl_0012CEF4[]; /* "MBOX loading(%d): %s/textures.ps2 [Time=%d]\n" */
extern char lbl_0012CF24[]; /* "MBOX loading(%d) %s: done [TIME=%d]\n" */

/* BGLoadObjects (0x96D60) is mb_model.9.c; MBOX_BGLoadModelDone is the
   non-matching unit mb_model.4b.c, with a copy of BGLoadObjects. */

int MBOX_BGLoadModelStart(char *dir, int model)
{
    PBGLOBAL *pbg_p = pbg;
    MBV_MODELINFO *info;

    pbSetTime(0);
    if (bg_model >= 0)
        FatalErrorC(lbl_0012CE74, 0x800000);
    if (model < 0) {
        /* MBOX_AllocModel, inlined */
        int geosize = FileSize(dir, sGeoFileName);
        int texsize = FileSize(dir, sTexFileName);

        model = MBOX_AllocModelMem(geosize, texsize, dir);
    }
    info = &MODELS(pbg_p)->info[model];
    info->unready = 6;
    Errorf(lbl_0012CE9C, model, dir, info->geo_size);
    bg_model = model;
    model_info[model].objects = 0;
    model_info[model].textures = 0;
    model_info[model].lightmaps = 0;
    model_info[model].state = 0;
    model_info[model].done = 0;
    model_info[model].counter = pbGetTime();
    strncpy(model_name[model], dir, 0x20);
    bg_model = model;
    model_name[model][0x1f] = 0;
    return model;
}
