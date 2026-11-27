/* code\game\controls.c: setAnalogButton and joyReadPad (0x2F110-0x2F590),
 * from controls_whole.c; the asm joyGetStatus calls joyReadPad with eax and
 * esi, and joyReadPad calls setAnalogButton with eax and ecx. */
#include "controls_whole.c"
