/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) unsigned char mini_inv_model[0xC] = {0};
__declspec(align(1)) unsigned char mini_inventory_states[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD964[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD968[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD96C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD970[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD974[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD978[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD97C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD980[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BCD984[0x7C] = {0};
