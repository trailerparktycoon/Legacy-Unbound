/* code\mb\pb_frame.c: MBInitFrameMode to pbFrameDebugSet (pbFrameMode,
 * after pbScreenSetAdjust, is not matched yet). */
#include "mb/pb_window.h"
#include "mb/pb_modules.h"

typedef enum PBONOFF { PBONOFF_FORCE_INT = 0x7fffffff } PBONOFF;

/* The GS output registers of the frame packet, as the PDB's bitfields. */
typedef struct tGS_PMODE {
    unsigned int EN1 : 1, EN2 : 1, CRTMD : 3, MMOD : 1, AMOD : 1, SLBG : 1, ALP : 8, p0 : 16;
    unsigned int p1;
} tGS_PMODE;
typedef struct tGS_DISPFB {
    unsigned int FBP : 9, FBW : 6, PSM : 5, p0 : 12;
    unsigned int DBX : 11, DBY : 11, p1 : 10;
} tGS_DISPFB;
typedef struct tGS_DISPLAY {
    unsigned int DX : 12, DY : 11, MAGH : 4, MAGV : 2, p0 : 3;
    unsigned int DW : 12, DH : 11, p1 : 9;
} tGS_DISPLAY;
typedef union PBGSPMODE { unsigned int w[2]; unsigned __int64 d; tGS_PMODE b; } PBGSPMODE;
typedef union PBGSDISPFB { unsigned int w[2]; unsigned __int64 d; tGS_DISPFB b; } PBGSDISPFB;
typedef union PBGSDISPLAY { unsigned int w[2]; unsigned __int64 d; tGS_DISPLAY b; } PBGSDISPLAY;

/* PBFRAMEBUF as the PDB's union view; only the output registers are used here. */
typedef struct PBFRAMEBUF_U {
    unsigned __int64 packet[0x38];     /* 0x000 dma_tag to end_packet */
    PBGSPMODE o__pmode[2];             /* 0x1C0 */
    unsigned __int64 o__smode2;        /* 0x1D0 */
    unsigned __int64 o__bgcolor;       /* 0x1D8 */
    PBGSDISPFB o1_dispfb;              /* 0x1E0 */
    PBGSDISPLAY o1_display;            /* 0x1E8 */
    PBGSDISPFB o2_dispfb;              /* 0x1F0 */
    PBGSDISPLAY o2_display;            /* 0x1F8 */
} PBFRAMEBUF_U;

typedef struct PBFRAMEOUTDB {
    PBONOFF on;                        /* 0x00 */
    int fbp_buf0;                      /* 0x04 */
    int fbp_buf1;                      /* 0x08 */
    int fbw;                           /* 0x0C */
    int psm;                           /* 0x10 */
    int dbx;                           /* 0x14 */
    int dby;                           /* 0x18 */
    int dx;                            /* 0x1C */
    int dy;                            /* 0x20 */
    int magh;                          /* 0x24 */
    int magv;                          /* 0x28 */
    int dw;                            /* 0x2C */
    int dh;                            /* 0x30 */
    float pixel_width_ref;             /* 0x34 */
    float line_height_ref;             /* 0x38 */
} PBFRAMEOUTDB;

typedef struct PBFRAMEINFO {
    volatile int current_display_buf;  /* 0x00 */
    unsigned char alpha;               /* 0x04 */
    PBONOFF interlace;                 /* 0x08 */
    PBONOFF every_line;                /* 0x0C */
    PBFRAMEBUF *buf;                   /* 0x10 */
    PBFRAMEBUF_U *buf_u;               /* 0x14 */
    PBFRAMEOUTDB out1;                 /* 0x18 */
    PBFRAMEOUTDB out2;                 /* 0x54 */
} PBFRAMEINFO;

typedef struct PBFRAMEDEBUG {
    PBONOFF enable;                    /* 0x00 */
    PBONOFF show_draw_buffer;          /* 0x04 */
    PBONOFF show_z_buffer;             /* 0x08 */
    PBONOFF show_a_eq_1;               /* 0x0C */
    PBONOFF grab_frminfo;              /* 0x10 */
    PBONOFF use_frminfo;               /* 0x14 */
    PBFRAMEINFO frminfo;               /* 0x18 */
} PBFRAMEDEBUG;

