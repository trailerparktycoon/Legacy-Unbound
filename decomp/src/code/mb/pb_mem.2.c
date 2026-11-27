/* code\mb\pb_mem.c, second unit: pbSPBufMallocSub and pbInitMem, after the
 * parked pbSPBufMalloc (docs/matching.md, Parked). */
#include "mb/pb_modules.h"
#include "shared/fakelib.h"

extern int pb_mem_tracking_enabled;

void pbSPFreeAll(void);

/* static in the original; global here so the asm pbSPBufMalloc, in
 * another unit, can still tail-jump to it. */
#pragma auto_inline(off)
void *pbSPBufMallocSub(void)
{
    PBGLOBAL *pbg_p = pbg;
    PBSPRBUF *buf;

    WaitSema(pbg_p->mem_p->spr_buf_sema_id);
    DIntr();
    buf = pbg_p->mem_p->spr_free_head;
    pbg_p->mem_p->spr_free_head = buf->next;
    EIntr();
    return buf;
}
#pragma auto_inline(on)

void pbInitMem(void)
{
    pbg->mem_p = &pb_global_mem;
    pbSPFreeAll();
    pb_mem_tracking_enabled = 1;
}

/* pbSPBufMalloc (0xA4510) stays asm on the Xbox: it reaches the adjacent
 * pbSPBufMallocSub with a short jne, so no cl 13 unit of its own fits its 32
 * bytes. Other compilers (the 64-bit ports) take this C. */
#ifndef _MSC_VER
#include "shared/gdl_int.h"

extern unsigned int spaddr_mem[2];
extern int sp_mem_idx;
extern int pb_use_dma_scheduler_obj_safe;
extern PBSPRBUF ScratchPadRAM[];

/* spaddr_mem holds two Xbox addresses inside ScratchPadRAM (.data). 64-bit
 * builds keep them as offsets from its Xbox address. */
#define SCRATCHPADRAM_XBOX 0x00BA7F80u

void *pbSPBufMalloc(void)
{
    void *buf;

    if (!pb_use_dma_scheduler_obj_safe) {
        /* pbSPNextBuf in the PDB build: alternate between two buffers */
#if GDL_PTR32
        buf = (void *)spaddr_mem[sp_mem_idx];
#else
        buf = (char *)ScratchPadRAM + (spaddr_mem[sp_mem_idx] - SCRATCHPADRAM_XBOX);
#endif
        sp_mem_idx ^= 1;
        return buf;
    }
    return pbSPBufMallocSub();
}
#endif /* !_MSC_VER */
