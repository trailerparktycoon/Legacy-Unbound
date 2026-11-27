/* code\game\auxscreen.c, a run: calc_wizard_pos (0x1BB50-0x1BCC0), from
 * auxscreen_whole.c. The static takes its argument in ecx, which cl only
 * gives it with its caller DoGoodWizard in the unit; cc.py drops the rest
 * (DoGoodWizard is parked), and statics.txt exports it for the asm
 * DoGoodWizard. */
#include "auxscreen_whole.c"
