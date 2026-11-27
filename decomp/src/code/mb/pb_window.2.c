/* code\mb\pb_window.c, continued: the window setup helpers, pbInitProjection,
 * pbInitWindow, pbResetWindow, pbProjCalc, pbUpdateMatricies and
 * pbWinSetup. One unit, since the static helpers take register
 * arguments. */
#include "mb/pb_window.h"
#include "mb/pb_modules.h"

double sin(double);
double cos(double);
double atan(double);
double atan2(double, double);
double sqrt(double);
#pragma intrinsic(sin, cos, atan, atan2, sqrt)

typedef struct PBVUCODEINFO PBVUCODEINFO;

struct PBGLOBAL_WINDOW {
    PBWINDOW *list;                    /* 0x00 */
    int count;                         /* 0x04 */
    PBVUCODEINFO *current_vu0_code;    /* 0x08 */
    PBVUCODEINFO *current_vu1_code;    /* 0x0C */
};

/* the Xbox D3DVIEWPORT8 the renderer sets up */
typedef struct DEFVIEWPORT {
    unsigned int X;
    unsigned int Y;
    unsigned int Width;
    unsigned int Height;
    float MinZ;
    float MaxZ;
} DEFVIEWPORT;

/* folded into AudioEndGame by the retail link: an empty debug printf */
void AudioEndGame(const char *fmt, ...);

void MBWindowClip(float clip_width, float clip_height, float near_z, float far_z);
void pbInitCamera(void);
void pbCameraCalc(void);
void pbResetDORegs(void);
void *pbSPBufMalloc(void);

void sceVu0CopyVector(float *v0, float *v1);
void sceVu0CopyVectorXYZ(float *v0, float *v1);
void sceVu0ScaleVectorXYZ(float *v0, float *v1, float t);
void sceVu0UnitMatrix(float (*m)[4]);
void sceVu0CopyMatrix(float (*m0)[4], float (*m1)[4]);
void sceVu0MulMatrix(float (*m0)[4], float (*m1)[4], float (*m2)[4]);
void sceVu0NormalLightMatrix(float (*m)[4], float *l0, float *l1, float *l2);
void sceVu0LightColorMatrix(float (*m)[4], float *c0, float *c1, float *c2, float *a);
void OptMathCopyMatrix3By4(float (*mOut)[4], float (*mIn)[4]);

/* pb_window.obj's .bss (0x1526F8-0x152E24). cl lays out the uninitialised
 * statics first (vinit_static, pbWinSetup's, among them) and then the ones
 * with a zero initialiser in source order, which gives the retail layout:
 * matmode, pb_print_cam_ang and the static locals cnt and blacklight last.
 * matmode is kept by its initialiser; nothing in the retail image reads it
 * (pbWindowZoom, which the link dropped, may have). */
static VU1NEWMTXPACKET pb_scrn_clip_mtx_pkt;
static VU1NEWMTXREF pb_scrn_clip_mtx_ref;
static VU1NEWMTXPACKET pb_gard_clip_mtx_pkt;
static PBWINDOW window_list[1];
static VU1NEWMTXREF pb_gard_clip_mtx_ref;
static int matmode = 0;
int pb_print_cam_ang = 0;

extern PBGLOBAL_WINDOW pb_global_window;
extern PBWINDOW **pb_cwin_ptr;
extern PBWINDEBUG *pb_window_debug;
extern float pbw_LightDir[4][4];
extern float pbw_LightColor[4][4];
extern float PersMat[4][4];
extern float ScreenHeightScale;
extern DEFVIEWPORT DefaultViewport;
extern int pb_use_dma_scheduler_obj_safe;
extern int pb_old_scrn_clip;
extern char v1Cl_JT_getMtx[];
extern char v1Cl_Init[];
extern float unit_vec4_0012FB34[4]; /* setupMatrices' static unit_vec4 (a data unit) */
extern char lbl_0012FAEC[]; /* "MBSetCurrentWindow: Bad window id.\n" */
extern char lbl_0012FB10[]; /* the camera angle debug printf */

