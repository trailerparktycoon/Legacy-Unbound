/* code\game\items.c: 0x4D5E0-0x4D6A0 (MatchTransporters). It is a file
 * static with no arguments, written as a global function so AddItemInstList's
 * unit can call it by name. LinkTriggers follows; items.15b.c compiles it
 * (non-matching), and this unit drops it. */
#include "game/items.h"

#define printf ((void (*)())AudioEndGame)

extern char lbl_0011E6F8[];              /* unmatched transporter */
extern char lbl_0011E718[];              /* linked triggers, all */
extern char lbl_0011E73C[];              /* linked triggers, any */
extern char lbl_0011E758[];              /* trigger link loop */
extern char lbl_0011E77C[];              /* trigger link not found */

void AudioEndGame(void);

/* Transporter and trigger fields of the item data union. A transporter's
 * dest and a trigger's next share 0xE4 on the Xbox, but not on 64-bit
 * builds (shared/item.h), so each type goes through its own field. */
#define TRANS_ID(ip) ((ip)->data.raw[0])                                 /* 0xDC */
#define TRANS_DEST(ip) ((ip)->data.raw[1])                               /* 0xE0 */
#define TRANS_LINK(ip) ((ip)->data.trans.dest)            /* 0xE4 */
#define TRIG_NEXT(ip) ((ip)->data.trigger.next)          /* 0xE4; type 5 */
#define TRIG_FLAGS(ip) (((unsigned char *)&(ip)->data)[4])               /* 0xE0 */
#define TRIG_FLAGS2(ip) (((unsigned char *)&(ip)->data)[5])              /* 0xE1 */
#define TRIG_ID(ip) (((char *)&(ip)->data)[6])                           /* 0xE2 */
#define TRIG_TARGET(ip) (((char *)&(ip)->data)[7])                       /* 0xE3 */

void MatchTransporters(void)
{
    struct item *ip;
    struct item *jp;
    int i;
    int j;

    for (i = 0, ip = Items; i < NumItems; i++, ip++) {
        if (ip->active == -1 || ip->info->type != 11)
            continue;
        for (j = 0, jp = Items; j < NumItems; j++, jp++) {
            if (j != i && jp->active != -1 && jp->info->type == 11 &&
                TRANS_DEST(ip) == TRANS_ID(jp)) {
                TRANS_LINK(ip) = jp;
                break;
            }
        }
        if (j >= NumItems)
            printf(lbl_0011E6F8, TRANS_ID(ip), TRANS_DEST(ip));
    }
}

/* LinkTriggers (0x4D6A0), non-matching: see docs/matching.md. */
void LinkTriggers(void)
{
    struct item *ip;
    struct item *jp;
    struct item *t;
    int i;
    int j;
    int n;
    char id;

    for (i = 0, ip = Items; i < NumItems; i++, ip++) {
        if (ip->active == -1 || ip->info->type != 5)
            continue;
        n = 0;
        for (j = 0, jp = Items; j < NumItems; j++, jp++) {
            if (j != i && jp->active != -1 && jp->info->type == 5 &&
                !((TRIG_FLAGS(ip) ^ TRIG_FLAGS(jp)) & 0x40) && TRIG_ID(ip) > 0 &&
                TRIG_ID(jp) == TRIG_ID(ip)) {
                TRIG_ID(jp) = 0;
                n++;
            }
        }
        if (n > 0) {
            n++;
            if (TRIG_FLAGS(ip) & 0x40)
                printf(lbl_0011E718, n, TRIG_ID(ip));
            else
                printf(lbl_0011E73C, n, TRIG_ID(ip));
        }
    }
    for (i = 0, ip = Items; i < NumItems; i++, ip++) {
        if (ip->active == -1 || ip->info->type != 5)
            continue;
        id = TRIG_TARGET(ip);
        if (!id)
            continue;
        for (j = 0, jp = Items; j < NumItems; j++, jp++) {
            if (j != i && jp->active != -1 && jp->info->type == 5 &&
                !(TRIG_FLAGS(jp) & 0x40) && id == TRIG_ID(jp)) {
                t = jp;
                do {
                    t = TRIG_NEXT(t);
                    if (t == ip) {
                        printf(lbl_0011E758, id, TRIG_TARGET(jp));
                        goto found;
                    }
                } while (t);
                TRIG_NEXT(ip) = jp;
                TRIG_FLAGS2(jp) |= 2;
            found:
                break;
            }
        }
        if (j >= NumItems)
            printf(lbl_0011E77C, TRIG_ID(ip), TRIG_TARGET(ip));
    }
}
