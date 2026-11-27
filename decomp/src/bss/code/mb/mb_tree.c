/* Uninitialised data of code/mb/mb_tree.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm.
 *
 * The four node pointers have the type the C that uses them declares
 * (extern struct mbnode *, in mb_tree_all.h, mb_tree.4.c and others). On
 * the Xbox that is the same 4 bytes. On a 64-bit build an unsigned int
 * here gave each pointer a 4-byte slot that its 8-byte loads and stores
 * ran past, into the next variable. */

struct mbnode;

unsigned int MBNumNodes = 0; /* a global; type not in the PDB, size from the next symbol */
struct mbnode *MBNodeHead = 0; /* not in the PDB; a pointer where C uses it */
unsigned int MB_fog_mode = 0; /* a global; type not in the PDB, size from the next symbol */
struct mbnode *parent_of_remove_node = 0; /* PDB type */
unsigned int pb_enable_debug_blit = 0; /* a global; type not in the PDB, size from the next symbol */
struct mbnode *MBFontNode = 0; /* not in the PDB; MBTreeInit's node (mb_tree.2.c) */
struct mbnode *MBPsysDrawNode = 0; /* not in the PDB; MBTreeInit's node (mb_tree.2.c) */
