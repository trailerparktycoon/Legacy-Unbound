/* code\game\gamemain.c, fourth part: 0x47EF0-0x47F20 (StartCompass). */
#include "game/gamemain.h"
#include "shared/mb_node.h"

extern char lbl_0011DA60[];             /* "COMPASS" */
extern struct mbnode *Compass;
extern struct mbnode *MBLastObjParentNode;

struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, int flags);

void StartCompass(void)
{
    if (!Compass)
        Compass = MBOX_NewObject(lbl_0011DA60, 0, MBLastObjParentNode, 8);
}
