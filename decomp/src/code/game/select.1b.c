/* code\game\select.c, last part: 0x759A0-0x759FF (_SelectLoadStart,
 * _SelectLoadDone). */
#include "game/gamemain.h"

extern unsigned int select_load_done;
extern char lbl_00125DA0[];
int MBOX_BGLoadModelStart(char *dir, int model);
int MBOX_BGLoadModelDone(void);

void SelectLoadStart(void)
{
    if (select_model < 0) {
        select_load_done = 0;
        select_model = MBOX_BGLoadModelStart(lbl_00125DA0, -1);
    }
}

int SelectLoadDone(void)
{
    if (select_load_done == 0) {
        if (MBOX_BGLoadModelDone()) {
            LockModels(2);
            select_load_done = 1;
            return 1;
        }
        return 0;
    }
    return 2;
}
