// code\mb\pb_texture.cpp: MBGetTexMipK to sXlatModelTextures (the rest of the
// file is not matched yet).
extern "C" {
#include "mb/pb_modules.h"
}
#include "mb/pb_texture.h"

extern "C" void *memset(void *dst, int c, unsigned int n);
#pragma intrinsic(memset)

extern "C" int tex_load_page;
extern "C" int tex_draw_page;
extern "C" int tex_last_width;
extern "C" int tex_last_height;
extern "C" int pb_last_tex;
extern "C" int pb_last_drawmode;

struct PBGLOBAL_TEXTURE {
    char gs_load_image[0x60];          // 0x000 struct sceGsLoadImage
    char gs_load_clut[0x60];           // 0x060 struct sceGsLoadImage
    char gs_load_mipmaps[6][0x60];     // 0x0C0 struct sceGsLoadImage[6]
    char gs_tex_env[0x58];             // 0x300 struct PBTEXENV_PACKET
    struct ROMTEX *last_tex;           // 0x358
    int mip_k;                         // 0x35C
    int mip_l;                         // 0x360
};

extern "C" int MBGetTexMipK(void)
{
    return pbg->texture_p->mip_k;
}

extern "C" void MBSetTexMipK(int k)
{
    pbg->texture_p->mip_k = k;
}

extern "C" int pbTexLoaded(int model, int index, int mask)
{
    int i, bit;

    mask &= pbg->model_p->info[model].header->texbits[index];
    if (mask) {
        for (i = 0, bit = 1; i < 2; bit <<= 1) {
            i++;
            if (mask & bit)
                return i;
        }
    }
    return 0;
}

extern "C" void pbResetTextures(void)
{
    PBGLOBAL *g = pbg;
    int i;

    for (i = 0; i < g->model_p->count; i++) {
        if (!g->model_p->info[i].unready)
            memset(g->model_p->info[i].header->texbits, 0,
                   (g->model_p->info[i].header->romtex_cnt + 7) & ~7);
    }
    tex_load_page = -1;
    tex_draw_page = -1;
    pb_last_tex = -1;
    pb_last_drawmode = -1;
    tex_last_width = -1;
    tex_last_height = -1;
}
/* sXlatModelTextures is a static in the original; pbSetupTexture tail-jumps
 * to it. Written global here so cl emits it with no caller in the unit (the
 * C++ name is the same). Each texture gets two sVideoSpaceNode_s (XLATTEX,
 * mb/pb_texture.h), stored in the ROMTEX TexDef slot. */

extern "C" void *calloc(unsigned int num, unsigned int size);
extern "C" ROMTEX *MBGetRomTexture(unsigned int texidx);

void sXlatModelTextures(int model)
{
    MODELHEADER *header = pbg->model_p->info[model].header;
    struct XLATTEX *xlat;
    unsigned int i;

    xlat = (struct XLATTEX *)calloc(1, header->romtex_cnt * sizeof(struct XLATTEX));
    header->texinfo = (unsigned int *)xlat;
    for (i = 0; i < header->romtex_cnt; i++)
        MBGetRomTexture((model << 16) | (i & 0xffff))->TexDef = (TEXDEF *)&xlat[i];
}