/* code\mb\pb_frame.c, continued: pbFrameMode (not matching; see the
 * Parked notes in docs/matching.md). Same instructions as the original
 * except register choice in the two video_mode 0 DY sums (cl keeps the sum
 * in dy's register) and one store scheduled after `pop edi` in the
 * epilogue; operand order and association of the DY sums don't change the
 * output, so this looks like the 9254/9466 compiler gap. */
#include "mb/pb_window.h"
#include "mb/pb_modules.h"
#include "shared/fakelib.h"

/* GS output registers, as the PDB's 32-bit bitfields. */
typedef struct tGS_PMODE {
    unsigned int EN1 : 1, EN2 : 1, CRTMD : 3, MMOD : 1, AMOD : 1, SLBG : 1, ALP : 8, p0 : 16;
    unsigned int p1;
} tGS_PMODE;
typedef struct tGS_SMODE2 {
    unsigned int INT : 1, FFMD : 1, DPMS : 2, p0 : 28;
    unsigned int p1;
} tGS_SMODE2;
typedef struct tGS_DISPFB2 {
    unsigned int FBP : 9, FBW : 6, PSM : 5, p0 : 12;
    unsigned int DBX : 11, DBY : 11, p1 : 10;
} tGS_DISPFB2;
typedef struct tGS_DISPLAY2 {
    unsigned int DX : 12, DY : 11, MAGH : 4, MAGV : 2, p0 : 3;
    unsigned int DW : 12, DH : 11, p1 : 9;
} tGS_DISPLAY2;
typedef struct tGS_BGCOLOR {
    unsigned int R : 8, G : 8, B : 8, p0 : 8;
    unsigned int p1;
} tGS_BGCOLOR;

/* GS drawing registers (64-bit bitfields); only the base pointers are
 * changed here, the rest are copied whole. */
typedef struct sceGsFrame {
    unsigned __int64 FBP : 9, pad09 : 7, FBW : 6, pad22 : 2, PSM : 6, pad30 : 2, FBMSK : 32;
} sceGsFrame;
typedef struct sceGsZbuf {
    unsigned __int64 ZBP : 9, pad09 : 15, PSM : 4, pad28 : 4, ZMSK : 1, pad33 : 31;
} sceGsZbuf;
typedef struct sceGsReg { unsigned __int64 d; } sceGsReg;
typedef struct sceGsReg32 { unsigned int w[2]; } sceGsReg32;

typedef struct sceGsDispEnv {
    tGS_PMODE pmode;                   /* 0x00 */
    tGS_SMODE2 smode2;                 /* 0x08 */
    tGS_DISPFB2 dispfb;                /* 0x10 */
    tGS_DISPLAY2 display;              /* 0x18 */
    tGS_BGCOLOR bgcolor;               /* 0x20 */
} sceGsDispEnv;

typedef struct sceGsDrawEnv1 {
    sceGsFrame frame1;                 /* 0x00 */
    unsigned long frame1addr;          /* 0x08 */
    sceGsZbuf zbuf1;                   /* 0x10 */
    long zbuf1addr;                    /* 0x18 */
    sceGsReg xyoffset1;                /* 0x20 */
    long xyoffset1addr;                /* 0x28 */
    sceGsReg scissor1;                 /* 0x30 */
    long scissor1addr;                 /* 0x38 */
    sceGsReg prmodecont;               /* 0x40 */
    long prmodecontaddr;               /* 0x48 */
    sceGsReg colclamp;                 /* 0x50 */
    long colclampaddr;                 /* 0x58 */
    sceGsReg dthe;                     /* 0x60 */
    long dtheaddr;                     /* 0x68 */
    sceGsReg test1;                    /* 0x70 */
    long test1addr;                    /* 0x78 */
} sceGsDrawEnv1;

typedef struct sceGsDrawEnv2 {
    sceGsFrame frame2;                 /* 0x00 */
    unsigned long frame2addr;          /* 0x08 */
    sceGsZbuf zbuf2;                   /* 0x10 */
    long zbuf2addr;                    /* 0x18 */
    sceGsReg xyoffset2;                /* 0x20 */
    long xyoffset2addr;                /* 0x28 */
    sceGsReg scissor2;                 /* 0x30 */
    long scissor2addr;                 /* 0x38 */
    sceGsReg prmodecont;               /* 0x40 */
    long prmodecontaddr;               /* 0x48 */
    sceGsReg colclamp;                 /* 0x50 */
    long colclampaddr;                 /* 0x58 */
    sceGsReg dthe;                     /* 0x60 */
    long dtheaddr;                     /* 0x68 */
    sceGsReg test2;                    /* 0x70 */
    long test2addr;                    /* 0x78 */
} sceGsDrawEnv2;

