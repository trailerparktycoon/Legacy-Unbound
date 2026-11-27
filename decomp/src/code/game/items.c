/* code\game\items.c, first part: 0x4BDD0-0x4C060 (InitItems to RandItemIdx). */
#include "shared/item.h"

struct mbnode;
struct atreelist;

/* Communal globals this file uses; the .bss past the file statics is
 * reordered against the PDB, so they keep their address names. */
extern struct atreelist *lbl_00BD4880;   /* world item models */
extern struct atreelist *lbl_00BD487C;   /* level item models */
extern struct atreelist *lbl_00BD4920;   /* weapon models */
extern struct atreelist *lbl_00BD12C4;   /* powerup models */
extern int lbl_00BD4AEC;                 /* world item model index */
extern int lbl_00BD4908;                 /* level item model index */
extern int lbl_00BED088;
extern struct mbnode *lbl_00BD492C;      /* item parent node */
extern int lbl_00BD12B8;
extern int lbl_00BD12C8;
extern int lbl_00BD4924;
extern int lbl_00BD12C0;
extern int lbl_00BD4870[3];   /* items_all.h's float[3], cleared as words */
struct item;
extern struct item *lbl_00BD48DC;   /* RuneItem (gamemain_hud.h) */
extern struct item *lbl_00BD4AE8;   /* the level's legend item (items_all.h) */
extern int lbl_00BD48F4;
extern int lbl_00BD48FC;
extern unsigned int lbl_00BD4928;        /* RandItemIdx seed */

extern char lbl_0011E400[];              /* world items path format */
extern char lbl_0011E40C[];              /* level items path format */
extern char lbl_00114B68[];              /* the objects file name */
extern char lbl_0011E41C[];              /* weapons path */
extern char lbl_0011E424[];              /* default powerups path */

extern int weapon_model;
extern int powerup_model;
extern int default_gen_count;
extern char tbuf_00136210[0x20];
extern struct mbnode *MBObjectParentNode;
extern float unitmat[4][4];
extern volatile unsigned int vb_counter;

struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
int LoadModel(char *dir, struct atreelist **atreelist, int dotexmodinit, int preload_model);
void InitTexMods(struct atreelist *list, int model);
void SetupPlayerTexMods(int i);
char *WorldItemDesc(void);
char *LevelItemDesc(void);
int FileExists(char *dir, char *name);
int sprintf(char *buf, const char *fmt, ...);

void InitItems(void)
{
    lbl_00BD4880 = 0;
    lbl_00BD4AEC = -1;
    lbl_00BD487C = 0;
    lbl_00BD4908 = -1;
}

void ResetItems(void)
{
    lbl_00BD492C = MBNewNode(MBObjectParentNode, unitmat, 1);
    MBTreeSetFlags(lbl_00BD492C, 4, 0);
    Items = 0;
    NumItems = 0;
    lbl_00BD12B8 = 0;
    lbl_00BD12C8 = 0;
    lbl_00BD4924 = 0;
    lbl_00BD12C0 = 0;
    default_gen_count = 0;
    lbl_00BD4870[0] = 0;
    lbl_00BD4870[1] = 0;
    lbl_00BD4870[2] = 0;
    lbl_00BD48DC = 0;
    lbl_00BD4AE8 = 0;
    lbl_00BD48F4 = 0;
    lbl_00BD48FC = 0;
    lbl_00BD4928 = vb_counter;
}

void LoadItems(void)
{
    if (lbl_00BD4AEC < 0 && lbl_00BED088 < 0) {
        sprintf(tbuf_00136210, lbl_0011E400, WorldItemDesc());
        lbl_00BD4AEC = LoadModel(tbuf_00136210, &lbl_00BD4880, 0, -1);
    }
    if (lbl_00BD4908 < 0) {
        sprintf(tbuf_00136210, lbl_0011E40C, LevelItemDesc());
        if (FileExists(tbuf_00136210, lbl_00114B68))
            lbl_00BD4908 = LoadModel(tbuf_00136210, &lbl_00BD487C, 0, -1);
    }
}

void SetupItemTexMods(void)
{
    if (lbl_00BD4880)
        InitTexMods(lbl_00BD4880, lbl_00BD4AEC);
    if (lbl_00BD487C)
        InitTexMods(lbl_00BD487C, lbl_00BD4908);
}

void UnloadWeaponsPowerups(void)
{
    weapon_model = -1;
    powerup_model = -1;
}

void LoadWeapons(void)
{
    if (weapon_model < 0)
        weapon_model = LoadModel(lbl_0011E41C, &lbl_00BD4920, 0, -1);
}

void LoadPowerups(char *desc)
{
    if (!desc)
        desc = lbl_0011E424;
    if (powerup_model < 0)
        powerup_model = LoadModel(desc, &lbl_00BD12C4, 0, -1);
}

void SetupWeaponPowerupTexMods(void)
{
    int i;

    if (lbl_00BD4920)
        InitTexMods(lbl_00BD4920, weapon_model);
    if (lbl_00BD12C4)
        InitTexMods(lbl_00BD12C4, powerup_model);
    for (i = 0; i < 4; i++)
        SetupPlayerTexMods(i);
}

int RandItemIdx(int idx, int max, int use)
{
    int r;

    if (max)
        r = ((lbl_00BD4928 >> 5) + idx) % (unsigned int)max;
    else
        r = 0;
    if (use)
        lbl_00BD4928 += 439;
    return r;
}