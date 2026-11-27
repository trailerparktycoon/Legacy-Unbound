/* code\mb\pb_blit.c */
#include "mb/pb_modules.h"

void pbInitBlit(void)
{
    PBGLOBAL *pbg_p = pbg;

    pbg_p->blit_p = &pb_global_blit;
    pbg_p->blit_p->scale_x = 1.0f;
    pbg_p->blit_p->scale_y = 1.0f;
    pbg_p->blit_p->screen_left = 0x800;
    pbg_p->blit_p->screen_top = 0x800;
    pbg_p->blit_p->screen_width = video_width;
    pbg_p->blit_p->screen_height = video_frame_height;
}

void pbResetBlit(void)
{
    if (pbg->blit_p == 0)
        pbg->blit_p = &pb_global_blit;
}

/* pbCloseBlit was folded by the retail link (/OPT:ICF). */
