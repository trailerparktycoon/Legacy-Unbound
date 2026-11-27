/* code\mb\pb_dma.c */
#include "mb/pb_modules.h"
#include "shared/fakelib.h"

/* pbDmaSchedule, pbDmaScheduleWait and pbPathWait are empty and were folded
 * by the retail link (/OPT:ICF); call_sceGsSyncPath, a wrapper round
 * sceGsSyncPath, is inlined into pbGsSyncPath and absent from the image. */

extern int tex_load_page;
extern int tex_draw_page;
extern unsigned int tex_page_start[];
extern unsigned int tex_page_addr[];

void pbBlitNewPage(void);
void pbResetDORegs(void);

void pbNextTexPage(void)
{
    PBGLOBAL *pbg_p = pbg;
    unsigned char bit;
    unsigned int mask;
    unsigned int *bits;
    int i, j, n;

    tex_draw_page = tex_load_page;
    tex_load_page++;
    if (tex_load_page >= 2)
        tex_load_page = 0;
    if (tex_load_page >= 0) {
        bit = 1 << tex_load_page;
        mask = ~(bit | (bit << 8) | (bit << 16) | (bit << 24));
        for (i = 0; i < pbg_p->model_p->count; i++) {
            if (pbg_p->model_p->info[i].unready == PBM_READY) {
                MODELHEADER *h = pbg_p->model_p->info[i].header;
                if (h->romtex_cnt) {
                    n = (h->romtex_cnt + 7) >> 3;
                    bits = (unsigned int *)h->texbits;
                    for (j = 0; j < n; j++) {
                        bits[j * 2] &= mask;
                        bits[j * 2 + 1] &= mask;
                    }
                }
            }
        }
    }
    tex_page_addr[tex_load_page] = tex_page_start[tex_load_page];
}

int pbGsSyncPath(int no_block, int timeout, char *from)
{
    return sceGsSyncPath(no_block, timeout);
}

void pbPageEnd(int framedone)
{
    pbBlitNewPage();
    pbResetDORegs();
    pbNextTexPage();
}