static void pbWinSetupPosLights(VU1INITPACKET *vinit)
{
    PBGLOBAL *g = pbg;
    PBPOSLIGHT *l;
    int cnt = 0;
    float xz;

    for (l = g->attribute_p->plight_list; l; l = l->next) {
        PBPOSLIGHTVU *vu = &g->attribute_p->plights_vu[cnt];

        sceVu0CopyVectorXYZ(vu->pos, l->pos);
        sceVu0ScaleVectorXYZ(vu->color, l->color, 128.0f);
        vu->pos[3] = 1.0f / (l->radius * l->radius);
        vu->color[3] = g->attribute_p->scale_plights * l->atten;
        g->attribute_p->plights_radius[cnt] = l->radius;
        cnt++;
    }
    g->attribute_p->nplights = cnt;

    xz = sqrt(g->cwin_p->cam_look[0] * g->cwin_p->cam_look[0] +
              g->cwin_p->cam_look[2] * g->cwin_p->cam_look[2]);
    g->cwin_p->cam_pitch = atan(g->cwin_p->cam_look[1] / xz);
    g->cwin_p->cam_yaw = atan2(g->cwin_p->cam_look[0], g->cwin_p->cam_look[2]);
    g->cwin_p->cam_pitch = g->cwin_p->cam_pitch * 0.31830988614222805;
    g->cwin_p->cam_yaw = g->cwin_p->cam_yaw * 0.15915494307111402;
    if (pb_print_cam_ang) {
        static int cnt = 0;

        if (++cnt > 20) {
            cnt = 0;
            AudioEndGame(lbl_0012FB10, g->cwin_p->cam_pitch, g->cwin_p->cam_yaw);
        }
    }
}

static void pbWinSetupDirLights(VU1INITPACKET *vinit)
{
    PBGLOBAL *pbg_p = pbg;
    PBDIRLIGHT *lights[3];
    int i;
    static PBDIRLIGHT blacklight = {0};

    for (i = 0; i < pbg_p->attribute_p->ndlights; i++)
        lights[i] = &pbg_p->attribute_p->dlights[i];
    for (; i < 3; i++)
        lights[i] = &blacklight;
    sceVu0NormalLightMatrix(vinit->normal_light_mtx, lights[0]->dir,
                            lights[1]->dir, lights[2]->dir);
    sceVu0LightColorMatrix(vinit->light_color_mtx, lights[0]->color,
                           lights[1]->color, lights[2]->color,
                           pbg_p->attribute_p->amb.color);
    OptMathCopyMatrix3By4(pbw_LightDir, vinit->normal_light_mtx);
    sceVu0CopyMatrix(pbw_LightColor, vinit->light_color_mtx);
}

static void calcMatrices(void)
{
    PBGLOBAL *g = pbg;

    sceVu0MulMatrix(g->cwin_p->world_npc, g->cwin_p->projection, g->cwin_p->camera);
    sceVu0MulMatrix(g->cwin_p->world_screen, g->cwin_p->viewport, g->cwin_p->world_npc);
    sceVu0MulMatrix(g->cwin_p->world_clip, g->cwin_p->clipport, g->cwin_p->world_npc);
}

