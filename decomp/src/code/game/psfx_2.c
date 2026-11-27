/* code\game\psfx.c, a later unit: ClearPlyrData and ClearAllPlyrData
 * (0x744A0-0x74510), the tail of the file. ResolvePlyrData (a static with
 * its argument in esi) and its caller LoadPlyrData before them are
 * psfx_6.c, non-matching (docs/matching.md, Parked). */
#include "shared/player.h"
#include "game/psfx.h"

struct atreelist;
struct WAD {
    unsigned int *base;
    unsigned int TOCentries;
    struct WADentry *TOC;
};

/* playermodelinfo (PDB layout), PlayerModelData's entries; only the sfx
 * tree list is used here. Communal, unnamed. */
struct playermodelinfo {
    /* game/player.h's fields: they keep the offsets right on 64-bit builds */
    int type;                                /* 0x00 */
    int color;                               /* 0x04 */
    int level;                               /* 0x08 */
    char *hidden;                            /* 0x0C */
    int model;                               /* 0x10 */
    int atree;                               /* 0x14 */
    int geosize;                             /* 0x18 */
    int animsize;                            /* 0x1C */
    int texsize;                             /* 0x20 */
    struct atreelist *animmem;               /* 0x24 */
    int anim2size;                           /* 0x28 */
    int atree2;                              /* 0x2C */
    struct atreelist *anim2mem;              /* 0x30 */
    int model2;                              /* 0x34 */
    int atree3;                              /* 0x38 */
    int geo2size;                            /* 0x3C */
    int anim3size;                           /* 0x40 */
    int tex2size;                            /* 0x44 */
    struct atreelist *sfxatreelist;          /* 0x48 anim3mem */
}; /* 0x4C */

/* Communal globals, unnamed: PlayerModelData, PlayerData, plyr_data_copy
 * and plyr_data_size (their PDB names). */
#define PlayerModelData lbl_00BCDA00
#define PlayerData lbl_00BB4EE0
#define plyr_data_copy lbl_00BB4E80
#define plyr_data_size lbl_00BB4EA0
extern struct playermodelinfo PlayerModelData[4];
extern struct plyr_data *PlayerData[4];
extern void *plyr_data_copy[4];
extern int plyr_data_size[16];

extern int plyr_data_type[4];
extern char tbuf_00136AAC[0x20];
extern void *plyr_data_mem[16];
extern unsigned __int64 AuxLevels;

/* The WAD tags: the original's macro spells each tag out once per
 * character, and each copy of the string is kept. */
extern char lbl_00125014[], lbl_0012501C[], lbl_00125024[], lbl_0012502C[];
extern char lbl_00125034[], lbl_0012503C[], lbl_00125044[], lbl_0012504C[];
extern char lbl_00125054[], lbl_0012505C[], lbl_00125064[], lbl_0012506C[];
extern char lbl_00125074[];         /* the missing data file message */

#define WADTAG(a, b, c, d) \
    ((((a[0] << 8 | b[1]) << 8 | c[2]) << 8) | d[3])

void PlayerSfxInitData(struct player *pp, struct plyr_sfx *sfx, int num,
                       struct atreelist *atreelist);
int LoadPdataFile(int alttype);
int LoadGauntWorldDone(int a, int b);
void FatalErrorf(char *fmt, ...);
char MBSetupWad(struct WAD *wad, void *base);
void *MBGetFromWad(struct WAD *wad, unsigned int tag, int *length);

/* Frees player index's custom effects. */
void ClearPlyrData(int index)
{
    PlayerSfxClearData(PLYRDATA_SFX(PlayerData[index]), PlayerData[index]->numsfx);
    PlayerData[index]->initflag = 0;
}

/* The same for every player with data. */
void ClearAllPlyrData(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (PlayerData[i])
            ClearPlyrData(i);
    }
}
