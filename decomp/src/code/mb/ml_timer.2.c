/* code\mb\ml_timer.c, second run: TimerPrint and TimersAddList */

#include "mb/ml_timer.h"

/* timer_print (0xA0F30) is a static of this file, in ml_timer.3.c;
   global there so this run links to it. */
int timer_print(int y);

void TimerPrint(void)
{
    if (EnableTimers) {
        TimersFYB[0x17].last_frame = TimersFYB[0x17].frame;
        TimersFYB[0x17].frame = 0;
        TimersFYB[0x17].count = 0;
    }
    timer_print(4);
}

void TimersAddList(TIMERFYB *timers, TIMERDESCFYB *descs, struct blitinst **blits, int num)
{
    int i;

    extern_timersFYB = timers;
    extern_timerFYB_descs = descs;
    extern_timerblits = blits;
    extern_num = num;
    for (i = 0; i < num; i++) {
        timers[i].frame = 0;
        timers[i].count = 0;
        timers[i].current = 0;
        timers[i].last_frame = 0;
    }
    for (i = 0; i < 0x18; i++) {
        TimersFYB[i].frame = 0;
        TimersFYB[i].count = 0;
        TimersFYB[i].current = 0;
        TimersFYB[i].last_frame = 0;
    }
}
