/* code\game\gamemain.c, second part: 0x47250-0x47440 (GameDataInit to
 * init_moving_objects). */
#include "game/gamemain.h"
#include "shared/gamedefs.h"
#include "shared/enemy.h"
#include "shared/fakelib.h"

#define printf ((void (*)())AudioEndGame)

void GameDataInit(void)
{
    printf("  Worlds... MEM=%d\n", BytesFree());
    InitWorlds();
    printf("  Enemies... MEM=%d\n", BytesFree());
    InitEnemies();
    printf("  Items... MEM=%d\n", BytesFree());
    InitItems();
    printf("  Critters... MEM=%d\n", BytesFree());
    CritterInit();
}

void LockModels(int level)
{
    MBOX_LockModels(level);
    AtreeListLock(level);
}

void AllocMBMem(void)
{
    switch (game_mode) {
    case 0x400F:
    case 0x8002:
    case 0x8004:
        AtreeAlloc(0x40, 0x40);
        break;
    case 0x4012:
    case 0x8009:
        AtreeAlloc(0xE00, 0xC00);
        break;
    default:
        AtreeAlloc(-1, -1);
        break;
    }
}

void LoadTowerDone(void)
{
    LoadGauntWorldDone(1, 0);
}

void EndTower(void)
{
    tower_model = -1;
    select_model = -1;
    titlescreen_model = -1;
    BGMusicStop();
    LastFinishedWorld = -1;
    LastFinishedLevel = -1;
}

void TransitionBlitShow(int fullscreen)
{
    float z;
    int height;

    if (fullscreen) {
        height = 384;
        z = 100.0f;
    } else {
        height = 320;
        z = 64100.0f;
    }
    if (!TransitionBlit) {
        int tex = MBOX_FindTexture("TRANSITION_SCREEN", 0);

        TransitionBlit = MBNewBlit(0, tex, 0, 0, 512, height);
    }
    MBBlitSetSize(TransitionBlit, 0, height);
    MBBlitSetZ(TransitionBlit, z);
    MBBlitSetAlpha(TransitionBlit, 0);
    MBBlitSetHide(TransitionBlit, 0);
}

void TransitionBlitHide(void)
{
    if (TransitionBlit)
        MBBlitSetHide(TransitionBlit, 1);
}

void init_moving_objects(int p_flag)
{
    int i;
    struct enemy *e = enemies;

    for (i = 0; i < 25; i++, e++) {
        e->state = 0;
        e->objgrp.node = 0;
    }
}