static void setupMatrices(VU1INITPACKET *vinit, VU1NEWMTXPACKET *g_clip,
                          VU1NEWMTXPACKET *s_clip)
{
    PBGLOBAL *g = pbg;

    calcMatrices();
    sceVu0CopyVector(vinit->clip2npc, g->cwin_p->clip2npc);
    sceVu0CopyVector(g_clip->clip2npc, g->cwin_p->clip2npc);
    sceVu0CopyVector(s_clip->clip2npc, unit_vec4_0012FB34);
    sceVu0CopyVector(vinit->npc2screen[0], g->cwin_p->npc2screen[0]);
    sceVu0CopyVector(g_clip->npc2screen[0], g->cwin_p->npc2screen[0]);
    sceVu0CopyVector(s_clip->npc2screen[0], g->cwin_p->npc2screen[0]);
    sceVu0CopyVector(vinit->npc2screen[2], g->cwin_p->npc2screen[2]);
    sceVu0CopyVector(g_clip->npc2screen[2], g->cwin_p->npc2screen[2]);
    sceVu0CopyVector(s_clip->npc2screen[2], g->cwin_p->npc2screen[2]);
    sceVu0CopyVector(vinit->clip2screen[0], g->cwin_p->clip2screen[0]);
    sceVu0CopyVector(g_clip->clip2screen[0], g->cwin_p->clip2screen[0]);
    sceVu0CopyVector(s_clip->clip2screen[0], g->cwin_p->npc2screen[0]);
    sceVu0CopyVector(vinit->clip2screen[2], g->cwin_p->clip2screen[2]);
    sceVu0CopyVector(g_clip->clip2screen[2], g->cwin_p->clip2screen[2]);
    sceVu0CopyVector(s_clip->clip2screen[2], g->cwin_p->npc2screen[2]);
    sceVu0CopyMatrix(vinit->world_clip_mtx, g->cwin_p->world_clip);
    sceVu0CopyMatrix(g_clip->world_clip_mtx, g->cwin_p->world_clip);
    sceVu0CopyMatrix(s_clip->world_clip_mtx, g->cwin_p->world_npc);
}

static void setupClipMtxPkt(VU1NEWMTXREF *ref, VU1NEWMTXPACKET *pkt)
{
    ref->dma_tag.u32[0] = 0x3000000a;
    ref->dma_tag.u32[1] = (unsigned int)(uintptr_t)pkt; /* PS2 DMA tag word; nothing reads it back */
    ref->cycl = 0x1000404;
    ref->flushe = 0x10000000;
    pkt->pad0 = 0;
    pkt->pad1 = 0;
    pkt->pad2 = 0;
    pkt->unpack = 0x6c090000;
}

static void calcZoom(void *pv)
{
    PROJCALCINFO *p = pv;
    float sx, sy, tx, ty;

    if (pb_window_debug->enable == 2) {
        sx = p->vp_sx;
        sy = p->vp_sy;
        p->vp_sx = pb_window_debug->x_scale * p->vp_sx;
        p->vp_sy = pb_window_debug->y_scale * p->vp_sy;
        ty = pb_window_debug->y_scale - 1.0f - pb_window_debug->y_offset * 2.0f;
        tx = pb_window_debug->x_scale - 1.0f - pb_window_debug->x_offset * 2.0f;
        p->vp_tx += tx * sx;
        p->vp_ty += ty * sy;
    }
}

static void debugShrink(float *l, float *r, float *t, float *b, float *cw, float *ch)
{
    PBGLOBAL *g = pbg;
    float s;

    if (pb_window_debug->enable) {
        s = (1.0 - pb_window_debug->win_scrn_scale) * 0.5;
        if (pb_window_debug->win_scrn_scale != 0.0) {
            *l = g->frame_p->width * s;
            *r = g->frame_p->width * (1.0f - s);
            *t = g->frame_p->height * s;
            *b = g->frame_p->height * (1.0f - s);
        }
        if (pb_window_debug->clip_scrn_scale != 0.0) {
            *cw = g->frame_p->width * pb_window_debug->clip_scrn_scale;
            *ch = g->frame_p->height * pb_window_debug->clip_scrn_scale;
        }
    }
}

static void debugScissor(VU1INITPACKET *vinit)
{
    PBGLOBAL *g = pbg;
    int scax0, scay0, scax1, scay1;
    float l, r, t, b, cw, ch;

    if (pb_window_debug->enable) {
        if (pb_window_debug->scissor_fullscreen) {
            scax0 = 0;
            scax1 = g->frame_p->width;
            scay0 = 0;
            scay1 = g->frame_p->height;
        } else if (pb_window_debug->win_scrn_scale != 0.0f) {
            debugShrink(&l, &r, &t, &b, &cw, &ch);
            scax0 = (int)l;
            scax1 = (int)r;
            scay0 = (int)t;
            scay1 = (int)b;
        }
        vinit->scissor_1.u32[0] = scax1 << 16 | scax0;
        vinit->scissor_1.u32[1] = scay1 << 16 | scay0;
        vinit->scissor_2.u32[0] = scax1 << 16 | scax0;
        vinit->scissor_2.u32[1] = scay1 << 16 | scay0;
    }
}

