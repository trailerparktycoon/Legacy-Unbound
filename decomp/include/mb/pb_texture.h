/* code\mb\pb_texture.cpp's texture nodes, shared by pb_texture.cpp and
 * pb_texture_rest.cpp (layout from the PDB's sVideoSpaceNode_s). */
#ifndef MB_PB_TEXTURE_H
#define MB_PB_TEXTURE_H

enum sDataType { sDataTypePalette, sDataTypeTexture, sNumDataTypes };

struct sVideoSpaceNode_s {
    unsigned int TexIndex;             /* 0x00 */
    enum sDataType DataType;           /* 0x04 */
    int Width;                         /* 0x08 */
    int Height;                        /* 0x0C */
    unsigned int PalIndex;             /* 0x10 */
    int Format;                        /* 0x14 */
    unsigned int BaseAddr;             /* 0x18 */
    unsigned int EndAddr;              /* 0x1C */
    void *Ptr;                         /* 0x20 */
    struct sVideoSpaceNode_s *Next;    /* 0x24 */
};                                     /* 0x28 (0x30 with 8-byte pointers) */

/* sXlatModelTextures gives each ROMTEX one of these as its TexDef: node [0]
 * is the palette's, node [1] the texture's (sSetTexture, pbLoadTex). The
 * PDB has no type for the block; 0x50 on the Xbox. */
struct XLATTEX {
    struct sVideoSpaceNode_s node[2];
};

#endif
