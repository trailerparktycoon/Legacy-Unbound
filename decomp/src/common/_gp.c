/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

/* ColFirstP (worldcol.h), which the code reads and writes as three floats
 * from lbl_00BABF80: cl 13 (the Xbox build) keeps the PDB's two names, one
 * after the other; other compilers get one object, so the second and third
 * floats stay inside it instead of landing on another .bss neighbour. */
#if defined(_MSC_VER) && defined(_M_IX86)
unsigned char lbl_00BABF80[0x4] = {0};
unsigned int lbl_00BABF84[0x3] = {0}; /* a global; type not in the PDB, size from the next symbol */
#else
float lbl_00BABF80[4] = {0}; /* ColFirstP (worldcol.h) */
#endif
unsigned char ColFirstP[0x10] = {0};
#if defined(_MSC_VER) && defined(_M_IX86)
unsigned char lbl_00BABFA0[0x48] = {0};
#else
/* struct worldcol (worldcol.h), whose wobj pointer makes it 0x50 bytes on
 * 64-bit builds: cam_col, wall_col. */
struct worldobj;
struct worldcol {
    float mat[4][4];
    float sqdist;
    struct worldobj *wobj;
};
struct worldcol lbl_00BABFA0 = {0}; /* cam_col */
#endif
unsigned int lbl_00BABFE8[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned char lbl_00BABFF0[0x10] = {0};
unsigned char lbl_00BAC000[0x4] = {0};
unsigned int lbl_00BAC004[0x7] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int water_col[0xc] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BAC050[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BAC060 = 0; /* a global; type not in the PDB, size from the next symbol */
struct worldobj *lbl_00BAC064 = 0; /* obj_col_obj (worldcol.h) */
unsigned int lbl_00BAC068[0x6] = {0}; /* a global; type not in the PDB, size from the next symbol */
#if defined(_MSC_VER) && defined(_M_IX86)
unsigned char lbl_00BAC080[0x48] = {0};
#else
struct worldcol lbl_00BAC080 = {0}; /* wall_col */
#endif
unsigned char lbl_00BAC0C8[0x4] = {0};
unsigned char lbl_00BAC0CC[0x4] = {0};
unsigned char lbl_00BAC0D0[0x10] = {0};
