/* code\game\gauntworld.c, seventh part: 0x4B150-0x4B5D0 (GauntWorldInit),
 * setting up a world once its data is loaded. The player loop walks a
 * pointer based at quest_item, and n = 4 is set before the lightning_desc
 * struct copies, which is what gets cl to schedule them as the original does. */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "shared/gauntworld.h"
#include "shared/player.h"
#include "shared/world.h"

struct atreelist;

void NewWorld(void);
void GetEnemyTypes(void);
int LoadModel(char *dir, struct atreelist **atreelist, int dotexmodinit, int preload_model);
void LoadEnemy(int type, int subtype);
int BytesFree(void);
void LoadWeapons(void);
void LoadPowerups(char *desc);
void LoadItems(void);
void InitTexMods(struct atreelist *list, int model);
void SetupEnemyTexMods(void);
void SetupWeaponPowerupTexMods(void);
void SetupItemTexMods(void);
void SetupPlayerTexMods(int pnum);
void InitEffects(void);
void InitItemInfoData(void);
void CritterInitAllMoves(void);
int PlayerHasLegendItem(int pnum, int world);
struct worldobj *FindWorldObject(char *desc);
void MBTreeSetFlags(struct mbnode *node, int flags, int set);
float Random(float range);
void world_update(void);
void AddItemInstList(void);
void AddLocatorInstList(void);
void InitDynGrid(float size, float height);
void SetupDynGrid(void);
void CreateDynobjGrid(void);
void DoEnemyPickupItems(void);
void SumnerInit(void);
void mini_inventory_reset(void);
void AppendBigapePowerupsToScene(void);
void AudioEndGame();

/* Stubs folded into AudioEndGame, called with their own arguments. */
#define WorldDebugf ((void (*)(char *, char *))AudioEndGame)
#define WorldFog ((void (*)(int, int, float, float, float, int, int))AudioEndGame)

struct lname { char c[4]; };
struct c15 { char c[15]; };
struct c13 { char c[13]; };

/* The inline strcpy of a 14- and a 12-character literal. */
#define COPY15(d, s) (((int *)(d))[0] = ((int *)(s))[0], ((int *)(d))[1] = ((int *)(s))[1], \
    ((int *)(d))[2] = ((int *)(s))[2], *(short *)((d) + 12) = *(short *)((s) + 12), \
    (d)[14] = (s)[14])
#define COPY13(d, s) (((int *)(d))[0] = ((int *)(s))[0], ((int *)(d))[1] = ((int *)(s))[1], \
    ((int *)(d))[2] = ((int *)(s))[2], (d)[12] = (s)[12])

/* A level name test: a zero byte in the level's name matches anything. */
static __inline int LevelIs(struct lname n)
{
    return level_data->name[0] == n.c[0]
        && (!level_data->name[1] || level_data->name[1] == n.c[1])
        && (!level_data->name[2] || level_data->name[2] == n.c[2])
        && (!level_data->name[3] || level_data->name[3] == n.c[3]);
}

extern float Time;
extern float WorldStartTime;
extern float WorldEndTime;
extern int AutoUnlockTimer;
extern int AutoUnlockReset;
extern int did_fog_init;
extern int BossIndex;
extern int QuestWallSfx;
extern int WorldHasGates;
extern int game_mode;
extern char *powerup_desc;
extern int weap_mem_size;
extern int item_mem_size;
extern int print_world_mem_sizes;
extern int fog_fadein_color;
extern float GlobalInten;
extern struct Options_s { int pad[2]; int nplayers; } Options;
extern int lightning_num;
extern char lightning_desc[0x20];
extern struct worldobj *lightning_wobj[4];
extern float lightning_time[4];
extern char tbuf_001355C0[];
extern int lbl_00BD4BE0[8];             /* EnemySubType */
extern int lbl_00BED088;
extern float lbl_00BD4B94;
extern int lbl_00BB4F50[3];
extern int lbl_00BCD844;
extern int lbl_00BD4B20;
extern float QuestItemTimer;
extern int QuestWeaponSfx;
extern int lbl_00BD4BB4;
extern int lbl_00BD4C00;                /* CurWorld */
extern int lbl_00BDB040[];
extern int lbl_00BDB1B4;
extern int lbl_00BED368;
#include "shared/objgrp.h"
extern struct OBJGRP lbl_00BED2A0;      /* good_wiz_objgrp (src/common) */
extern int GargoyleState;
extern char lbl_0011E0B8[];
extern struct lname lbl_0011E0BC;
extern char lbl_0011E0C0[15];
extern struct lname lbl_0011E0D0;
extern char lbl_0011E0D4[13];
extern char lbl_0011E0E4[];
extern char lbl_0011E0EC[];

