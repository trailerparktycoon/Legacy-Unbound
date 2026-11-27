/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

/* Xbox layout only, for now: these hold 32-bit words where the game has
 * pointers, so 64-bit builds use the port's host-sized .bss stubs instead
 * (docs/data.md, "Unplaced .bss"). */
struct atreeheader;
#ifdef _MSC_VER
unsigned char reads_last_frame[0x4] = {0};
unsigned int lbl_00BEAEFC = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BEAF00[0x10] = {0};
unsigned char lbl_00BEAF10[0x8] = {0};
unsigned int lbl_00BEAF18[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BEAF20[0x10] = {0};
unsigned char lbl_00BEAF30[0x10] = {0};
unsigned char lbl_00BEAF40[0x10] = {0};
/* One object, which asm reaches in the middle by the names at its later
 * words: cl 13 (the Xbox build) defines those names, one after another as
 * the original laid them out; other compilers get the whole object, so code
 * that indexes it stays inside. */
#if defined(_MSC_VER) && defined(_M_IX86)
unsigned int lbl_00BEAF50 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BEAF54[0x3] = {0}; /* a global; type not in the PDB, size from the next symbol */
#else
unsigned int lbl_00BEAF50[0x4] = {0}; /* JoyEdges, each pad's new presses (controls_whole.c) */
#endif
struct atreeheader *lbl_00BEAF60[28][3] = {0}; /* C's type (as src/ declares it) */
unsigned char lbl_00BEB0B0[0x4] = {0};
struct atreeheader *lbl_00BEB0B4 = 0; /* C's type (as src/ declares it) */
struct atreeheader *lbl_00BEB0B8 = 0; /* C's type (as src/ declares it) */
unsigned int lbl_00BEB0BC = 0; /* a global; type not in the PDB, size from the next symbol */
struct atreeheader *lbl_00BEB0C0[4][5] = {0}; /* C's type (as src/ declares it) */
unsigned int lbl_00BEB110[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BEB120[0x20] = {0};
unsigned char lbl_00BEB140[0x50] = {0};
struct atreeheader *lbl_00BEB190 = 0; /* C's type (as src/ declares it) */
unsigned int lbl_00BEB194[0x3] = {0}; /* a global; type not in the PDB, size from the next symbol */
struct atreeheader *lbl_00BEB1A0[4][2] = {0}; /* C's type (as src/ declares it) */
struct atreeheader *lbl_00BEB1C0 = 0; /* C's type (as src/ declares it) */
struct atreeheader *lbl_00BEB1C4 = 0; /* C's type (as src/ declares it) */
unsigned int lbl_00BEB1C8[0x6] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BEB1E0[0x14] = {0};
struct atreeheader *lbl_00BEB1F4 = 0; /* C's type (as src/ declares it) */
struct atreeheader *lbl_00BEB1F8 = 0; /* C's type (as src/ declares it) */
struct atreeheader *lbl_00BEB1FC = 0; /* C's type (as src/ declares it) */
struct atreeheader *lbl_00BEB200 = 0; /* C's type (as src/ declares it) */
unsigned int lbl_00BEB204[0x7] = {0}; /* a global; type not in the PDB, size from the next symbol */
struct atreeheader *lbl_00BEB220[5] = {0}; /* C's type (as src/ declares it) */
struct atreeheader *lbl_00BEB234 = 0; /* C's type (as src/ declares it) */
#endif
