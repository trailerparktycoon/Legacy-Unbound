/* code\game\timing.c: the game's profiling timers. */

#include "mb/ml_timer.h"

#define GAME_TIMERS 0x4A /* enum game_timers_enum (PDB) */

extern TIMERFYB game_timers[];
extern TIMERDESCFYB game_timer_descs[];
extern struct blitinst *game_timerblits[];

void TimersAddList(TIMERFYB *timers, TIMERDESCFYB *descs, struct blitinst **blits, int num);

void InitGameTimers(void)
{
    TimersAddList(game_timers, game_timer_descs, game_timerblits, GAME_TIMERS);
}
