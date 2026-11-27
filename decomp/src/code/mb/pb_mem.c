/* code\mb\pb_mem.c: the scratchpad buffer pool. */
#include "mb/pb_modules.h"
#include "shared/fakelib.h"

/* File statics in the original. */
extern int pb_spr_buf_sema_id;
extern struct SemaParam pb_spr_buf_sema_param;
extern unsigned int spaddr_mem[2];
extern int sp_mem_idx;
extern int pb_use_dma_scheduler_obj_safe;
extern int pb_mem_tracking_enabled;

/* The emulated PS2 scratchpad the pool's buffers live in. */
extern PBSPRBUF ScratchPadRAM[];

#define PB_SPR_NBUFS 8

void pbResetMem(void)
{
    if (pbg->mem_p == 0)
        pbg->mem_p = &pb_global_mem;
    pb_mem_tracking_enabled = 1;
}

/* pbCloseMem, ipbSPBufFree, pbSPBufFree and pbSPBufMallocObj are not in
 * the retail image (unreferenced or folded). */

void pbSPFreeAll(void)
{
    PBGLOBAL *pbg_p = pbg;
    int i;

    if (pb_spr_buf_sema_id == -1)
        pb_spr_buf_sema_id = CreateSema(&pb_spr_buf_sema_param);
    pbg_p->mem_p->spr_buf_sema_id = pb_spr_buf_sema_id;
    pbg_p->mem_p->spr_free_head = ScratchPadRAM;
    for (i = 0; i < PB_SPR_NBUFS - 1; i++)
        pbg_p->mem_p->spr_free_head[i].next = &pbg_p->mem_p->spr_free_head[i + 1];
    pbg_p->mem_p->spr_free_head[PB_SPR_NBUFS - 1].next = 0;
}

/* pbSPBufMallocSub, pbInitMem and (for non-MSVC builds) pbSPBufMalloc are in
 * pb_mem.2.c. */
