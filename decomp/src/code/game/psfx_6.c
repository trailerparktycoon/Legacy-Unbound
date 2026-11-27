/* code\game\psfx.c: ResolvePlyrData and LoadPlyrData (0x74270-0x744A0),
 * between psfx_3.c's run and psfx_2.c. This unit is ResolvePlyrData
 * (0x74270-0x742B0), which matches; statics.txt exports it. LoadPlyrData is
 * the non-matching unit psfx_6b.c, which includes this file (block order
 * only; docs/matching.md, Parked). Our cl places the doresolve block
 * (plyr_data_type already alttype, state 0) before the missing-file
 * FatalErrorf; the original places it after, and swaps index and alttype
 * between ebx and ebp. A goto, an early return or folded conditions don't
 * move it; writing the data check as if (!plyr_data_mem[alttype]) FatalErrorf
 * else ... gives the right registers but puts the reload last. On
 * 64-bit builds the plyr_data record's sfx and damage slots hold offsets
 * (game/psfx.h). */
#include <string.h>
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
 * character, and each copy of the string is kept; each label is the
 * character it reads (the second copy's second byte, and so on). */
extern char lbl_00125014[], lbl_0012501D[], lbl_00125026[], lbl_0012502F[];
extern char lbl_00125034[], lbl_0012503D[], lbl_00125046[], lbl_0012504F[];
extern char lbl_00125054[], lbl_0012505D[], lbl_00125066[], lbl_0012506F[];
extern char lbl_00125074[];         /* the missing data file message */

#define WADTAG(a, b, c, d) \
    ((((a[0] << 8 | b[0]) << 8 | c[0]) << 8) | d[0])

void PlayerSfxInitData(struct player *pp, struct plyr_sfx *sfx, int num,
                       struct atreelist *atreelist);
int LoadPdataFile(int alttype);
int LoadGauntWorldDone(int a, int b);
void FatalErrorf(char *fmt, ...);
char MBSetupWad(struct WAD *wad, void *base);
void *MBGetFromWad(struct WAD *wad, unsigned int tag, int *length);

/* Sets up player index's effect slots from its loaded data. */
static void ResolvePlyrData(int index)
{
    PlayerSfxInitData(&players[index], PLYRDATA_SFX(PlayerData[index]),
                      PlayerData[index]->numsfx,
                      PlayerModelData[index].sfxatreelist);
    PlayerData[index]->initflag = 1;
}

/* Gives player index a copy of class alttype's data, unless it has it
 * already; doresolve also sets up its effects. */
void LoadPlyrData(int index, int alttype, int doresolve)
{
    int numplyrsfx;
    int numplyrdamage;
    int numplyr;
    struct WAD wad;

    if (index < 0 || alttype < 0)
        return;
    if (plyr_data_type[index] == alttype) {
        if (players[index].state) {
            if (!doresolve)
                return;
        } else {
            if (doresolve && !PlayerData[index]->initflag)
                ResolvePlyrData(index);
            return;
        }
    }
    if ((AuxLevels & 0x10) && LoadGauntWorldDone(0, -1))
        LoadPdataFile(alttype);
    if (plyr_data_mem[alttype]) {
        memcpy(plyr_data_copy[index], plyr_data_mem[alttype],
               plyr_data_size[alttype]);
        MBSetupWad(&wad, plyr_data_copy[index]);
        PlayerData[index] = MBGetFromWad(&wad,
                                         WADTAG(lbl_00125014, lbl_0012501D,
                                                lbl_00125026, lbl_0012502F),
                                         &numplyr);
        GDL_FILEPTR_SET(PlayerData[index], PlayerData[index]->sfx,
                        MBGetFromWad(&wad,
                                     WADTAG(lbl_00125034, lbl_0012503D,
                                            lbl_00125046, lbl_0012504F),
                                     &numplyrsfx));
        GDL_FILEPTR_SET(PlayerData[index], PlayerData[index]->damage,
                        MBGetFromWad(&wad,
                                     WADTAG(lbl_00125054, lbl_0012505D,
                                            lbl_00125066, lbl_0012506F),
                                     &numplyrdamage));
        PlayerData[index]->initflag = 0;
        plyr_data_type[index] = alttype;
        if (doresolve)
            ResolvePlyrData(index);
    } else {
        FatalErrorf(lbl_00125074, tbuf_00136AAC);
    }
}
