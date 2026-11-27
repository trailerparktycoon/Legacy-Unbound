/* struct plyr_iteminfo, the static item info _AppendItemToLevel builds
 * (an iteminfo row, 0x50 on the Xbox): gMikeyPUPInfo's type. */
#ifndef GAME_PLAYER_ITEMINFO_H
#define GAME_PLAYER_ITEMINFO_H

struct atreeheader;

struct plyr_iteminfo {
    int type;                                    /* 0x00 */
    int subtype;                                 /* 0x04 */
    short flags;                                 /* 0x08 */
    short unk0A;                                 /* 0x0A */
    float unk0C;                                 /* 0x0C */
    float unk10;                                 /* 0x10 */
    int unk14;                                   /* 0x14 */
    int unk18;                                   /* 0x18 */
    int unk1C;                                   /* 0x1C */
    int unk20;                                   /* 0x20 */
    int unk24;                                   /* 0x24 */
    char desc[0x10];                             /* 0x28 */
    int unk38;                                   /* 0x38 */
    unsigned int props;                          /* 0x3C */
    short unk40;                                 /* 0x40 */
    short unk42;                                 /* 0x42 */
    short unk44;                                 /* 0x44 */
    short unk46;                                 /* 0x46 */
    short unk48;                                 /* 0x48 */
    short unk4A;                                 /* 0x4A */
    struct atreeheader *atreehdr;                /* 0x4C */
};

#endif
