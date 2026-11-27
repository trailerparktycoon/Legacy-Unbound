/* code\mb\mb_model.c, MBOX_BGLoadModelDone (0x96E70-0x97050), a non-matching
 * unit (nonmatching.txt): the original loads pbg before bg_model, keeps the
 * model-info base without its +4 and uses no register for the constant 4
 * (docs/matching.md). BGLoadObjects is here for the port; symbols_manual.txt
 * names it, so the Xbox build drops this copy and calls mb_model.9.c's.
 *
 * The textures go to header->tex_start, which SetupModel (state 1) set to
 * the header + geo_size: the same address on the Xbox, and the right one on
 * 64-bit builds, where the port's SetupModel swaps info->header for a host
 * copy of the header. */

#include "mb/mb_model.h"

extern char lbl_0012CEC8[]; /* "MBOX loading(%d): %s/objects.ps2 [Time=%d]\n" */
extern char lbl_0012CEF4[]; /* "MBOX loading(%d): %s/textures.ps2 [Time=%d]\n" */
extern char lbl_0012CF24[]; /* "MBOX loading(%d) %s: done [TIME=%d]\n" */

static void BGLoadObjects(struct fileinfo *finfo)
{
    if (finfo->done != 1)
        finfo->destbuf += finfo->destbufsize;
}

int MBOX_BGLoadModelDone(void)
{
    PBGLOBAL *pbg_p = pbg;
    int model = bg_model;
    struct modelinfo *mi;
    MBV_MODELINFO *info;

    if (model < 0)
        return 1;
    mi = &model_info[model];
    info = &MODELS(pbg_p)->info[model];
    switch (mi->state) {
    case 0:
        info->unready = 2;
        mi->objects = StartFileRead(model_name[model], sGeoFileName, 0,
                                    info->geo_size, (char *)info->header,
                                    BGLoadObjects);
        mi->state = 1;
        Errorf(lbl_0012CEC8, model, model_name[model], ITime);
        break;
    case 1:
        if (mi->objects->done == 0)
            break;
        mi->objects->done = -1;
        SetupModel(model, model_name[model]);
        mi->objects = 0;
        mi->state = 2;
        mi->counter = pbGetTime();
        if (info->unready >= 9)
            return 1;
        info->unready = 4;
        break;
    case 2:
        info->unready = 3;
        mi->textures = StartFileRead(model_name[model], sTexFileName, 0,
                                     info->tex_size,
                                     (char *)info->header->tex_start,
                                     BGLoadObjects);
        mi->state = 3;
        Errorf(lbl_0012CEF4, model, model_name[model], ITime);
        break;
    case 3:
        if (mi->textures->done == 0)
            break;
        mi->textures->done = -1;
        mi->textures = 0;
        mi->state = 4;
        mi->counter = pbGetTime();
        pbSetupTexture(model);
        if (info->unready >= 9)
            return 1;
        info->unready = 0;
        break;
    case 4:
        Errorf(lbl_0012CF24, model, model_name[model], ITime);
        mi->done = 1;
        bg_model = -1;
        return 1;
    }
    return 0;
}