/* The retail image inlines these here: copies of pb_window.c's
 * MBWindowViewport and MBWindowProjection, and MBSetCurrentWindow, which
 * the link dropped otherwise. */
static void MBWindowViewport(float left, float right, float top, float bottom)
{
    PBGLOBAL *g = pbg;

    g->cwin_p->left = left;
    g->cwin_p->right = right;
    g->cwin_p->top = top;
    g->cwin_p->bottom = bottom;
    g->cwin_p->proj_dirty = 1;
}

static void MBWindowProjection(float view_angle_horiz, float aspect)
{
    PBGLOBAL *g = pbg;

    if (aspect <= 0.0f)
        aspect = 1.0f;
    g->cwin_p->aspect = aspect;
    g->cwin_p->view_angle_horiz = view_angle_horiz;
    g->cwin_p->proj_dirty = 1;
}

static void MBSetCurrentWindow(int win_id)
{
    PBGLOBAL *g = pbg;

    if (g->window_p->count <= win_id) {
        AudioEndGame(lbl_0012FAEC);
    } else {
        g->cwin_p = &g->window_p->list[win_id];
        *pb_cwin_ptr = &g->window_p->list[win_id];
    }
}

void pbInitProjection(void)
{
    PBGLOBAL *g = pbg;

    if (g->cwin_p == 0)
        g->cwin_p = g->window_p->list;
    MBWindowViewport(0.0f, 0.0f, 0.0f, 0.0f);
    MBWindowProjection(90.0f, 1.0f);
    MBWindowClip(2047.0f, 2047.0f, 1.0f, 65536.0f);
}

void pbInitWindow(void)
{
    PBGLOBAL *g = pbg;

    g->window_p = &pb_global_window;
    pb_global_window.list = window_list;
    g->window_p->count = 1;
    g->window_p->current_vu0_code = 0;
    g->window_p->current_vu1_code = 0;
    MBSetCurrentWindow(0);
    pbInitProjection();
    pbInitCamera();
}

void pbResetWindow(void)
{
    PBGLOBAL *g = pbg;

    if (g->window_p == 0)
        g->window_p = &pb_global_window;
    g->window_p->list = window_list;
    g->window_p->count = 1;
    g->window_p->current_vu0_code = 0;
    g->window_p->current_vu1_code = 0;
    MBSetCurrentWindow(0);
    pbInitProjection();
    pbInitCamera();
}

