/* Uninitialised data the PDB doesn't place (docs/data.md, "Unplaced
 * .bss"): a variable at each address something refers to, up to the next,
 * as bytes where nothing says the type. Their boundaries are the
 * references', not the original variables'. */

__declspec(align(1)) float *CompressUnit = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) float *CompressAng = 0; /* C's type (as src/ declares it) */
__declspec(align(4)) float *CompressPos = 0; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00BEDE2C[0x14] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE40[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE44[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE48[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE4C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE50[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE54[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE58[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE5C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE60[0x2] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE62[0x2] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE64[0x2] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE66[0x2] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE68[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE6C[0x14] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE80[0xC] = {0};
__declspec(align(1)) unsigned char lbl_00BEDE8C[0x74] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF00[0x20] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF20[0x28] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF48[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF4C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF50[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF54[0x5] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF59[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF5A[0x2] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF5C[0x8] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF64[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF68[0x14] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF7C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEDF80[0x3FC] = {0};
__declspec(align(1)) unsigned char lbl_00BEE37C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEE380[0x1C84] = {0};
__declspec(align(1)) unsigned char lbl_00BF0004[0xBA] = {0};
__declspec(align(1)) unsigned char lbl_00BF00BE[0x22C2] = {0};
__declspec(align(1)) unsigned char lbl_00BF2380[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BF2384[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BF2388[0x18] = {0};
__declspec(align(1)) unsigned char lbl_00BF23A0[0x1] = {0};
__declspec(align(1)) unsigned char lbl_00BF23A1[0x103] = {0};
__declspec(align(1)) unsigned char lbl_00BF24A4[0x1C] = {0};
__declspec(align(1)) unsigned char lbl_00BF24C0[0x20] = {0};
__declspec(align(1)) unsigned char lbl_00BF24E0[0x100] = {0};
__declspec(align(1)) unsigned char lbl_00BF25E0[0x20] = {0};
__declspec(align(1)) unsigned char lbl_00BF2600[0x100] = {0};
__declspec(align(1)) unsigned char lbl_00BF2700[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BF2704[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BF2708[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BF270C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BF2710[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BF2714[0x8] = {0};
