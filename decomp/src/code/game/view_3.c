/* code\game\view.c, third unit: InitMenu (0x89B80-0x89C20).
 * MenuGetModelInfo before it is in view.5.c. */
#include <string.h>
#include "mb/pb_global.h"
#include "mb/pb_modules.h"
#include "game/view.h"

/* Opens viewer menu menu: stops the sound, resets the scene, camera and
 * the object's place, and finds the white texture. */
void InitMenu(int menu)
{
    BGMusicStop();
    AudioStopAll();
    text_clear();
    MBTreeInit();
    DebugCamInit();
    objpos[0] = objstartpos[0];
    objpyr[0] = 0;
    objpyr[1] = 0;
    objpyr[2] = 0;
    objpos[1] = objstartpos[1];
    objpos[2] = objstartpos[2];
    MenuSelect = 0;
    MenuActive = menu;
    MenuPrev = -2;
    TexWhite = MBOX_FindTexture(lbl_0012BBD0, 0);
    texwhiteon = 0;
    MenuGetModelInfo();
}
