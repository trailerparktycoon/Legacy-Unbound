/* code\game\auxscreen.c, a run: calc_good_wiz_attn (0x1BCC0-0x1BDD0), from
 * auxscreen_whole.c; non-matching (config/xbox/nonmatching.txt). Everything
 * but the atan2 matches: the original keeps a copy of dz across the fpatan
 * (fld st(0), three fxch, a pop after), which cl 9466 does not emit for any
 * source shape tried. The static takes newattn in eax; statics.txt exports it
 * for the asm DoGoodWizard. */
#include "auxscreen_whole.c"
