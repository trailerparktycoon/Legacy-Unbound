/* code\game\controls.c, a third run: ClearPlayerControl (0x2EEB0-0x2EF00). */
#include "shared/playercontrol.h"

void ClearPlayerControl(int i, int inactive)
{
    PlayerControl[i].inactive = inactive;
    PlayerControl[i].levels = 0;
    PlayerControl[i].edges = 0;
    PlayerControl[i].repedges = 0;
    PlayerControl[i].special = 0;
    PlayerControl[i].lastspecial = 0;
    PlayerControl[i].specialdelay = 0;
    PlayerControl[i].joyang = 0.0f;
    PlayerControl[i].joymag = 0.0f;
    PlayerControl[i].fireang = 0.0f;
    PlayerControl[i].firemag = 0.0f;
}