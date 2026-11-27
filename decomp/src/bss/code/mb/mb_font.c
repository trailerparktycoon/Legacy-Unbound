/* Uninitialised data of code/mb/mb_font.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "mb/mb_font.h"

int message_count = 0;
int mbfont_space[0x23] = {0};
int save_textbuf_count = 0;
int font_count = 0;
int current_font_index = 0;
int save_message_count = 0;
int lock_textbuf_count[0x8] = {0};
int textbuf_count = 0;
int lock_message_count[0x8] = {0};
int lock_font_count[0x8] = {0};
char textbuf_001419D0[0x1000] = {0};
struct FontMessage messages[0x1F4] = {0}; /* PDB type (mb/mb_font.h) */
int fonts_just_removed = 0; /* a global; type not in the PDB; int in mb/mb_font.h */
unsigned int button_d_tex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int button_u_tex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int button_r_tex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int button_l_tex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int button_o_tex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int button_sq_tex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int button_tri_tex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int button_x_tex = 0; /* a global; type not in the PDB, size from the next symbol */