void GauntWorldInit(void)
{
    int i;
    int mem;
    int t;
    int n;
    struct worldobj *w;
    int *q;

    WorldStartTime = Time;
    AutoUnlockReset = AutoUnlockTimer = 18000;
    WorldEndTime = 0;
    did_fog_init = 0;
    lbl_00BD4B94 = -100.0f;
    lbl_00BB4F50[0] = 0;
    lbl_00BB4F50[1] = 0;
    lbl_00BB4F50[2] = 0;
    lbl_00BCD844 = 0;
    BossIndex = -1;
    lbl_00BD4B20 = 0;
    QuestItemTimer = 0;
    QuestWeaponSfx = -1;
    QuestWallSfx = -1;
    WorldHasGates = 0;
    lbl_00BD4BB4 = 0;
    if (lbl_00BED088 >= 0 && lbl_00BED088 < 43) {
        lbl_00BD4B20 = 0;
        for (i = 0, q = &players[0].quest_item; (int)q < (int)&players[4].quest_item; q = (int *)((char *)q + sizeof(players[0])), i++) {
            int st = ((struct player *)((char *)q - offsetof(struct player, quest_item)))->state;
            if (st == 1 || st == 5 || st == 3) {
                if (!lbl_00BD4B20 && PlayerHasLegendItem(i, lbl_00BD4C00)) {
                    *q = 1;
                    lbl_00BD4B20 = 1;
                    QuestItemTimer = 0;
                } else
                    *q = 0;
            }
        }
    }
    NewWorld();
    lbl_00BD4B94 = WorldInfo.worldmin[1] - 4.5;
    GetEnemyTypes();
    if (Options.nplayers < 2 && lbl_00BED088 < 0 && lbl_00BD4C00 != 13 && lbl_00BDB1B4 < 0)
        lbl_00BDB1B4 = LoadModel(lbl_0011E0B8, 0, 0, -1);
    for (i = 0; i < 8; i++) {
        t = EnemyType[i];
        if (t != 29 && (t <= 31 || t > 44) && t >= 0 && !lbl_00BDB040[t])
            LoadEnemy(t, lbl_00BD4BE0[i]);
    }
    mem = BytesFree();
    if (!(game_mode & 0x8000))
        LoadWeapons();
    LoadPowerups(powerup_desc);
    weap_mem_size += mem - BytesFree();
    mem = BytesFree();
    LoadItems();
    item_mem_size = mem - BytesFree();
    if (WorldInfo.atreelist)
        InitTexMods(WorldInfo.atreelist, WorldInfo.model);
    SetupEnemyTexMods();
    SetupWeaponPowerupTexMods();
    SetupItemTexMods();
    for (i = 0; i < 4; i++)
        SetupPlayerTexMods(i);
    InitEffects();
    InitItemInfoData();
    CritterInitAllMoves();
    if (LevelIs(lbl_0011E0BC)) {
        n = 4;
        *(struct c15 *)lightning_desc = *(struct c15 *)lbl_0011E0C0;
    } else if (LevelIs(lbl_0011E0D0)) {
        n = 4;
        *(struct c13 *)lightning_desc = *(struct c13 *)lbl_0011E0D4;
    } else
        n = 0;
    lightning_num = n;
    for (i = 0; i < lightning_num; i++) {
        sprintf(tbuf_001355C0, lbl_0011E0E4, lightning_desc, i + 1);
        w = lightning_wobj[i] = FindWorldObject(tbuf_001355C0);
        if (w && w->nodeptr)
            MBTreeSetFlags(w->nodeptr, 2, 0);
        else
            WorldDebugf(lbl_0011E0EC, tbuf_001355C0);
        lightning_time[i] = Random(10.0f) + Time + 5.0;
    }
    world_update();
    AddItemInstList();
    AddLocatorInstList();
    if (lbl_00BED088 >= 0)
        InitDynGrid(10.0f, 15.0f);
    else
        InitDynGrid(3.0f, 15.0f);
    SetupDynGrid();
    CreateDynobjGrid();
    DoEnemyPickupItems();
    lbl_00BED368 = 0;
    lbl_00BED2A0.node = 0;
    GargoyleState = 0;
    if (lbl_00BD4C00 == 13)
        SumnerInit();
    if (game_mode != 0x4010 && game_mode != 0x400C) {
        AudioEndGame(0, 0, 0, 0, 0, 0, 0);
        GlobalInten = 1.0f;
    } else
        WorldFog(fog_fadein_color, 0, 255.0f, 255.0f, 32.0f, 0, 0);
    if (!(game_mode & 0x8000))
        print_world_mem_sizes = 1;
    mini_inventory_reset();
    AppendBigapePowerupsToScene();
}
