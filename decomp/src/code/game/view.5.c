/* code\game\view.c, fifth unit: MenuGetModelInfo (0x89AF0-0x89B80). A PDB
 * file static; global here as InitMenu in view_3.c calls it.
 * Non-matching: the original zeroes the scalars from a fresh xor edx and
 * pushes edi first; our cl reuses the memsets' eax. Logic is the same. */
#include <string.h>
#include "mb/pb_global.h"
#include "mb/pb_modules.h"
#include "game/view.h"

/* Clears the viewer's model, texture and animation picks. */
void MenuGetModelInfo(void)
{
    mbmodels = pbg->model_p->count;
    memset(whichtex, 0, sizeof(whichtex));
    memset(whichobject, 0, sizeof(whichobject));
    memset(whichseq, 0, sizeof(whichseq));
    memset(whichatree, 0, sizeof(whichatree));
    whichmodel = 0;
    objnode = 0;
    worldloaded = 0;
    inputdelay = 15;
    nextdelay = 8;
    view_blit = 0;
    view_bgblit = 0;
    view_mipblits[0] = 0;
    view_polys[0] = 0;
    bgcolor = 0;
}
