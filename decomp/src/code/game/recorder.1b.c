/* code\game\recorder.c: 0x74C20-0x74D70 (_SaveStage), from recorder_2.c's
 * parked draft. Not matching: right but for the registers. */
#include "shared/world.h"
#include "shared/item.h"

#define MAX_ITEMS 0x400
#define MAX_ITEM_WOBJS 0x96

void SaveAllRecords(void);

extern int game_wave;
extern int recorded_wave;
extern int secret_leader;
extern float secret_pos[3];
extern int numitembak;
extern int numwobjbak;
extern short itemstatus[MAX_ITEMS];
extern int itemtype[MAX_ITEMS];
extern char wobjptrg[MAX_ITEM_WOBJS];
extern char wobjtrg[MAX_ITEM_WOBJS];
extern struct worldobj *item_wobjs[MAX_ITEM_WOBJS];
/* items.c (lane game-go) refers to it as lbl_00BD4924 */
#define num_item_wobjs lbl_00BD4924
extern int num_item_wobjs;

/* Saves the items' states and the item wobj triggers for LoadStage, and
 * where the party re-enters (a secret level's exit). */
void SaveStage(int exitidx, int player, float *pos)
{
    struct item *ip;
    int i;
    int n;

    secret_leader = player;
    secret_pos[0] = pos[0];
    secret_pos[1] = pos[1];
    secret_pos[2] = pos[2];
    recorded_wave = game_wave;
    SaveAllRecords();

    ip = Items;
    n = NumItems < 0 ? 0 : (NumItems > MAX_ITEMS ? MAX_ITEMS : NumItems);
    for (i = 0; i < n; i++, ip++) {
        if (i != exitidx && ip->info && (ip->info->type != 2 || ip->action <= 0)) {
            itemstatus[i] = ip->active;
            itemtype[i] = ip->info->type;
        } else {
            itemstatus[i] = -1;
        }
    }
    for (; i < MAX_ITEMS; i++) {
        itemstatus[i] = -1;
        itemtype[i] = 1;
    }
    numitembak = n;

    n = num_item_wobjs < 0 ? 0 : (num_item_wobjs > MAX_ITEM_WOBJS ? MAX_ITEM_WOBJS : num_item_wobjs);
    for (i = 0; i < n; i++) {
        wobjtrg[i] = item_wobjs[i]->triggerstate;
        wobjptrg[i] = item_wobjs[i]->ptriggerstate;
    }
    numwobjbak = n;
}