int sceGsSyncV(int mode);
void MBBlitUpdateWindow(float scalex, float scaley);
void MBFontUpdateWindow(float scalex, float scaley);
void pbSetupFrameSize(void);

extern PBFRAMEBUF double_buf[2];
extern PBFRAMEBUF **pb_cfrm_ptr;
extern PBFRAMEDEBUG *pb_frame_debug;

void MBInitFrameMode(void)
{
    PBGLOBAL *g = pbg;

    g->frame_p->buf = double_buf;
    g->cfrm_p = g->frame_p->buf;
    *pb_cfrm_ptr = g->frame_p->buf;
    g->frame_p->center_x = 2048.0f;
    g->frame_p->center_y = (video_frame_height - video_height) / 2 + 2048.0;
    g->frame_p->frame_cnt = 0;
    g->frame_p->odd_frame = sceGsSyncV(0) == 0;
    g->frame_p->mode = 0;
    g->frame_p->new_mode = 4;
    g->frame_p->default_mode = 4;
    pb_frame_debug->frminfo.buf = double_buf;
    pb_frame_debug->frminfo.buf_u = (PBFRAMEBUF_U *)double_buf;
}

int MBScreenWidth(void)
{
    return pbg->frame_p->width;
}

int MBScreenHeight(void)
{
    return pbg->frame_p->height;
}

void pbSetupFrameSize(void)
{
    PBGLOBAL *g = pbg;
    float old_x = g->blit_p->scale_x;
    float old_y = g->blit_p->scale_y;
    float rx, ry;

    g->blit_p->scale_x = g->frame_p->width * 16.0 / g->frame_p->virtual_width;
    g->blit_p->scale_y = g->frame_p->height * 16.0 / g->frame_p->virtual_height;
    g->blit_p->screen_left = (g->frame_p->center_x - g->frame_p->width / 2) * 16.0;
    g->blit_p->screen_top = (g->frame_p->center_y - g->frame_p->height / 2) * 16.0;
    g->blit_p->screen_width = g->frame_p->width * 16.0;
    g->blit_p->screen_height = g->frame_p->height * 16.0;
    if (g->blit_p->scale_x != old_x || g->blit_p->scale_y != old_y) {
        ry = 1.0f / old_y;
        rx = 1.0f / old_x;
        MBBlitUpdateWindow(rx * g->blit_p->scale_x, ry * g->blit_p->scale_y);
        MBFontUpdateWindow(rx * g->blit_p->scale_x, ry * g->blit_p->scale_y);
    }
    g->frame_p->dirty = 1;
}

void pbSetVirtualScreenSize(float virtual_width, float virtual_height)
{
    PBGLOBAL *g = pbg;

    g->frame_p->virtual_width = (int)virtual_width;
    g->frame_p->virtual_height = (int)virtual_height;
}

void pbSetScreenSize(float width, float height, float zmax)
{
    PBGLOBAL *g = pbg;

    g->frame_p->width = (int)width;
    g->frame_p->height = (int)height;
    g->frame_p->zmin = 1;
    g->frame_p->zmax = (int)zmax;
    if (!g->frame_p->virtual_width || !g->frame_p->virtual_height) {
        pbSetVirtualScreenSize(512.0f, 384.0f);
    }
    pbSetupFrameSize();
}

#define GRAB_OUT(o, r)                              \
    fi->o.fbp_buf0 = bu[0].r##_dispfb.b.FBP;        \
    fi->o.fbp_buf1 = bu[1].r##_dispfb.b.FBP;        \
    fi->o.fbw = bu[0].r##_dispfb.b.FBW;             \
    fi->o.psm = bu[0].r##_dispfb.b.PSM;             \
    fi->o.dbx = bu[0].r##_dispfb.b.DBX;             \
    fi->o.dby = bu[0].r##_dispfb.b.DBY;             \
    fi->o.dx = bu[0].r##_display.b.DX;              \
    fi->o.dy = bu[0].r##_display.b.DY;              \
    fi->o.magh = bu[0].r##_display.b.MAGH;          \
    fi->o.magv = bu[0].r##_display.b.MAGV;          \
    fi->o.dw = bu[0].r##_display.b.DW;              \
    fi->o.dh = bu[0].r##_display.b.DH

