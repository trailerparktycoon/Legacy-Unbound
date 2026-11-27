/* code\game\gauntworld.c, fifth part, second unit: 0x4A650-0x4A930
 * (WorldObjectExplode to LoadValidWave). */
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"
#include "shared/world.h"
#include "game/anim.h"

struct worlddata {
    int type;                                /* 0x00 enum WAVETYPE */
    char name[11];                           /* 0x04 */
    char letter;                             /* 0x0F */
    int exists;                              /* 0x10 */
    int nlevels;                             /* 0x14 */
    int difficulty;                          /* 0x18 */
    char powerups[12];                       /* 0x1C */
    int attlevel;                            /* 0x28 */
}; /* 0x2C */

int WorldExplosion(float *pos);
void LoadWorldData(int wave);
int NextWorldLevel(int enabledonly);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void DoTexMods(struct atreelist *list);
void DoWorldAnimSub(struct worldanim *wanim, struct animdata *animdata,
                    unsigned char *blocks);
void FatalErrorC(char *msg, int color);

extern float *CompressAng;
extern float *CompressPos;
extern float *CompressUnit;
extern struct worlddata worlddatas[14];
extern int lbl_00134220;
extern int lbl_0011DDB8;                     /* world type now loaded */
extern char lbl_0011DF98[];

void WorldObjectExplode(struct worldobj *wobj, float *colp)
{
    WorldExplosion(colp);
    while (wobj) {
        MBTreeSetFlags(wobj->nodeptr, 2, 0);
        wobj->flags |= 0x10000000;
        wobj = wobj->parent;
    }
}

void DoWorldAnimation(void)
{
    int i;
    struct anim *blocks;

    if (WorldInfo.atreelist)
        DoTexMods(WorldInfo.atreelist);
    if (NumInGamePlayers <= 0 && !(game_mode & 0x8000))
        return;
    if (lbl_00134220 > 10 && lbl_00134220 < 100000)
        return;
    if (WorldInfo.nworldanims && WorldInfo.animheader) {
        blocks = ANIMHDR_BLOCKS(WorldInfo.animheader);
        CompressAng = ANIMHDR_COMPRESSANG(WorldInfo.animheader);
        CompressPos = ANIMHDR_COMPRESSPOS(WorldInfo.animheader);
        CompressUnit = ANIMHDR_COMPRESSUNIT(WorldInfo.animheader);
        for (i = 0; i < WorldInfo.nworldanims; i++)
            if (WorldInfo.worldanims[i].seqinfo)
                DoWorldAnimSub(&WorldInfo.worldanims[i], &WorldInfo.animdata[i],
                               (unsigned char *)blocks);
    }
}

struct worldanim *FindWobjWanim(struct worldobj *wobj)
{
    int idx = wobj - WorldInfo.wobjs;
    int i;
    struct worldanim *wanim;

    for (i = 0; i < WorldInfo.nworldanims; i++) {
        wanim = &WorldInfo.worldanims[i];
        if (wanim->wobjidx == idx)
            return wanim;
    }
    return 0;
}

/* Loads wave (world << 8 | level), falling back to the first world that
 * exists and level 0, and steps on to the next level until one is enabled
 * in enabledonly's mask. Returns the wave loaded. */
int LoadValidWave(int wave, int enabledonly)
{
    int world;
    int level;
    int i;

    for (;;) {
        world = wave >> 8;
        level = wave & 0xFF;
        if (lbl_0011DDB8 != world) {
            for (i = 0; i < sizeof(worlddatas) / sizeof(worlddatas[0]); i++)
                if (worlddatas[i].type == world && worlddatas[i].exists)
                    break;
            if (i == 14) {
                for (i = 0; i < sizeof(worlddatas) / sizeof(worlddatas[0]); i++)
                    if (worlddatas[i].exists) {
                        world = worlddatas[i].type;
                        break;
                    }
                if (i == 14)
                    FatalErrorC(lbl_0011DF98, 0x800000);
            }
        } else if (world_data == 0 || level >= world_data->numlevels) {
            level = 0;
        }
        LoadWorldData((level & 0xFF) | (world << 8));
        if (enabledonly == 0 || (enabledonly & level_data->enabled))
            break;
        wave = NextWorldLevel(enabledonly);
    }
    return (level & 0xFF) | (world << 8);
}
