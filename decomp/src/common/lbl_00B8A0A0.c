/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char MboxTimers[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0A4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0A8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0AC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0B0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0B4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0B8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0BC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0C0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0C4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0C8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0CC[0x4] = {0};
__declspec(align(1)) unsigned char MboxStats[0x10] = {0};
__declspec(align(1)) unsigned char MboxCounts[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0E4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0E8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0EC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0F0[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0F4[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0F8[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A0FC[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A100[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A104[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A108[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00B8A10C[0x4] = {0};
