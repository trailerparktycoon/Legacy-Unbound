/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

struct shop_item;
struct blitinst;

struct shop_item *lbl_00BADB50 = 0; /* shop_itemtab (shop_all.h) */
unsigned int lbl_00BADB54[0x3] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BADB60[0x400] = {0};
struct blitinst *lbl_00BADF60[4][64] = {0}; /* shop_item_blits (shop_all.h) */
unsigned char lbl_00BAE360[0x400] = {0};
unsigned char lbl_00BAE760[0x4] = {0};
struct mbnode *lbl_00BAE764 = 0; /* C's type (as src/ declares it) */
unsigned char SfxParentNode[0x4] = {0};
unsigned int lbl_00BAE76C[0x5] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BAE780[0xB4] = {0};
unsigned char lbl_00BAE834[0x4] = {0};
unsigned char lbl_00BAE838[0x4] = {0};
unsigned char lbl_00BAE83C[0x4] = {0};
