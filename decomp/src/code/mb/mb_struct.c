/* code\mb\mb_struct.c */
#include "mb/mb_pbview.h"
#include "mb/ml_lane.h"
#include "shared/mb_model.h"

extern char lbl_0012E178[]; /* "MBRomTexPtr: texidx < 0" */

/* MBRomTexPtr is a function in the original, inlined into each caller; the
   retail link dropped its own copy (/OPT:REF). This build links without
   /OPT:REF, so the C spells it as a macro to keep the copy out. */
#define MBRomTexPtr(rt, texindex)                                               do {                                                                            PBGLOBAL *g_ = pbg;                                                         int i_ = (texindex);                                                        if (i_ < 0)                                                                     FatalErrorC(lbl_0012E178, 0x800000);                                    (rt) = &((MBV_MODEL *)g_->model_p)->info[i_ >> 16].header->romtexs[i_ & 0xFFFF];     } while (0)

ROMTEX *MBGetRomTexture(unsigned int texidx, ROMTEX *texptr)
{
    ROMTEX *rt;

    MBRomTexPtr(rt, texidx);
    return rt;
}

void MBSetRomTexture(unsigned int texidx, ROMTEX *texptr)
{
    ROMTEX *rt;
    unsigned int shift;
    unsigned int flags;

    MB_EMPTY_FN(texidx);
    MBRomTexPtr(rt, texidx);
    flags = rt->Flags;
    shift = rt->TexShiftIdx;
    *rt = *texptr;
    rt->Flags = flags;
    rt->TexShiftIdx = shift;
}

void MBCopyTexture(unsigned int srcidx, unsigned int dstidx)
{
    ROMTEX *src;
    ROMTEX *dst;

    MB_EMPTY_FN(dstidx);
    MBRomTexPtr(src, srcidx);
    MBRomTexPtr(dst, dstidx);
    *dst = *src;
}
