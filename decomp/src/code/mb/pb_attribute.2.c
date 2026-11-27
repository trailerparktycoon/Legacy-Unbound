/* code\mb\pb_attribute.c, second unit: pbResetLights to pbResetAttribute. */
#include "mb/pb_modules.h"

void MBPosLightDeleteAll(void);

void pbResetLights(void)
{
    PBGLOBAL *pbg_p = pbg;

    pbg_p->attribute_p->zmod_multiplier = -2048.0f;
    pbg_p->attribute_p->ndlights = 0;
    pbg_p->attribute_p->amb.color[0] = 1.0f;
    pbg_p->attribute_p->amb.color[1] = 1.0f;
    pbg_p->attribute_p->amb.color[2] = 1.0f;
    pbg_p->attribute_p->amb.color[3] = 0.0f;
    pbg_p->attribute_p->dlights[0].color[0] = 1.0f;
    pbg_p->attribute_p->dlights[0].color[1] = 1.0f;
    pbg_p->attribute_p->dlights[0].color[2] = 1.0f;
    pbg_p->attribute_p->dlights[0].color[3] = 0.0f;
    pbg_p->attribute_p->dlights[0].dir[0] = 1.0f;
    pbg_p->attribute_p->dlights[0].dir[1] = 0.0f;
    pbg_p->attribute_p->dlights[0].dir[2] = 0.0f;
    pbg_p->attribute_p->dlights[0].dir[3] = 0.0f;
    MBPosLightDeleteAll();
    pbg_p->attribute_p->lmod_noshade.ambient_add = 0.0f;
    pbg_p->attribute_p->lmod_noshade.scale = 1.0f;
    pbg_p->attribute_p->lmod_lmap.ambient_add = 0.0f;
    pbg_p->attribute_p->lmod_lmap.scale = 1.0f;
    pbg_p->attribute_p->lmod_dlights.ambient_add = 0.0f;
    pbg_p->attribute_p->lmod_dlights.scale = 1.0f;
    pbg_p->attribute_p->scale_plights = 1.0f;
    pbg_p->attribute_p->chrome_acos_mode = 1;
}

void pbInitAttribute(void)
{
    pbg->attribute_p = &pb_global_attribute;
    pbResetLights();
}

void pbResetAttribute(void)
{
    if (pbg->attribute_p == 0)
        pbg->attribute_p = &pb_global_attribute;
    pbResetLights();
}
