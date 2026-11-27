/* code\game\lights.c, first part: 0x56380-0x563B0 (SetAmbientSpecial).
 * DoLighting is in lights_1b.c (non-matching); InitLighting is in
 * lights_2.c. */
#include "game/lights.h"
#include "shared/rdata.h"

void SetAmbientSpecial(float dtime, float value)
{
    dtime = Time + dtime + _real_3fa1111110c7c411;
    if (dtime > AmbientSpecialTime) {
        AmbientSpecialTime = dtime;
        AmbientSpecialValue = value;
    }
}
