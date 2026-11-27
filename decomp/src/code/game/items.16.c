/* code\game\items.c: 0x52C60-0x52D10 (NewItem). NewItemPtr takes no
 * register arguments, so it is called by name. */
#include "game/items.h"
#include "shared/world.h"

extern float unitmat[4][4];
#define lbl_00BAC2A8 ((struct iteminfo_row *)WorldInfo.iteminfo) /* WorldInfo.iteminfo (0xBAC2A8): the item info table */
extern char lbl_0011E7A4[];                  /* bad item instance */

struct iteminst {
    short info;                              /* 0x00 */
};

struct item *NewItemPtr(void);
void FatalErrorC(const char *str, unsigned int color);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void WPitchMat3(float a, float (*m)[4]);
void WYawMat3(float a, float (*m)[4]);
void WRollMat3(float a, float (*m)[4]);
void SetItem(struct item *item, struct iteminst *inst, struct iteminfo *info, float (*mat)[4]);

struct item *NewItem(struct iteminst *inst, float *pos, float *pyr)
{
    float tmat[4][4];
    struct item *item = NewItemPtr();

    if (inst->info < 0)
        FatalErrorC(lbl_0011E7A4, 0x800000);
    CopyMat3(unitmat, tmat);
    WPitchMat3(pyr[0], tmat);
    WYawMat3(pyr[1], tmat);
    WRollMat3(pyr[2], tmat);
    tmat[3][0] = pos[0];
    tmat[3][1] = pos[1];
    tmat[3][2] = pos[2];
    SetItem(item, inst, (struct iteminfo *)&lbl_00BAC2A8[inst->info], tmat);
    return item;
}
