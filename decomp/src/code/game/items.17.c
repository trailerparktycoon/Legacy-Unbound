/* code\game\items.c: 0x52DE0-0x52EB0 (AddItemSub and AddItem). */
#include "game/items.h"
#include "shared/world.h"

#define printf ((void (*)())AudioEndGame)

extern float unitmat[4][4];
#define lbl_00BAC2A8 ((struct iteminfo_row *)WorldInfo.iteminfo) /* WorldInfo.iteminfo (0xBAC2A8): the item info table */
extern char lbl_0011E80C[];                  /* item not found report */

struct iteminst;

void AudioEndGame(void);
struct item *NewItemPtr(void);
int FindInfoIndex(int type, int subtype, char *desc);
void PlaceItem(struct item *item);
void SetItem(struct item *item, struct iteminst *inst, struct iteminfo *info, float (*mat)[4]);

struct item *AddItemSub(struct iteminfo *info, float (*mat)[4])
{
    struct item *item = NewItemPtr();

    if (mat) {
        SetItem(item, 0, info, mat);
        PlaceItem(item);
        return item;
    }
    SetItem(item, 0, info, unitmat);
    return item;
}

struct item *AddItem(int type, int subtype, char *desc, float (*mat)[4])
{
    struct iteminfo *info;
    struct item *item;
    int idx = FindInfoIndex(type, subtype, desc);

    if (idx < 0) {
        printf(lbl_0011E80C, desc);
        return 0;
    }
    info = (struct iteminfo *)&lbl_00BAC2A8[idx];
    item = NewItemPtr();
    if (mat) {
        SetItem(item, 0, info, mat);
        PlaceItem(item);
        return item;
    }
    SetItem(item, 0, info, unitmat);
    return item;
}
