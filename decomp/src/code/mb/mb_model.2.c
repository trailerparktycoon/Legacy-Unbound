/* code\mb\mb_model.c, MBOX_FindTexture_Err to MBOX_AllocModel */

#include "mb/mb_model.h"
#include "shared/gdl_int.h"

extern char lbl_0012CC04[];     /* "MBOX_AllocModel: > max models" */
extern char lbl_0012CC24[];     /* "Not enough mem to alloc model" */
extern char lbl_0012CC44[];     /* "<NO DESC>" */
extern char lbl_0012CC50[];     /* "==== ALLOC model[%d]=%-16s, MEM:%06dk -> " */
extern char lbl_0012CC7C[];     /* "%06dK  [GEO=%dK TEX=%dK]\n" */

int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err)
{
    return MBOX_FindTexture_Sub(name, tex, 0, model_count - 1, err);
}

int MBOX_FindTexture(char *name, struct TEXDEF **tex)
{
    return MBOX_FindTexture_Sub(name, tex, 0, model_count - 1, 0);
}

void MBOX_ResetModels(void)
{
    PBGLOBAL *pbg_p = pbg;

    MBResetFonts();
    pbRemoveAllTextures(0);
    model_count = 0;
    MODELS(pbg_p)->count = 0;
    bg_model = -1;
}

void MBOX_ResetUnlockedModels(int level)
{
    PBGLOBAL *pbg_p = pbg;

    pbRemoveAllTextures(level);
    FreeUnlockedMem(level);
    MBResetUnlockedFonts(level);
    model_count = lock_model_count[level];
    MODELS(pbg_p)->count = model_count;
    MBTreeInit();
    bg_model = -1;
    if (level == 1) {
        MBInitStats();
        MBInitPsys();
    }
}

void MBOX_LockModels(int level)
{
    LockMem(level);
    MBLockFonts(level);
    lock_model_count[level] = model_count;
}

int MBOX_AllocModelMem(int geosize, int texsize, char *desc)
{
    PBGLOBAL *pbg_p = pbg;
    int sizeadd;
    int oldcount;
    unsigned int *base;
    int bytesfree;
    int used;

    oldcount = MODELS(pbg_p)->count++;
    model_count = MODELS(pbg_p)->count;
    MODELS(pbg_p)->info[oldcount].unready = 8;
    MODELS(pbg_p)->info[oldcount].header = 0;
    MODELS(pbg_p)->info[oldcount].geo_size = 0;
    MODELS(pbg_p)->info[oldcount].tex_size = 0;
    geosize = (geosize + 0xff) & ~0xff;
    texsize = ((texsize + 0xf) & ~0xf) + geosize;
    bytesfree = BytesFree();
    used = lbl_00B891A0;
    if (oldcount >= 0x15)
        FatalErrorC(lbl_0012CC04, 0x800000);
    if (texsize > bytesfree)
        FatalErrorC(lbl_0012CC24, 0x800000);
    base = GetMemBase();
    sizeadd = 0x100 - ((uintptr_t)base & 0xff);
    AllocMem(sizeadd + texsize);
    texsize = bytesfree - geosize - BytesFree();
    MODELS(pbg_p)->info[oldcount].header = (MODELHEADER *)((char *)base + sizeadd);
    MODELS(pbg_p)->info[oldcount].geo_size = geosize;
    MODELS(pbg_p)->info[oldcount].tex_size = texsize;
    Errorf(lbl_0012CC50, oldcount, desc ? desc : lbl_0012CC44, used >> 10);
    Errorf(lbl_0012CC7C, lbl_00B891A0 >> 10, geosize >> 10, texsize >> 10);
    return oldcount;
}

int MBOX_AllocModel(char *dir)
{
    int geosize = FileSize(dir, sGeoFileName);
    int texsize = FileSize(dir, sTexFileName);

    return MBOX_AllocModelMem(geosize, texsize, dir);
}
