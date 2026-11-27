/* code\mb\pb_attribute.c: lighting state (light modifiers, the ambient and
 * directional lights, the positional light pool). */
#include "mb/pb_modules.h"

void sceVu0CopyVector(float *vOut, float *vIn);

/* The object's .data: MBSetDirLight's message (that function is not in the
 * image) and MBPosLightNew's static seq, initially 1. */
char lbl_0012EB9C[] = "light_idx (%d) too big (max is %d) in MBSetDirLight()\n";
static int MBPosLightSeq = 1;

/* pbCloseAttribute was folded by the retail link (/OPT:ICF); MBDirLightMod,
 * MBPosLightScale, MBAmbLight, MBDirLight, MBPosLightModify and pbSendReg
 * are not in the image. */

void MBLightmapMod(float scale, float ambient_add)
{
    PBGLOBAL *pbg_p = pbg;

    pbg_p->attribute_p->lmod_lmap.scale = scale;
    pbg_p->attribute_p->lmod_lmap.ambient_add = ambient_add;
}

void MBNoShadeMod(float scale, float ambient_add)
{
    PBGLOBAL *pbg_p = pbg;

    pbg_p->attribute_p->lmod_noshade.scale = scale;
    pbg_p->attribute_p->lmod_noshade.ambient_add = ambient_add;
}

void MBPosLightDeleteAll(void)
{
    PBGLOBAL *pbg_p = pbg;
    PBPOSLIGHT *prev = 0;
    int i;

    for (i = 0; i < PB_NPOSLIGHTS; i++) {
        pbg_p->attribute_p->plights[i].color[0] = 1.0f;
        pbg_p->attribute_p->plights[i].color[1] = 1.0f;
        pbg_p->attribute_p->plights[i].color[2] = 1.0f;
        pbg_p->attribute_p->plights[i].color[3] = 0.0f;
        pbg_p->attribute_p->plights[i].pos[0] = 0.0f;
        pbg_p->attribute_p->plights[i].pos[1] = 0.0f;
        pbg_p->attribute_p->plights[i].pos[2] = 0.0f;
        pbg_p->attribute_p->plights[i].pos[3] = 0.0f;
        pbg_p->attribute_p->plights[i].radius = 0.0f;
        pbg_p->attribute_p->plights[i].atten = 1.0f;
        pbg_p->attribute_p->plights[i].next = prev;
        pbg_p->attribute_p->plights[i].id = 0;
        prev = &pbg_p->attribute_p->plights[i];
    }
    pbg_p->attribute_p->plight_free = prev;
    pbg_p->attribute_p->plight_list = 0;
    pbg_p->attribute_p->nplights = 0;
}

int MBPosLightDelete(unsigned int id)
{
    PBGLOBAL *pbg_p = pbg;
    PBPOSLIGHT *light;
    PBPOSLIGHT *p;

    if (id != 0) {
        if ((id & 0xFFFF) > PB_NPOSLIGHTS)
            return 1;
        light = &pbg_p->attribute_p->plights[id & 0xFFFF];
        if (light->id != id)
            return 1;
        if (pbg_p->attribute_p->plight_list == light) {
            pbg_p->attribute_p->plight_list = light->next;
        } else {
            for (p = pbg_p->attribute_p->plight_list; p; p = p->next)
                if (p->next == light)
                    break;
            if (p == 0)
                return 1;
            p->next = light->next;
        }
    } else {
        /* no id: free the oldest light, the list's tail */
        p = pbg_p->attribute_p->plight_list;
        if (p == 0)
            return 1;
        light = p->next;
        if (light == 0) {
            light = p;
            pbg_p->attribute_p->plight_list = 0;
        } else {
            while (light->next) {
                p = light;
                light = light->next;
            }
            p->next = 0;
        }
    }
    light->id = 0;
    light->next = pbg_p->attribute_p->plight_free;
    pbg_p->attribute_p->plight_free = light;
    return 0;
}

/* seq has to be a file static: the original loads it before storing
 * plight_free, as for a static nothing aliases. pbResetLights to
 * pbResetAttribute are in pb_attribute.2.c. */
unsigned int MBPosLightNew(float *pos, float *color, float radius, float atten)
{
    PBGLOBAL *pbg_p = pbg;
    PBPOSLIGHT *light;
    unsigned int id;

    if (pbg_p->attribute_p->plight_free == 0)
        MBPosLightDelete(0);
    light = pbg_p->attribute_p->plight_free;
    pbg_p->attribute_p->plight_free = light->next;
    if (--MBPosLightSeq == 0)
        MBPosLightSeq = 0xFFF1;
    id = (light - pbg_p->attribute_p->plights) + (MBPosLightSeq << 16);
    light->id = id;
    light->next = pbg_p->attribute_p->plight_list;
    pbg_p->attribute_p->plight_list = light;
    sceVu0CopyVector(light->color, color);
    sceVu0CopyVector(light->pos, pos);
    light->radius = radius;
    light->atten = atten;
    return id;
}
