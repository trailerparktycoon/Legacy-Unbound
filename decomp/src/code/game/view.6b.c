/* code\game\view.c, DispTexMenu (0x8A760-0x8A7F6): the texture picker's
 * list. A PDB static taking its arguments in eax and edx, global here as
 * the asm TextureMenu calls it. */

#include "shared/gdl_static.h"
#include "shared/mb_model.h"
#include "game/view.h"

char *MBOX_GetTextureName(int packed);

extern char lbl_0012BCC8[];

/* Lists the model's textures, a window of 38 around the pick. */
GDL_STATIC void DispTexMenu(MODELHEADER *m, int model)
{
    int first, last, i;

    if (m->romtex_cnt < 0x26) {
        first = 0;
        last = m->romtex_cnt;
    } else {
        last = whichtex[whichmodel] + 0x13;
        if (last < 0x26)
            last = 0x26;
        if (last >= m->romtex_cnt)
            last = m->romtex_cnt;
        first = last - 0x26;
    }
    for (i = first; i < last; i++)
        xyechofc(i == whichtex[whichmodel] ? 0xFFFF00 : 0xFFFFFF, 1, 3 + i - first, lbl_0012BCC8, i,
                 MBOX_GetTextureName(model << 16 | (i & 0xffff)));
}

/* Stands in for the asm caller: cl only passes the register arguments to
 * statics it sees called. objfix drops this copy, as TextureMenu lies
 * outside the unit. 64-bit builds keep only the real one (view.7.c). */
#ifdef _MSC_VER
void TextureMenu(MODELHEADER *m, int model)
{
    DispTexMenu(m, model);
}
#else
int TextureMenu(void);
#endif
