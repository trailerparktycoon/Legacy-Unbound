/* code\mb\ml_timer.c */

#include "mb/ml_timer.h"

void reset_timer_funcFYB(int x)
{
    if (EnableTimers) {
        TimersFYB[x].last_frame = TimersFYB[x].frame;
        TimersFYB[x].frame = 0;
        TimersFYB[x].count = 0;
    }
}

/* timer_print (0xA0F30) is in ml_timer.3.c. */
