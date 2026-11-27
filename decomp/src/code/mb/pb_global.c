/* code\mb\pb_global.c */
#include "mb/pb_modules.h"

/* Each module's block, cached for the other pb files. File statics in the
 * original; named here so the matching build keeps them in their asm unit. */
extern PBGLOBAL_WINDOW *pbg_win;
extern PBGLOBAL_ERROR *pbg_err;
extern PBGLOBAL_RENDER *pbg_render;
extern PBGLOBAL_GEOM *pbg_geom;
extern PBGLOBAL_SCREEN *pbg_scrn;
extern PBGLOBAL_MEM *pbg_mem;
extern PBGLOBAL_UTILS *pbg_utils;
extern PBGLOBAL_MODEL *pbg_model;
extern PBGLOBAL_DIAG *pbg_diag;
extern PBGLOBAL_BLIT *pbg_blit;
extern PBGLOBAL_TEXT *pbg_text;
extern PBGLOBAL_ATTRIBUTE *pbg_att;
extern PBGLOBAL_FRAME *pbg_frm;
extern PBGLOBAL_TEXTURE *pbg_tex;
extern PBGLOBAL_STATS *pbg_stats;

/* pbCloseGlobal is not in the retail image (unreferenced). */

static void pbSetupPBGPtrs(void)
{
    pbg_err = pbgp.err;
    pbg_frm = pbgp.frm;
    pbg_render = pbgp.render;
    pbg_win = pbgp.win;
    pbg_att = pbgp.att;
    pbg_scrn = pbgp.scrn;
    pbg_stats = pbgp.stats;
    pbg_diag = pbgp.diag;
    pbg_mem = pbgp.mem;
    pbg_model = pbgp.model;
    pbg_text = pbgp.text;
    pbg_blit = pbgp.blit;
    pbg_geom = pbgp.geom;
    pbg_tex = pbgp.tex;
    pbg_utils = pbgp.utils;
}

void pbInitGlobal(void)
{
    pbg = &pb_global;
    pbg->initialized = 0;
    pbInitError();
    pbInitMem();
    pbInitFrame();
    pbInitRender();
    pbInitWindow();
    pbInitAttribute();
    pbInitScreen();
    pbInitStats();
    pbInitModel();
    pbInitText();
    pbInitBlit();
    pbInitGeom();
    pbInitTexture();
    pbInitUtils();
    pbgp.err = pb_global.error_p;
    pbgp.frm = pb_global.frame_p;
    pbgp.render = pb_global.render_p;
    pbgp.win = pb_global.window_p;
    pbgp.att = pb_global.attribute_p;
    pbgp.scrn = pb_global.screen_p;
    pbgp.stats = pb_global.stats_p;
    pbgp.diag = pb_global.diag_p;
    pbgp.mem = pb_global.mem_p;
    pbgp.model = pb_global.model_p;
    pbgp.text = pb_global.text_p;
    pbgp.blit = pb_global.blit_p;
    pbgp.geom = pb_global.geom_p;
    pbgp.tex = pb_global.texture_p;
    pbgp.utils = pb_global.utils_p;
    pbSetupPBGPtrs();
    pb_global.initialized = PBML_GLOBAL_RUNNING;
    pb_global_ok = 1;
}

void pbResetGlobal(void)
{
    pb_global_ok = 0;
    pbg = &pb_global;
    if (pb_global.initialized != PBML_GLOBAL_RUNNING) {
        pbInitGlobal();
        return;
    }
    pbResetError();
    pbResetFrame();
    pbResetRender();
    pbResetWindow();
    pbResetAttribute();
    pbResetScreen();
    pbResetStats();
    pbResetDiag();
    pbResetMem();
    pbResetModel();
    pbResetText();
    pbResetBlit();
    pbResetGeom();
    pbResetTexture();
    pbResetUtils();
    pbResetError();
    pbResetMem();
    pbResetFrame();
    pbResetRender();
    pbResetWindow();
    pbResetAttribute();
    pbResetScreen();
    pbResetStats();
    pbResetModel();
    pbResetText();
    pbResetBlit();
    pbResetGeom();
    pbResetTexture();
    pbResetUtils();
    pb_global_ok = 1;
}
