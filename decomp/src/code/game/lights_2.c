/* code\game\lights.c, second part: 0x56500-0x565B0 (InitLighting). */
#include "game/lights.h"
#include "shared/gauntworld.h"

void InitLighting(int inworld)
{
    MBInitLights();
    if (inworld) {
        Ambient = level_data->ambient;
        MBAddLight(level_data->lightdir, level_data->lightinten,
                   level_data->lightcolor_fp);
    } else {
        Ambient = 1.0f;
    }
    GlobalInten = 1.0f;
    MBSetAmbient(Ambient, 0);
    DoLighting(1);
    LodBias = -0.5f;
    CurLodBias = -0.5f;
    DLodBias = 0.0f;
    AmbientSpecialTime = 0.0f;
    AmbientSpecialValue = 0.0f;
    AmbientSpecialCurValue = 0.0f;
}
