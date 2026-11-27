/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

struct mbnode;
struct bosscam_win;
__declspec(align(4)) void *extern_timerFYB_descs = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00B88FDC[0x4] = {0};
__declspec(align(1)) unsigned char TimersFYB[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B88FE4[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00B88FEC[0x20] = {0};
__declspec(align(1)) unsigned char lbl_00B8900C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B89010[0x1C] = {0};
__declspec(align(1)) unsigned char lbl_00B8902C[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00B8903C[0x30] = {0};
__declspec(align(1)) unsigned char lbl_00B8906C[0xE4] = {0};
__declspec(align(1)) unsigned char lbl_00B89150[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B89154[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00B8915C[0x4] = {0};
__declspec(align(1)) unsigned char EnableTimers[0x4] = {0};
__declspec(align(4)) void *extern_timersFYB = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) int *lbl_00B89168 = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char MEM_BYTES[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B89170[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00B89180[0x20] = {0};
__declspec(align(1)) unsigned char lbl_00B891A0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B891A4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B891A8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B891AC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B891B0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B891B4[0x4] = {0};
__declspec(align(1)) unsigned char max_scrolling_errors[0x4] = {0};
__declspec(align(1)) unsigned char ErrorLine[0x4] = {0};
__declspec(align(1)) unsigned char break_wait[0x4] = {0};
__declspec(align(4)) struct bosscam_win *lbl_00B891C4 = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00B891C8[0x18] = {0};
__declspec(align(1)) unsigned char MboxWindow[0x140] = {0};
__declspec(align(1)) unsigned char lbl_00B89320[0x560] = {0};
__declspec(align(1)) struct mbnode *MBPsysDeletedNodes = 0; /* C's type (as src/ declares it) */
__declspec(align(4)) struct mbnode *MBEmptyNodes = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00B89888[0x18] = {0};
