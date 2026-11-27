/* Uninitialised data of code/game/select.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "game/select.h"

int entini_timer = 0;
int selchar_voice = 0;
int entpass_timer = 0;
/* PDB _CHR_SELECT_BLITS (select.4.c's chr_select_blits). */
struct chr_select_blits {
    struct blitinst *blit;              /* 0x0 */
    int state;                          /* 0x4 */
    int timer;                          /* 0x8 */
};
struct chr_select_blits sel_bg[4][11] = {0};
int timer_started = 0;
int entpass_flag = 0;
int entini_flag = 0;
int psel_abort_req = 0;
int psel_done = 0;
int psel_load_audio = 0;
int psel_save_delay = 0;
int save_file_size = 0;
int sel_attr_lvl_font = 0;
unsigned int select_load_done = 0; /* a global; type not in the PDB, size from the next symbol */
struct sel_menu sel_menus[4] = {0}; /* a global; type from game/select.h (do_sel_menu's), size from the next symbol */
int sel_msg_font = 0;