void pbProjCalc(void)
{
    PBGLOBAL *g = pbg;
    PROJCALCINFO p;

    p.frm_width = (float)g->frame_p->width;
    p.frm_height = (float)g->frame_p->height;
    p.left_x = (g->cwin_p->left < 0.0f ? p.frm_width : 0.0f) + g->cwin_p->left;
    p.right_x = (g->cwin_p->right < 0.0f ? 0.0f : p.frm_width) - g->cwin_p->right;
    p.top_y = (g->cwin_p->top < 0.0f ? p.frm_height : 0.0f) + g->cwin_p->top;
    p.bottom_y = (g->cwin_p->bottom < 0.0f ? 0.0f : p.frm_height) - g->cwin_p->bottom;
    p.view_angle_horiz = g->cwin_p->view_angle_horiz;
    p.clip_width = g->cwin_p->clip_width;
    p.clip_height = g->cwin_p->clip_height;
    p.zmin = (float)g->frame_p->zmin;
    p.zmax = (float)g->frame_p->zmax;
    p.FarPlane = g->cwin_p->far_z;
    p.NearPlane = g->cwin_p->near_z;

    g->cwin_p->scissor.SCAX0 = p.left_x;
    g->cwin_p->scissor.SCAX1 = p.right_x;
    g->cwin_p->scissor.SCAY0 = p.top_y;
    g->cwin_p->scissor.SCAY1 = p.bottom_y;
    if (pb_window_debug->enable)
        debugShrink(&p.left_x, &p.right_x, &p.top_y, &p.bottom_y,
                    &p.clip_width, &p.clip_height);

    p.win_width = p.right_x - p.left_x;
    p.win_height = p.bottom_y - p.top_y;
    p.center_x = (p.right_x + p.left_x - p.frm_width) * 0.5f;
    p.center_y = (p.bottom_y + p.top_y - p.frm_height) * 0.5f;
    p.center_x += g->frame_p->center_x;
    p.center_y += g->frame_p->center_y;
    p.aspect = g->cwin_p->aspect / p.win_height * p.win_width;
    if (g->frame_p->flags & 2)
        p.aspect *= 2.0f;

    p.hva_ang_x = p.view_angle_horiz * 0.008726646261111111;
    p.hva_sin_x = sin(p.hva_ang_x);
    p.hva_cos_x = cos(p.hva_ang_x);
    p.hva_tan_x = p.hva_sin_x / p.hva_cos_x;
    p.hva_tan_y = p.hva_tan_x / p.aspect;
    p.hva_ang_y = atan(p.hva_tan_y);
    p.hva_sin_y = sin(p.hva_ang_y);
    p.hva_cos_y = cos(p.hva_ang_y);
    p.hva_cot_x = 1.0f / p.hva_tan_x;
    p.hva_cot_y = 1.0f / p.hva_tan_y;
    p.pr_sx = p.hva_cot_x;
    p.pr_sy = p.hva_cot_y;
    p.pr_a = p.NearPlane * p.FarPlane * -2.0f / (p.FarPlane - p.NearPlane);
    p.pr_b = (p.NearPlane + p.FarPlane) / (p.FarPlane - p.NearPlane);
    g->cwin_p->hva_sin_x = p.hva_sin_x;
    g->cwin_p->hva_cos_x = p.hva_cos_x;
    g->cwin_p->hva_sin_y = p.hva_sin_y;
    g->cwin_p->hva_cos_y = p.hva_cos_y;

    sceVu0UnitMatrix(g->cwin_p->projection);
    g->cwin_p->projection[0][0] = p.hva_cot_x;
    g->cwin_p->projection[1][1] = -p.hva_cot_y;
    g->cwin_p->projection[2][2] = p.pr_b;
    g->cwin_p->projection[2][3] = 1.0f;
    g->cwin_p->projection[3][2] = p.pr_a;
    g->cwin_p->projection[3][3] = 0.0f;

    p.vp_sx = p.win_width * 0.5f;
    p.vp_sy = p.win_height * 0.5f;
    p.vp_sz = (p.zmin - p.zmax) * 0.5f;
    p.vp_tx = p.center_x;
    p.vp_ty = p.center_y;
    p.vp_tz = (p.zmax + p.zmin) * 0.5f;
    if (pb_window_debug->enable)
        calcZoom(&p);

    sceVu0UnitMatrix(g->cwin_p->viewport);
    g->cwin_p->viewport[0][0] = p.vp_sx;
    g->cwin_p->viewport[1][1] = p.vp_sy;
    g->cwin_p->viewport[2][2] = p.vp_sz;
    g->cwin_p->viewport[3][0] = p.vp_tx;
    g->cwin_p->viewport[3][1] = p.vp_ty;
    g->cwin_p->viewport[3][2] = p.vp_tz;
    g->cwin_p->npc2screen[0][0] = p.vp_sx;
    g->cwin_p->npc2screen[0][1] = p.vp_sy;
    g->cwin_p->npc2screen[1][0] = p.vp_sz;
    g->cwin_p->npc2screen[1][1] = 1.0f;
    g->cwin_p->npc2screen[2][0] = p.vp_tx;
    g->cwin_p->npc2screen[2][1] = p.vp_ty;
    g->cwin_p->npc2screen[3][0] = p.vp_tz;
    g->cwin_p->npc2screen[3][1] = 0.0f;

    p.cp_sx = p.win_width / p.clip_width;
    p.cp_sy = p.win_height / p.clip_height;
    p.cp_sz = 1.0f;
    sceVu0UnitMatrix(g->cwin_p->clipport);
    g->cwin_p->clipport[0][0] = p.cp_sx;
    g->cwin_p->clipport[1][1] = p.cp_sy;
    g->cwin_p->clipport[2][2] = p.cp_sz;
    g->cwin_p->npc2clip[0] = p.cp_sx;
    g->cwin_p->npc2clip[1] = p.cp_sy;
    g->cwin_p->npc2clip[2] = p.cp_sz;
    g->cwin_p->npc2clip[3] = 1.0f;
    g->cwin_p->clip2npc[0] = 1.0f / p.cp_sx;
    g->cwin_p->clip2npc[1] = 1.0f / p.cp_sy;
    g->cwin_p->clip2npc[2] = 1.0f / p.cp_sz;
    g->cwin_p->clip2npc[3] = 1.0f;

    p.cs_sx = p.vp_sx * (1.0f / p.cp_sx);
    p.cs_sy = p.vp_sy * (1.0f / p.cp_sy);
    p.cs_sz = p.vp_sz * (1.0f / p.cp_sz);
    sceVu0UnitMatrix(g->cwin_p->clip_screen);
    g->cwin_p->clip_screen[0][0] = p.cs_sx;
    g->cwin_p->clip_screen[1][1] = p.cs_sy;
    g->cwin_p->clip_screen[2][2] = p.cs_sz;
    g->cwin_p->clip_screen[3][0] = p.vp_tx;
    g->cwin_p->clip_screen[3][1] = p.vp_ty;
    g->cwin_p->clip_screen[3][2] = p.vp_tz;
    g->cwin_p->clip2screen[0][0] = p.cs_sx;
    g->cwin_p->clip2screen[0][1] = p.cs_sy;
    g->cwin_p->clip2screen[1][0] = p.cs_sz;
    g->cwin_p->clip2screen[1][1] = 1.0f;
    g->cwin_p->clip2screen[2][0] = p.vp_tx;
    g->cwin_p->clip2screen[2][1] = p.vp_ty;
    g->cwin_p->clip2screen[3][0] = p.vp_tz;
    g->cwin_p->clip2screen[3][1] = 0.0f;

    sceVu0MulMatrix(g->cwin_p->view_screen, g->cwin_p->viewport, g->cwin_p->projection);

    ScreenHeightScale = p.vp_sy / ((float)DefaultViewport.Height * 448.0f /
                                   (float)DefaultViewport.Height * 0.5f);
    PersMat[0][1] = PersMat[0][2] = PersMat[0][3] = PersMat[1][0] =
        PersMat[1][2] = PersMat[1][3] = PersMat[2][0] = PersMat[2][1] =
        PersMat[3][0] = PersMat[3][1] = PersMat[3][3] = 0.0f;
    PersMat[0][0] = g->cwin_p->projection[0][0];
    PersMat[1][1] = -g->cwin_p->projection[1][1];
    PersMat[2][2] = -(g->cwin_p->far_z / (g->cwin_p->far_z - g->cwin_p->near_z));
    PersMat[2][3] = -1.0f;
    PersMat[3][2] = -(g->cwin_p->far_z * g->cwin_p->near_z /
                      (g->cwin_p->far_z - g->cwin_p->near_z));

    g->cwin_p->proj_dirty = 0;
    g->frame_p->dirty = 0;
}

