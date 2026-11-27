/* Uninitialised data of code/mb/pb_global.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

struct PBGLOBAL_WINDOW *pbg_win = 0;
struct PBGLOBAL_ERROR *pbg_err = 0;
struct PBGLOBAL_RENDER *pbg_render = 0;
struct PBGLOBAL_GEOM *pbg_geom = 0;
struct PBGLOBAL_SCREEN *pbg_scrn = 0;
struct PBGLOBAL_MEM *pbg_mem = 0;
struct PBGLOBAL_UTILS *pbg_utils = 0;
struct PBGLOBAL_MODEL *pbg_model = 0;
struct PBGLOBAL_DIAG *pbg_diag = 0;
struct PBGLOBAL_BLIT *pbg_blit = 0;
struct PBGLOBAL_TEXT *pbg_text = 0;
struct PBGLOBAL_ATTRIBUTE *pbg_att = 0;
struct PBGLOBAL_FRAME *pbg_frm = 0;
struct PBGLOBAL_TEXTURE *pbg_tex = 0;
struct PBWINDOW *pbg_cwin = 0;
struct PBFRAMEBUF *pbg_cfrm = 0;
struct PBGLOBAL_STATS *pbg_stats = 0;
struct PBGLOBAL *pbg = 0; /* not in the PDB; pbInitGlobal points it at pb_global (mb/pb_global.h) */
unsigned int pb_global_ok = 0; /* a global; type not in the PDB, size from the next symbol */
