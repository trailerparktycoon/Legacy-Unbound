/* Uninitialised data of code/mb/pb_tree.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

unsigned int matrix_stack[0x400] = {0}; /* float[0x4][0x4][0x40] */
int matrix_level = 0;
unsigned int view_flag[0x180] = {0};
int clear_alpha_dist = 0;
int node_flags[0x40] = {0};
int skiped_nodes = 0;
float alpha_tree_dist_add = 0;
unsigned int pb_debug_node_gettex_cnt = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int pb_debug_node_draw_cnt = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int pb_debug_node = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int DmaLoadPage = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int MaxDmaLoadPage = 0; /* a global; type not in the PDB, size from the next symbol */
