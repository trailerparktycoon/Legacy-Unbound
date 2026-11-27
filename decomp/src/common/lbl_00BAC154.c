/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct WORLDHEADER;
struct worldobj;
struct mbnode;
__declspec(align(1)) struct fileinfo *world_finfo = 0; /* C's type (as src/ declares it) */
__declspec(align(4)) struct mbnode *CurWorldRoot = 0; /* C's type (as src/ declares it) */
__declspec(align(4)) struct mbnode *WorldRoot = 0; /* C's type (as src/ declares it) */
__declspec(align(4)) struct worldobj *ColWorldBase = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char worldanim_mem_size[0x4] = {0};
__declspec(align(4)) struct mbnode *ColWorldRoot = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00BAC16C[0x14] = {0};
__declspec(align(1)) unsigned char ColWorldInfo[0x84] = {0};
__declspec(align(1)) unsigned char lbl_00BAC204[0x20] = {0};
__declspec(align(1)) unsigned char world_mem_size[0x4] = {0};
__declspec(align(4)) struct WORLDHEADER *WorldHeader = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00BAC22C[0x14] = {0};
__declspec(align(1)) unsigned char WorldInfo[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC244[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC248[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC24C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC250[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC254[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC258[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC25C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC260[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC264[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC268[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC26C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC270[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC274[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC278[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC27C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC280[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC284[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC288[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC28C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC290[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC294[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC298[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC29C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2A0[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2A8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2AC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2B0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2B4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2B8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2BC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2C0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2C4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2C8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2CC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2D0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2D4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2D8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2DC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BAC2E0[0x4] = {0};
__declspec(align(1)) struct worldobj *WorldBase = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char worldobj_mem_size[0x18] = {0};
__declspec(align(1)) unsigned char WorldDir[0x40] = {0};
__declspec(align(4)) struct WORLDHEADER *ColWorldHeader = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00BAC344[0xC] = {0};