typedef struct sceGsClear {
    sceGsReg testa;                    /* 0x00 */
    long testaaddr;                    /* 0x08 */
    sceGsReg prim;                     /* 0x10 */
    long primaddr;                     /* 0x18 */
    sceGsReg32 rgbaq;                  /* 0x1C */
    long rgbaqaddr;                    /* 0x24 */
    sceGsReg xyz2a;                    /* 0x28 */
    long xyz2aaddr;                    /* 0x30 */
    sceGsReg xyz2b;                    /* 0x38 */
    long xyz2baddr;                    /* 0x40 */
    sceGsReg testb;                    /* 0x48 */
    long testbaddr;                    /* 0x50 */
} sceGsClear;

typedef struct sceGifTag { unsigned __int64 d[2]; } sceGifTag;

typedef struct sceGsDBuffDc {
    sceGsDispEnv disp[2];              /* 0x000 */
    sceGifTag giftag0;                 /* 0x050 */
    sceGsDrawEnv1 draw01;              /* 0x060 */
    sceGsDrawEnv2 draw02;              /* 0x0E0 */
    sceGsClear clear0;                 /* 0x160 */
    sceGifTag giftag1;                 /* 0x1B8 */
    sceGsDrawEnv1 draw11;              /* 0x1C8 */
    sceGsDrawEnv2 draw12;              /* 0x248 */
    sceGsClear clear1;                 /* 0x2C8 */
} sceGsDBuffDc;

typedef union PBREG64 {
    unsigned __int64 d;
    unsigned int w[2];
    sceGsReg r;
    sceGsReg32 r32;
    sceGsFrame frame;
    sceGsZbuf zbuf;
    tGS_PMODE pmode;
    tGS_SMODE2 smode2;
    tGS_DISPFB2 dispfb;
    tGS_DISPLAY2 display;
    tGS_BGCOLOR bgcolor;
} PBREG64;

/* PBFRAMEBUF with each register as PBREG64 */
typedef struct PBFRAMEBUF_R {
    PBREG64 dma_tag;                   /* 0x00 */
    PBREG64 pad;                       /* 0x08 */
    PBREG64 gif_tag[2];                /* 0x10 */
    PBREG64 c1_frame[2];               /* 0x20 */
    PBREG64 c1_zbuf[2];                /* 0x30 */
    PBREG64 c1_xyoffset[2];            /* 0x40 */
    PBREG64 c1_scissor[2];             /* 0x50 */
    PBREG64 c1_fba[2];                 /* 0x60 */
    PBREG64 c2_frame[2];               /* 0x70 */
    PBREG64 c2_zbuf[2];                /* 0x80 */
    PBREG64 c2_xyoffset[2];            /* 0x90 */
    PBREG64 c2_scissor[2];             /* 0xA0 */
    PBREG64 c2_fba[2];                 /* 0xB0 */
    PBREG64 prmodecont[2];             /* 0xC0 */
    PBREG64 colclamp[2];               /* 0xD0 */
    PBREG64 dthe[2];                   /* 0xE0 */
    PBREG64 dimx[2];                   /* 0xF0 */
    PBREG64 scanmsk[2];                /* 0x100 */
    PBREG64 fogcol[2];                 /* 0x110 */
    PBREG64 pabe[2];                   /* 0x120 */
    PBREG64 texa[2];                   /* 0x130 */
    PBREG64 clr_test[2];               /* 0x140 */
    PBREG64 clr_prim[2];               /* 0x150 */
    PBREG64 clr_rgbaq[2];              /* 0x160 */
    PBREG64 clr_xyz2a[2];              /* 0x170 */
    PBREG64 clr_xyz2b[2];              /* 0x180 */
    PBREG64 c1_test[2];                /* 0x190 */
    PBREG64 c2_test[2];                /* 0x1A0 */
    PBREG64 end_packet[2];             /* 0x1B0 */
    PBREG64 o__pmode[2];               /* 0x1C0 */
    PBREG64 o__smode2;                 /* 0x1D0 */
    PBREG64 o__bgcolor;                /* 0x1D8 */
    PBREG64 o1_dispfb;                 /* 0x1E0 */
    PBREG64 o1_display;                /* 0x1E8 */
    PBREG64 o2_dispfb;                 /* 0x1F0 */
    PBREG64 o2_display;                /* 0x1F8 */
} PBFRAMEBUF_R;

