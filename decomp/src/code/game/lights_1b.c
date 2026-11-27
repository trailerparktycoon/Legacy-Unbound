/* code\game\lights.c, DoLighting (0x563B0-0x56500). Non-matching (see
 * docs/matching.md, Parked): the clamped step added to
 * AmbientSpecialCurValue keeps the sum on the x87 stack where the original
 * adds the global from memory. */
#include <math.h>
#include "game/lights.h"
#include "shared/gauntworld.h"

void DoLighting(int init)
{
    double step;
    double inten;

    MBPosLightDeleteAll();
    if (level_data && (level_data->flags & 8)) {
        AmbientSpecialCurValue = -1.0f;
        AmbientSpecialValue = -1.0f;
    } else {
        if (AmbientSpecialValue != 0.0 && Time > AmbientSpecialTime) {
            AmbientSpecialValue *= 0.6;
            if (fabs(AmbientSpecialValue) < 0.05)
                AmbientSpecialValue = 0.0f;
        }
        if (AmbientSpecialValue != AmbientSpecialCurValue) {
            step = AmbientSpecialValue - AmbientSpecialCurValue;
            if (step < -0.25)
                step = -0.25;
            else if (step > 0.05)
                step = 0.05;
            AmbientSpecialCurValue += step;
        }
    }
    inten = Ambient * GlobalInten + AmbientSpecialCurValue;
    if (inten < 0.0)
        inten = 0.0;
    else if (inten > 1.0)
        inten = 1.0;
    MBSetAmbient(inten, 0);
    MBLightmapMod(1.0f, AmbientSpecialCurValue);
    MBNoShadeMod(1.0f, AmbientSpecialCurValue);
}
