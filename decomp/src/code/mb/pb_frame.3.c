/* code\mb\pb_frame.c, continued: ipbSwapBuffer to pbSetupFrame. */
#include "mb/pb_window.h"
#include "mb/pb_modules.h"
#include "shared/gdl_int.h"

typedef struct PBFRAMEDEBUG_HEAD {
    int enable;                        /* 0x00 */
    int show_draw_buffer;              /* 0x04 */
    int show_z_buffer;                 /* 0x08 */
    int show_a_eq_1;                   /* 0x0C */
    int grab_frminfo;                  /* 0x10 */
    int use_frminfo;                   /* 0x14 */
    volatile int current_display_buf;  /* 0x18 frminfo */
} PBFRAMEDEBUG_HEAD;

/* both folded into AudioEndGame (a debug print) by the retail link */
void AudioEndGame(int level, const char *fmt, ...);
void sceGsSetDefDrawEnv();

void MBInitFrameMode(void);
void pbFrameMode(int mode, int force);
void pbFrameDebugGrab(void);
void pbFrameDebugSet(void);

extern PBGLOBAL_FRAME pb_global_frame;
extern PBFRAMEBUF **pb_cfrm_ptr;
extern PBFRAMEDEBUG_HEAD *pb_frame_debug;
extern volatile unsigned int pb_swapping;
extern volatile unsigned int pb_swap_ok;
extern volatile unsigned int *GS_SMODE2;
extern volatile unsigned int *GS_DISPFB1;
extern volatile unsigned int *GS_DISPLAY1;
extern volatile unsigned int *GS_DISPFB2;
extern volatile unsigned int *GS_DISPLAY2;
extern volatile unsigned int *D_STAT;
extern volatile unsigned int *D2_QWC;
extern volatile unsigned int *D2_TADR;
extern volatile unsigned int *D2_CHCR;
extern char lbl_0012EFA4[];
extern char lbl_0012EFD4[];

void ipbSwapBuffer(int new_buf)
{
    PBGLOBAL *g = pbg;
    PBFRAMEBUF *f;

    pb_swapping = 1;
    if (pb_swap_ok) {
        pb_frame_debug->current_display_buf = new_buf;
        g->cfrm_p = &g->frame_p->buf[new_buf];
        *pb_cfrm_ptr = &g->frame_p->buf[new_buf];
        f = g->cfrm_p;
        *GS_SMODE2 = (unsigned int)f->o__smode2;
        *GS_DISPFB1 = (unsigned int)f->o1_dispfb;
        *GS_DISPLAY1 = (unsigned int)f->o1_display;
        *GS_DISPFB2 = (unsigned int)f->o2_dispfb;
        *GS_DISPLAY2 = (unsigned int)f->o2_display;
        AudioEndGame(0x100, lbl_0012EFA4);
        *D_STAT = 4;
        *D2_QWC = 0;
        *D2_TADR = (unsigned int)(uintptr_t)f; /* a 32-bit PS2 DMA register nothing reads back */
        *D2_CHCR = 0x105;
        AudioEndGame(0x100, lbl_0012EFD4);
    }
    pb_swapping = 0;
}

void pbInitFrame(void)
{
    pbg->frame_p = &pb_global_frame;
    MBInitFrameMode();
}

void pbResetFrame(void)
{
    if (pbg->frame_p == 0)
        pbg->frame_p = &pb_global_frame;
    MBInitFrameMode();
}

void pbSetupFrame(void)
{
    PBGLOBAL *g = pbg;

    if (!g->frame_p->mode && !g->frame_p->new_mode)
        g->frame_p->new_mode = g->frame_p->default_mode;
    if (g->frame_p->new_mode) {
        pbFrameMode(g->frame_p->new_mode, 1);
        g->frame_p->new_mode = 0;
        if (pb_frame_debug->grab_frminfo)
            pbFrameDebugGrab();
        sceGsSetDefDrawEnv();
        ipbSwapBuffer(1);
        ipbSwapBuffer(0);
        sceGsSetDefDrawEnv();
    } else if (g->frame_p->reset) {
        pbFrameMode(g->frame_p->mode, 0);
    }
    if (pb_frame_debug->enable)
        pbFrameDebugSet();
}