void pbUpdateMatricies(void)
{
    pbProjCalc();
    pbCameraCalc();
    calcMatrices();
}

void pbWinSetup(void)
{
    PBGLOBAL *g = pbg;
    PBFRAMEBUF *frm = g->cfrm_p;
    VU1INITPACKET *vinit;
    int scax0, scay0, scax1, scay1;
    static VU1INITPACKET vinit_static;

    pbResetDORegs();
    if (pb_use_dma_scheduler_obj_safe)
        vinit = pbSPBufMalloc();
    else
        vinit = &vinit_static;

    vinit->dma_tag.u32[0] = 0x7000001d;
    vinit->dma_tag.u32[1] = 0;
    vinit->flush = 0x11000000;
    vinit->base = 0x3000000;
    vinit->offset = 0x2000000;
    vinit->cycl = 0x1000404;
    vinit->pad1 = 0;
    vinit->unpack1 = 0x6c110000;
    vinit->unpack2 = 0x64010000;
    vinit->frame = (unsigned int)frm->c1_frame[0];
    vinit->clip_jump = (v1Cl_Init - v1Cl_JT_getMtx) >> 5;
    vinit->mscnt = 0x17000000;
    vinit->pad2 = 0;
    vinit->pad3 = 0;
    vinit->pad4 = 0;
    vinit->direct = 0x50000009;
    vinit->gif_tag.u32[0] = 0x8008;
    vinit->gif_tag.u32[1] = 0x10000000;
    vinit->gif_tag.u32[2] = 0xe;
    vinit->gif_tag.u32[3] = 0;
    vinit->scanmsk.ul64[0] = 0;
    vinit->fogcol.ul64[0] = 0xffffff;
    vinit->dimx.ul64[0] = 0x6071243571603524;
    vinit->pabe.ul64[0] = 0;
    vinit->fba_1.ul64[0] = 0;
    vinit->fba_2.ul64[0] = 0;
    vinit->scanmsk.ul64[1] = 0x22;
    vinit->fogcol.ul64[1] = 0x3d;
    vinit->dimx.ul64[1] = 0x44;
    vinit->pabe.ul64[1] = 0x49;
    vinit->fba_1.ul64[1] = 0x4a;
    vinit->fba_2.ul64[1] = 0x4b;
    vinit->scissor_1.ul64[1] = 0x40;
    vinit->scissor_2.ul64[1] = 0x41;

    scax0 = (int)g->cwin_p->left;
    scax1 = (int)(g->frame_p->width - g->cwin_p->right);
    scay0 = (int)g->cwin_p->top;
    scay1 = (int)(g->frame_p->height - g->cwin_p->bottom);
    if (scax0 < 0)
        scax0 = 0;
    if (scax0 > g->frame_p->width)
        scax0 = g->frame_p->width;
    if (scax1 < scax0)
        scax1 = scax0;
    if (scax1 > g->frame_p->width)
        scax1 = g->frame_p->width;
    if (scay0 < 0)
        scay0 = 0;
    if (scay0 > g->frame_p->height)
        scay0 = g->frame_p->height;
    if (scay1 < scay0)
        scay1 = scay0;
    if (scay1 > g->frame_p->height)
        scay1 = g->frame_p->height;
    vinit->scissor_1.u32[0] = scax1 << 16 | scax0;
    vinit->scissor_1.u32[1] = scay1 << 16 | scay0;
    vinit->scissor_2.u32[0] = scax1 << 16 | scax0;
    vinit->scissor_2.u32[1] = scay1 << 16 | scay0;
    if (pb_window_debug->enable)
        debugScissor(vinit);

    pbProjCalc();
    pbWinSetupDirLights(vinit);
    pbWinSetupPosLights(vinit);
    pbCameraCalc();
    setupClipMtxPkt(&pb_gard_clip_mtx_ref, &pb_gard_clip_mtx_pkt);
    setupClipMtxPkt(&pb_scrn_clip_mtx_ref, &pb_scrn_clip_mtx_pkt);
    setupMatrices(vinit, &pb_gard_clip_mtx_pkt, &pb_scrn_clip_mtx_pkt);
    pb_old_scrn_clip = 0;
}