void pbFrameDebugGrab(void)
{
    PBFRAMEINFO *fi = &pb_frame_debug->frminfo;
    PBFRAMEBUF_U *bu;

    if (fi->buf) {
        bu = fi->buf_u;
        GRAB_OUT(out1, o1);
        GRAB_OUT(out2, o2);
        fi->out1.on = bu[0].o__pmode[0].b.EN1;
        fi->out2.on = bu[0].o__pmode[0].b.EN2;
        fi->alpha = bu[0].o__pmode[0].b.ALP;
        fi->interlace = fi->buf->o__smode2 & 1;
        fi->every_line = fi->buf->o__smode2 & 2;
        fi->out1.pixel_width_ref = (float)fi->out1.dw / fi->out1.magh;
        fi->out1.line_height_ref = (float)fi->out1.dh / fi->out1.magv;
        fi->out2.pixel_width_ref = (float)fi->out2.dw / fi->out2.magh;
        fi->out2.line_height_ref = (float)fi->out2.dh / fi->out2.magv;
    }
}

#define SET_OUT(n, o, r, fbp)                               \
    fi->buf_u[n].r##_dispfb.b.FBP = fi->o.fbp;              \
    fi->buf_u[n].r##_dispfb.b.FBW = fi->o.fbw;              \
    fi->buf_u[n].r##_dispfb.b.PSM = fi->o.psm;              \
    fi->buf_u[n].r##_dispfb.b.DBX = fi->o.dbx;              \
    fi->buf_u[n].r##_dispfb.b.DBY = fi->o.dby;              \
    fi->buf_u[n].r##_display.b.DX = fi->o.dx;               \
    fi->buf_u[n].r##_display.b.DY = fi->o.dy;               \
    fi->buf_u[n].r##_display.b.MAGH = fi->o.magh;           \
    fi->buf_u[n].r##_display.b.MAGV = fi->o.magv;           \
    fi->buf_u[n].r##_display.b.DW = fi->o.dw;               \
    fi->buf_u[n].r##_display.b.DH = fi->o.dh

void pbFrameDebugSet(void)
{
    PBFRAMEINFO *fi;

    if (pb_frame_debug->use_frminfo) {
        fi = &pb_frame_debug->frminfo;
        if (fi->buf) {
            fi->out1.pixel_width_ref = (float)fi->out1.dw / fi->out1.magh;
            fi->out1.line_height_ref = (float)fi->out1.dh / fi->out1.magv;
            fi->out2.pixel_width_ref = (float)fi->out2.dw / fi->out2.magh;
            fi->out2.line_height_ref = (float)fi->out2.dh / fi->out2.magv;
            SET_OUT(0, out1, o1, fbp_buf0);
            SET_OUT(0, out2, o2, fbp_buf0);
            SET_OUT(1, out1, o1, fbp_buf1);
            SET_OUT(1, out2, o2, fbp_buf1);
            fi->buf_u[0].o__pmode[0].b.EN1 = fi->out1.on;
            fi->buf_u[0].o__pmode[0].b.EN2 = fi->out2.on;
            fi->buf_u[0].o__pmode[0].b.ALP = fi->alpha;
            fi->buf_u[0].o__pmode[1].d = fi->buf_u[0].o__pmode[0].d;
            fi->buf_u[1].o__pmode[0].b.EN1 = fi->out1.on;
            fi->buf_u[1].o__pmode[0].b.EN2 = fi->out2.on;
            fi->buf_u[1].o__pmode[0].b.ALP = fi->alpha;
            fi->buf_u[1].o__pmode[1].d = fi->buf_u[1].o__pmode[0].d;
            fi->buf[0].o__smode2 &= ~3;
            fi->buf[0].o__smode2 |= fi->interlace;
            fi->buf[0].o__smode2 |= fi->every_line << 1;
            fi->buf[1].o__smode2 &= ~3;
            fi->buf[1].o__smode2 |= fi->interlace;
            fi->buf[1].o__smode2 |= fi->every_line << 1;
        }
    }
}
