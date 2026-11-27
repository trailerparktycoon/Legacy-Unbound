/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */
#include "game/player_iteminfo.h"

struct blitinst *lbl_00BCD700[0x4] = {0}; /* a pointer array where C uses it */
__declspec(align(32)) struct plyr_iteminfo gMikeyPUPInfo = {0}; /* the type player.4.c uses */
__declspec(align(32)) struct blitinst *lbl_00BCD780[4][12] = {0}; /* a pointer array where C uses it */
unsigned char lbl_00BCD840[0x4] = {0};
unsigned char lbl_00BCD844[0x4] = {0};
__declspec(align(32)) struct blitinst *lbl_00BCD860[4][6] = {0}; /* a pointer array where C uses it */
struct mbnode *PlayerRootNode = 0; /* a pointer where C uses it */
__declspec(align(32)) struct blitinst *lbl_00BCD8E0[4][7] = {0}; /* a pointer array where C uses it */
unsigned char It[0x4] = {0};