void pbSetScreenSize(float width, float height, float zmax);

extern int screen_adjust_dx;
extern int screen_adjust_dy;
extern int screen_adjust_dw;
extern int screen_adjust_dh;
extern int video_mode;
extern int video_standard;
extern int video_width;
extern int video_height;
extern int video_frame_height;
extern char *MB_frame_mode_string;
extern char *MB_frame_mode_string_list[];
extern unsigned char pbColorClamp;
extern volatile unsigned int pb_swapping;
extern volatile unsigned int pb_swap_ok;

void pbFrameMode(PBFRAMEMODE mode, int doreset)
{
    PBGLOBAL *pbg_p;
    int fb_size;
    sceGsDBuffDc db_regs;
    {
    int standard;
    int ffmode;
    int z_size;
    int psm;
    int z_fmt;
    int height;
    int width;
    int interlace;

    pbg_p = pbg;
    standard = video_standard;
    pb_swap_ok = 0;
    while (pb_swapping)
        ;
    switch (mode) {
    case 3:
        pbSetScreenSize((float)video_width, (float)(video_frame_height / 2), 16777215.0f);
        width = video_width;
        height = video_height / 2;
        psm = 10;
        z_fmt = 0x31;
        interlace = 0;
        ffmode = 1;
        pbg_p->frame_p->flags = 2;
        break;
    case 4:
        pbSetScreenSize((float)video_width, (float)video_frame_height, 16777215.0f);
        width = video_width;
        height = video_height;
        psm = 10;
        z_fmt = 0x31;
        interlace = 1;
        ffmode = 0;
        pbg_p->frame_p->flags = 1;
        break;
    case 5:
        pbSetScreenSize((float)video_width, (float)(video_frame_height / 2), 65535.0f);
        width = video_width;
        height = video_height / 2;
        psm = 2;
        z_fmt = 0x32;
        interlace = 0;
        ffmode = 1;
        pbg_p->frame_p->flags = psm;
        break;
    case 6:
        pbSetScreenSize((float)video_width, (float)video_frame_height, 65535.0f);
        width = video_width;
        height = video_height;
        psm = 2;
        z_fmt = 0x32;
        interlace = 1;
        ffmode = 0;
        pbg_p->frame_p->flags = 1;
        break;
    case 1:
        pbg_p->frame_p->mode = mode;
        MB_frame_mode_string = MB_frame_mode_string_list[mode];
        return;
    default:
        return;
    }

    MB_frame_mode_string = MB_frame_mode_string_list[mode];
    fb_size = (((width + 63) >> 6) * height + 31) >> 5;
    z_size = (((width + 63) >> 6) * height + 31) >> 5;
    if (psm == 2 || psm == 10)
        fb_size = (fb_size + 1) >> 1;
    if (z_fmt == 0x32 || z_fmt == 0x3a)
        z_size = (z_size + 1) >> 1;
    pbg_p->frame_p->vram_tex_base = fb_size * 2 + z_size;
    pbg_p->frame_p->odd_frame = sceGsSyncV(0) == 0;
    if (doreset) {
        sceGsResetGraph(0, interlace, standard, ffmode);
        sceGsResetPath();
    }
    sceGsSetDefDBuffDc(&db_regs, psm, width, height, 3, z_fmt, 1);
    }

    {
        int i;

        for (i = 0; i < 2; i++) {
            PBFRAMEBUF_R *b;
            sceGsDispEnv *disp;
            sceGsDrawEnv1 *db_c1_draw;
            sceGsDrawEnv2 *db_c2_draw;
            sceGsClear *clr;

            b = (PBFRAMEBUF_R *)&pbg_p->frame_p->buf[i];
            disp = &db_regs.disp[i];
            db_c1_draw = i ? &db_regs.draw01 : &db_regs.draw11;
            db_c2_draw = i ? &db_regs.draw02 : &db_regs.draw12;
            clr = i ? &db_regs.clear0 : &db_regs.clear1;
            b->o__pmode[0].pmode = disp->pmode;
            b->o__pmode[1].pmode = disp->pmode;
            b->o__smode2.smode2 = disp->smode2;
            b->o__bgcolor.bgcolor = disp->bgcolor;
            b->o2_dispfb.dispfb = disp->dispfb;
            b->o2_display.display = disp->display;
            b->o1_dispfb.dispfb = disp->dispfb;
            b->o1_display.display = disp->display;

            if (video_mode == 0) {
                int dy;

                dy = screen_adjust_dy;
                b->o__pmode[0].pmode.EN1 = 1;
                b->o__pmode[0].pmode.EN2 = 1;
                b->o__pmode[0].pmode.ALP = 0x80;
                b->o__pmode[1].d = b->o__pmode[0].d;
                b->o1_dispfb.dispfb.DBX = 1;
                b->o1_dispfb.dispfb.DBY = 0;
                b->o1_display.display.MAGH = disp->display.MAGH;
                b->o1_display.display.MAGV = disp->display.MAGV;
                b->o1_display.display.DX = disp->display.DX + screen_adjust_dw + screen_adjust_dx;
                b->o1_display.display.DY = disp->display.DY + (dy + screen_adjust_dh);
                b->o1_display.display.DW = disp->display.DW - (screen_adjust_dw << 1) - 4;
                b->o1_display.display.DH = disp->display.DH - screen_adjust_dh * 2;
                b->o2_dispfb.dispfb.DBX = 1;
                b->o2_dispfb.dispfb.DBY = 1;
                b->o2_display.display.MAGH = disp->display.MAGH;
                b->o2_display.display.MAGV = disp->display.MAGV;
                b->o2_display.display.DX = disp->display.DX + disp->display.MAGH + 1 + screen_adjust_dw + screen_adjust_dx;
                b->o2_display.display.DY = disp->display.DY + (dy + screen_adjust_dh);
                b->o2_display.display.DW = disp->display.DW - (screen_adjust_dw << 1) - 4;
                b->o2_display.display.DH = disp->display.DH - screen_adjust_dh * 2 - 1;
            } else {
                int dx1, dx2, dy2, alp, alp2;

                alp = 0x80;
                alp2 = 0x80;
                dx1 = 1;
                dx2 = 0;
                dy2 = 0;
                if (video_mode <= 5) {
                    alp = (video_mode - 1) * 64;
                    alp2 = 256 - alp;
                    dx1 = 0;
                    if (alp > 255)
                        alp = 255;
                    if (alp2 > 255)
                        alp2 = 255;
                } else if (video_mode == 6) {
                    dx1 = 0;
                    dx2 = 1;
                } else if (video_mode == 7) {
                    dx1 = 0;
                    dx2 = 0;
                    dy2 = 1;
                } else if (video_mode == 10) {
                    alp = 0x40;
                    alp2 = 0xc0;
                } else if (video_mode == 11) {
                    alp = 0xc0;
                    alp2 = 0x40;
                }
                if (video_mode == 8) {
                    b->o__pmode[0].pmode.EN1 = 1;
                    b->o__pmode[0].pmode.EN2 = 1;
                    b->o__pmode[0].pmode.MMOD = 1;
                    b->o__pmode[0].pmode.ALP = 0x80;
                    b->o__pmode[1].d = b->o__pmode[0].d;
                    b->o2_display.display.DH = disp->display.DH - 1;
                } else if (video_mode == 9) {
                    b->o2_dispfb.dispfb.DBX = 0;
                    b->o2_dispfb.dispfb.DBY = 1;
                    b->o2_display.display.DH = disp->display.DH - 1;
                } else {
                    b->o__pmode[0].pmode.EN1 = 1;
                    b->o__pmode[0].pmode.EN2 = 1;
                    b->o__pmode[0].pmode.ALP = alp;
                    b->o__pmode[1].pmode.EN1 = 1;
                    b->o__pmode[1].pmode.EN2 = 1;
                    b->o__pmode[1].pmode.ALP = alp2;
                    b->o1_dispfb.dispfb.DBX = 0;
                    b->o1_dispfb.dispfb.DBY = 0;
                    b->o1_display.display.MAGH = disp->display.MAGH;
                    b->o1_display.display.MAGV = disp->display.MAGV;
                    b->o1_display.display.DX = disp->display.DX + (disp->display.MAGH + 1) * dx1;
                    b->o1_display.display.DY = disp->display.DY;
                    b->o1_display.display.DW = disp->display.DW;
                    b->o1_display.display.DH = disp->display.DH;
                    b->o2_dispfb.dispfb.DBX = 0;
                    b->o2_dispfb.dispfb.DBY = 1;
                    b->o2_display.display.MAGH = disp->display.MAGH;
                    b->o2_display.display.MAGV = disp->display.MAGV;
                    b->o2_display.display.DX = disp->display.DX + (disp->display.MAGH + 1) * dx2;
                    b->o2_display.display.DY = disp->display.DY + (disp->display.MAGV + 1) * dy2;
                    b->o2_display.display.DW = disp->display.DW;
                    b->o2_display.display.DH = disp->display.DH - 1;
                }
            }

            b->c1_frame[0].frame = db_c1_draw->frame1;
            b->c1_zbuf[0].zbuf = db_c1_draw->zbuf1;
            b->c1_xyoffset[0].r = db_c1_draw->xyoffset1;
            b->c1_scissor[0].r = db_c1_draw->scissor1;
            b->c1_test[0].r = db_c1_draw->test1;
            b->c2_frame[0].frame = db_c2_draw->frame2;
            b->c2_zbuf[0].zbuf = db_c2_draw->zbuf2;
            b->c2_xyoffset[0].r = db_c2_draw->xyoffset2;
            b->c2_scissor[0].r = db_c2_draw->scissor2;
            b->c2_test[0].r = db_c2_draw->test2;
            b->prmodecont[0].r = db_c1_draw->prmodecont;
            b->colclamp[0].r = db_c1_draw->colclamp;
            if (b->colclamp[0].d & 1)
                pbColorClamp = 1;
            else
                pbColorClamp = 0;
            b->dthe[0].r = db_c1_draw->dthe;
            b->c1_fba[0].d = 0;
            b->c2_fba[0].d = 0;
            b->dimx[0].w[0] = 0x71603524;
            b->dimx[0].w[1] = 0x60712435;
            b->scanmsk[0].d = 0;
            b->fogcol[0].d = 0xffffff;
            b->pabe[0].d = 0;
            b->texa[0].w[0] = 0;
            b->texa[0].w[1] = 0x80;
            b->clr_test[0].r = clr->testa;
            b->clr_prim[0].r = clr->prim;
            b->clr_rgbaq[0].r32 = clr->rgbaq;
            b->clr_xyz2a[0].r = clr->xyz2a;
            b->clr_xyz2b[0].r = clr->xyz2b;
            b->c1_frame[1].d = 0x4c;
            b->c1_zbuf[1].d = 0x4e;
            b->c1_xyoffset[1].d = 0x18;
            b->c1_scissor[1].d = 0x40;
            b->c1_fba[1].d = 0x4a;
            b->c1_test[1].d = 0x47;
            b->c2_frame[1].d = 0x4d;
            b->c2_zbuf[1].d = 0x4f;
            b->c2_xyoffset[1].d = 0x19;
            b->c2_scissor[1].d = 0x41;
            b->c2_fba[1].d = 0x4b;
            b->c2_test[1].d = 0x48;
            b->prmodecont[1].d = 0x1a;
            b->colclamp[1].d = 0x46;
            b->dthe[1].d = 0x45;
            b->dimx[1].d = 0x44;
            b->scanmsk[1].d = 0x22;
            b->fogcol[1].d = 0x3d;
            b->pabe[1].d = 0x49;
            b->texa[1].d = 0x3b;
            b->clr_test[1].d = 0x47;
            b->clr_prim[1].d = 0;
            b->clr_rgbaq[1].d = 1;
            b->clr_xyz2a[1].d = 5;
            b->clr_xyz2b[1].d = 5;
            b->pad.d = 0;
            b->gif_tag[0].w[0] = 0x8019;
            b->gif_tag[0].w[1] = 0x10000000;
            b->gif_tag[1].d = 0xe;
            b->dma_tag.w[0] = 0x7000001a;
            b->dma_tag.w[1] = 0;
        }
    }

    {
        PBFRAMEBUF_R *b = (PBFRAMEBUF_R *)pbg_p->frame_p->buf;
        int fb2 = fb_size * 2;

        b[0].o1_dispfb.dispfb.FBP = fb_size;
        b[0].o2_dispfb.dispfb.FBP = fb_size;
        b[0].c1_frame[0].frame.FBP = 0;
        b[0].c2_frame[0].frame.FBP = 0;
        b[0].c1_zbuf[0].zbuf.ZBP = fb2;
        b[0].c2_zbuf[0].zbuf.ZBP = fb2;
        b = (PBFRAMEBUF_R *)&pbg_p->frame_p->buf[1];
        b->o1_dispfb.dispfb.FBP = 0;
        b->o2_dispfb.dispfb.FBP = 0;
        b->c1_frame[0].frame.FBP = fb_size;
        b->c2_frame[0].frame.FBP = fb_size;
        b->c1_zbuf[0].zbuf.ZBP = fb2;
        b->c2_zbuf[0].zbuf.ZBP = fb2;
    }

    pbg_p->frame_p->mode = mode;
    sceGsPutDispEnv(0);
    pbg_p->frame_p->reset = 0;
    pb_swap_ok = 1;
}
