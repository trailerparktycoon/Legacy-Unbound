/* Uninitialised data of code/game/controls.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "game/controls.h"

unsigned int sw_cnt[0x30] = {0}; /* int[0xC][0x4] */
unsigned int plr_sw_idx[0x4] = {0};
SPMOVE SpecialMoves[4][13] = {0}; /* PDB struct SPMOVE[0xD][0x4] (game/controls.h) */
unsigned int JoyAng[0x31] = {0}; /* float[0x7][0x7] */
unsigned int JoyMag[0x31] = {0}; /* float[0x7][0x7] */
unsigned int plr_levels[0x4] = {0};
int aiPadLastState[0x4] = {0};
unsigned char abHasActuator[0x4] = {0};
int updated = 0;
unsigned int plr_sw_cnt[0x4] = {0};
unsigned int aallPadDmaBuffer[0x40] = {0}; /* unsigned int[0x10][0x4] */
int aiPadTermID[0x4] = {0};
unsigned int old_plr_levels[0x4] = {0};
unsigned int right_jstick[0x4] = {0};
unsigned int plr_repedges[0x4] = {0};
unsigned int sw_idx[0x30] = {0}; /* int[0xC][0x4] */
unsigned int plr_edges[0x4] = {0};
unsigned int AuxLevels[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int AuxLevelsRead[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int AuxEdges[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
int aux_sel_active = 0;
unsigned int single_step_switch = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int debug_switch = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int controller_lost = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int controls_poll_mtap = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int joy_timeout[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int mtap_port_open[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int joy_port_open[0x8] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int joy_port_busy = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int joy_port_state = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int mtap_lib = 0; /* a global; type not in the PDB, size from the next symbol */
int ctrls_initialized = 0;
unsigned int ctrls_mutex = 0; /* a global; type not in the PDB, size from the next symbol */
int disable_player_controls = 0;
int allow_assignments = 0;
