/* code\game\sfx.c: _SfxSkipItem (0x79FE0), a register-argument static (esi,
 * ebx and edi). Its callers are in ProcessEffects, in another unit, so this
 * one carries a caller that cc.py drops (it lies outside the unit), as
 * sfx.12.c does for ZeroEffect. _UpdateFXStreak (0x79D60) before it is parked. */
#include "shared/gdl_static.h"
#include "shared/player.h"
#include "shared/item.h"

struct iteminfo_fx {
    int type;                   /* 0x00 */
    int subtype;                /* 0x04 */
};

#define ITEM_INFO(it) ((struct iteminfo_fx *)(it)->info)

/* 1 to skip the item, 2 to heal it. */
GDL_STATIC int SfxSkipItem(int flags, struct item *ip, int dmgtype)
{
    int sub = ITEM_INFO(ip)->subtype;
    int skip = 0;

    switch (ITEM_INFO(ip)->type) {
    case 3:
        if (flags & 0x1000)
            skip = 1;
        return skip;
    case 10:
        if (sub != 0x29 && (flags & 0x1000))
            skip = 1;
        if (dmgtype & 0x200)
            skip = 1;
        if (ip->armor == -1 && !(dmgtype & 0x400))
            skip = 1;
        if (skip && (dmgtype & 0x800000))
            return 2;
        return skip;
    case 2:
        if (sub == 0x2b && (flags & 0x1000))
            skip = 1;
        break;
    case 1:
        if (flags & 0x100) {
            if ((dmgtype & 0x800000) && (sub == 3 || sub == 1))
                skip = 2;
            else
                skip = 1;
        }
        break;
    case 8:
        return (dmgtype & 0x800000) ? 2 : 1;
    case 4:
        if (ip->active & 1)
            return 1;
        if (dmgtype & 0x200)
            goto done;
    default:
        if (flags & 0x100)
            skip = 1;
        break;
    }
    if (ip->armor == -1 && !(dmgtype & 0x600))
        skip = 1;
done:
    return skip;
}

#ifdef _MSC_VER
/* Caller, dropped by cc.py. */
int ProcessEffects(int flags, struct item *it, int dmgtype)
{
    return SfxSkipItem(flags, it, dmgtype);
}
#endif
