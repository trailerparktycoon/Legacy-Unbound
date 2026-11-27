/* code\game\gauntworld.c, second part, second unit: 0x49F30-0x4A210
 * (LoadGauntWorldStart). Starts the background load of a wave: the world
 * data, the level directory, the enemy types and each type's models (the
 * bosses' files by name, the rest through AllocEnemy), then the items.
 * A negative wave stops the loader. LoadGauntWorldDone (gauntworld.4b.c)
 * runs the load state this sets. */
#include <stdio.h>
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"

struct atreelist;

void LoadWorldData(int wave);
int StartWorldLoad(char *dir);
void GetEnemyTypes(void);
int LoadModel(char *dir, struct atreelist **atreelist, int dotexmodinit, int preload_model);
int CritterLoadFile(const char *dir, const char *name);
void CritterLoadAllTypes(int a);
int AllocEnemy(int type, int n);
int BytesFree(void);
void InitItems(void);
void LockModels(int level);

extern int vb_counter;
extern int load_model_time;
extern int enemy_typeidx;
extern char load_world_dir[];
extern int other_mem_size;
extern int weap_mem_size;
extern int enemy_mem_size[8];
extern int TowerWave;
extern int PrevWorld;
extern int PrevLevel;
extern int lbl_00BD4C00;                     /* CurWorld */
extern int lbl_00BD4BC0;                     /* CurLevel */
extern int lbl_00BD4BAC;                     /* the last world played */
extern int lbl_00BD4BA0;                     /* the last level played */
extern int lbl_00BD4BE0[8];                  /* EnemySubType stays unnamed */
extern int lbl_00B891A0;                     /* memory in use, in bytes */
/* Options.gen_active (0xBD4D28). Named as a field so that 64-bit builds,
 * which give a leftover lbl_ its own storage, read the option default_options
 * sets. */
#define lbl_00BD4D28 (Options.gen_active)
extern int lbl_00BED088;
extern int lbl_00BDB1B4;                     /* the generator model */
extern int lbl_0011E170;                     /* load state */

/* The file's strings, each its own copy in .data (no pooling): the dir
 * "critter" before every boss file name, "levels/level%s" and "gen". */
extern char lbl_0011DFA8[], lbl_0011E174[];
extern char lbl_0011E178[], lbl_0011E184[], lbl_0011E18C[], lbl_0011E198[];
extern char lbl_0011E1A0[], lbl_0011E1AC[], lbl_0011E1B4[], lbl_0011E1C0[];
extern char lbl_0011E1C8[], lbl_0011E1D4[], lbl_0011E1DC[], lbl_0011E1E8[];
extern char lbl_0011E1F0[], lbl_0011E1FC[], lbl_0011E204[], lbl_0011E210[];
extern char lbl_0011E218[], lbl_0011E224[], lbl_0011E22C[], lbl_0011E238[];
extern char lbl_0011E240[], lbl_0011E24C[], lbl_0011E254[], lbl_0011E260[];
extern char lbl_0011E268[], lbl_0011E274[], lbl_0011E27C[], lbl_0011E288[];
extern char lbl_0011E290[], lbl_0011E29C[], lbl_0011E2A4[], lbl_0011E2B0[];

#define EnemySubType lbl_00BD4BE0
#define load_state lbl_0011E170

int LoadGauntWorldStart(int wave)
{
    char tbuf[16];
    int ret;
    int i, type;

    load_model_time = vb_counter;
    if (wave < 0) {
        StartWorldLoad(0);
        return load_state = -1;
    }
    LoadWorldData(wave);
    PrevWorld = lbl_00BD4C00;
    PrevLevel = lbl_00BD4BC0;
    if (lbl_00BD4C00 != 13) {
        lbl_00BD4BAC = lbl_00BD4C00;
        lbl_00BD4BA0 = lbl_00BD4BC0;
    }
    sprintf(load_world_dir, lbl_0011DFA8, level_data->name);
    load_state = 0;
    other_mem_size = lbl_00B891A0;
    ret = StartWorldLoad(load_world_dir);
    GetEnemyTypes();
    if (lbl_00BD4D28 < 2 && lbl_00BED088 < 0 && wave != TowerWave && lbl_00BDB1B4 < 0)
        lbl_00BDB1B4 = LoadModel(lbl_0011E174, 0, 0, -1);
    for (i = 0; i < 8; i++) {
        type = EnemyType[i];
        enemy_mem_size[i] = 0;
        switch (type) {
        case 34: CritterLoadFile(lbl_0011E184, lbl_0011E178); break;  /* dragon.wad */
        case 35: CritterLoadFile(lbl_0011E198, lbl_0011E18C); break;  /* chimera.wad */
        case 36: CritterLoadFile(lbl_0011E1AC, lbl_0011E1A0); break;  /* djinn.wad */
        case 37: CritterLoadFile(lbl_0011E1C0, lbl_0011E1B4); break;  /* drider.wad */
        case 38: CritterLoadFile(lbl_0011E1D4, lbl_0011E1C8); break;  /* pboss.wad */
        case 39: CritterLoadFile(lbl_0011E1E8, lbl_0011E1DC); break;  /* yeti.wad */
        case 41: CritterLoadFile(lbl_0011E1FC, lbl_0011E1F0); break;  /* lich.wad */
        case 40: CritterLoadFile(lbl_0011E210, lbl_0011E204); break;  /* wraith.wad */
        case 42: CritterLoadFile(lbl_0011E224, lbl_0011E218); break;  /* skorne1.wad */
        case 43: CritterLoadFile(lbl_0011E238, lbl_0011E22C); break;  /* skorne2.wad */
        case 44: CritterLoadFile(lbl_0011E24C, lbl_0011E240); break;  /* garm.wad */
        case 29:
            if (lbl_00BD4C00 == 9)
                CritterLoadFile(lbl_0011E260, lbl_0011E254);           /* golemI.wad */
            else if (lbl_00BD4C00 == 6)
                CritterLoadFile(lbl_0011E274, lbl_0011E268);           /* golemF.wad */
            else
                CritterLoadFile(lbl_0011E288, lbl_0011E27C);           /* golem.wad */
            break;
        case 33: CritterLoadFile(lbl_0011E29C, lbl_0011E290); break;  /* general.wad */
        case 32:
            sprintf(tbuf, lbl_0011E2A4, EnemyData[i]->desc);         /* "gar_%s.wad" */
            CritterLoadFile(lbl_0011E2B0, tbuf);
            break;
        default:
            if (type >= 0) {
                enemy_mem_size[i] = BytesFree();
                AllocEnemy(type, EnemySubType[i]);
                enemy_mem_size[i] -= BytesFree();
            }
            continue;
        }
        EnemyType[i] = -1;
    }
    CritterLoadAllTypes(0);
    enemy_typeidx = 0;
    if (wave != TowerWave)
        InitItems();
    weap_mem_size = 0;
    LockModels(2);
    return ret;
}
