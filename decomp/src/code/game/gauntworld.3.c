/* code\game\gauntworld.c, third part: 0x48E40-0x49940 (ResolveWorldData to
 * WorldNumLevels), loading a world's data and walking its levels. FindWave
 * (0x49940) stays parked in gauntworld.c. */
#include <stdio.h>
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"
#include "game/memcard.h"

/* PDB struct __unnamed, 0x2C bytes: one entry of the file's world table. */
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

/* Element types of the world's tables, only their sizes matter here. */
struct camera_data { char pad[0x6C]; };
struct map_data { char pad[0x48]; };
struct bosscam_data { char pad[0x54]; };

struct WAD;
char MBSetupWad(struct WAD *wad, void *base);
void *MBGetFromWad(struct WAD *wad, unsigned int tag, int *length);
void FatalErrorf(char *fmt, ...);
int AudioFindSound(char *name, int len, int warn);

extern struct worlddata worlddatas[14];
extern int world_data_idx;
extern struct level_data *next_level_data;
extern struct WAD world_data_wad;
extern void *world_data_array[14];
extern int world_data_num;
extern int FirstLevel;
extern char *powerup_desc;
extern int SecretWorld;
extern int game_wave;
extern unsigned __int64 AuxLevels;
extern int lbl_00BD4C00;                     /* CurWorld */
#define CurWorld lbl_00BD4C00
extern int lbl_00BD4BC0;                     /* current level */
extern int lbl_00BD4BBC;
extern int lbl_00BD4B9C;
#define lbl_00BD4D44 (Options.startwave)     /* the menu's wave */
extern int lbl_00BED088;                     /* boss type of the level */
#define lbl_00BCDC34 (GamePrefs.difficulty)  /* difficulty setting */
extern int lbl_0011DDB8;                     /* world type now loaded */
extern float lbl_0011DE40[3];                /* difficulty scales */
extern char lbl_0011DDF8[];
extern char lbl_0011DE18[];
extern char lbl_0011DE34[];
extern char lbl_0011DE6C[];
extern char lbl_0011DF6C[];
extern char lbl_0011DF80[];

/* A WAD tag is four characters, each one the first byte of a string. */
#define TAGC(a) ((char)lbl_##a[0])
#define TAG(a, b, c, d) ((((TAGC(a) << 8) | TAGC(b)) << 8 | TAGC(c)) << 8 | TAGC(d))
extern char lbl_0011DE4C[], lbl_0011DE55[], lbl_0011DE5E[], lbl_0011DE67[];
extern char lbl_0011DE8C[], lbl_0011DE95[], lbl_0011DE9E[], lbl_0011DEA7[];
extern char lbl_0011DEAC[], lbl_0011DEB5[], lbl_0011DEBE[], lbl_0011DEC7[];
extern char lbl_0011DECC[], lbl_0011DED5[], lbl_0011DEDE[], lbl_0011DEE7[];
extern char lbl_0011DEEC[], lbl_0011DEF5[], lbl_0011DEFE[], lbl_0011DF07[];
extern char lbl_0011DF0C[], lbl_0011DF15[], lbl_0011DF1E[], lbl_0011DF27[];
extern char lbl_0011DF2C[], lbl_0011DF35[], lbl_0011DF3E[], lbl_0011DF47[];
extern char lbl_0011DF4C[], lbl_0011DF55[], lbl_0011DF5E[], lbl_0011DF67[];

void LoadWorldData(int wave);

#if GDL_PTR32
#define WorldDataHost(wd) (wd)
#define WorldLevelsHost(wd)
#else
#include <stdlib.h>

/* gauntworld.h: on 64-bit builds world_data and its levels are host
 * copies. A world's copies are made once and kept with the file, as the
 * original keeps its changes to the file in place: the file's world_data
 * record, which nothing else reads there, holds a mark and the copies'
 * address in its pointer slots. A reloaded file has no mark and gets new
 * copies. */
#define WORLDDATA_MARK 0x58444C47u   /* 'GDLX' */

struct worlddatahost {
    struct world_data wd;
    struct level_data *levels;
};

static void LevelFromDisc(struct level_data *h, const char *x)
{
    gdl_xcopy(h, x, 0x60);
    h->camera = (struct camera_data *)(uintptr_t)gdl_xword(x, 0x60);
    h->audio = (struct audio_data *)(uintptr_t)gdl_xword(x, 0x64);
    h->mapdata = (struct map_data *)(uintptr_t)gdl_xword(x, 0x68);
    h->bosscam = (struct bosscam_data *)(uintptr_t)gdl_xword(x, 0x6C);
    gdl_xcopy(&h->fog, x + 0x70, LEVEL_DATA_DISC - 0x70);
}

static struct world_data *WorldDataHost(struct world_data *file)
{
    struct worlddatahost *h;
    uint32_t mark = WORLDDATA_MARK;

    if (!file)
        return 0;
    if (gdl_xword(file, 0x1C) == WORLDDATA_MARK) {
        gdl_xcopy(&h, (char *)file + 0x20, sizeof(h));
        return &h->wd;
    }
    h = calloc(1, sizeof(*h));
    gdl_xcopy(&h->wd, file, 0x1C);
    gdl_xcopy((char *)file + 0x1C, &mark, 4);
    gdl_xcopy((char *)file + 0x20, &h, sizeof(h));
    return &h->wd;
}

/* wd->levels is the file's table, just set: the host copy instead. */
static void WorldLevelsHost(struct world_data *wd)
{
    struct worlddatahost *h = (struct worlddatahost *)wd;
    int i;

    if (!h->levels && wd->levels) {
        h->levels = calloc(wd->numlevels > 0 ? wd->numlevels : 1, sizeof(struct level_data));
        for (i = 0; i < wd->numlevels; i++)
            LevelFromDisc(&h->levels[i], (char *)wd->levels + i * LEVEL_DATA_DISC);
    }
    wd->levels = h->levels;
}
#endif

void ResolveWorldData(void)
{
    char tbuf[16];
    int i;
    struct level_data *ld;
    float f;
    double d;
    struct sound_data *sn;

    if (!world_data->cameras)
        FatalErrorf(lbl_0011DDF8, tbuf);
    if (!world_data->audio)
        FatalErrorf(lbl_0011DE18, tbuf);
    FirstLevel = -1;
    for (i = 0; i < world_data->numlevels; i++) {
        ld = &world_data->levels[i];
        if (ld->camidx < 0)
            ld->camidx = 0;
        ld->camera = &world_data->cameras[ld->camidx];
        if (ld->bosscamidx < 0)
            ld->bosscam = 0;
        else
            ld->bosscam = &world_data->bosscams[ld->bosscamidx];
        if (ld->audidx < 0)
            ld->audidx = 0;
        ld->audio = &world_data->audio[ld->audidx];
        if (ld->mapidx < 0)
            ld->mapdata = 0;
        else
            ld->mapdata = &world_data->maps[ld->mapidx];
        if (ld->enabled && FirstLevel < 0)
            FirstLevel = i;
        if (ld->enabled && CurWorld != 12) {
            sprintf(tbuf, lbl_0011DE34, ld->name);
            ld->audio->namesnd = AudioFindSound(tbuf, 0, 1);
        } else {
            ld->audio->namesnd = -1;
        }
        ld->flags &= ~1;
        if (!ld->setup) {
            ld->setup = 1;
            if (ld->difficulty == 0.0)
                ld->difficulty = 1.0f;
            d = ld->difficulty;
            if (ld->ene_health == 0.0)
                ld->ene_health = d;
            if (ld->ene_speed == 0.0)
                ld->ene_speed = d;
            if (ld->ene_visrad == 0.0)
                ld->ene_visrad = d;
            if (ld->ene_attack == 0.0)
                ld->ene_attack = d;
            if (ld->ene_damage == 0.0)
                ld->ene_damage = d;
            if (ld->ene_mrate == 0.0)
                ld->ene_mrate = d;
            if (ld->ene_mspeed == 0.0)
                ld->ene_mspeed = 1.0f;
            if (ld->ene_macc == 0.0)
                ld->ene_macc = d;
            if (ld->gen_health == 0.0)
                ld->gen_health = d;
            if (ld->gen_rate == 0.0)
                ld->gen_rate = d;
            if (ld->gen_max == 0.0)
                ld->gen_max = d;
            if (ld->trap_rate == 0.0)
                ld->trap_rate = d;
            if (ld->trap_damage == 0.0)
                ld->trap_damage = d;
            f = lbl_0011DE40[lbl_00BCDC34];
            ld->difficulty *= f;
            ld->ene_speed *= f;
            ld->ene_visrad *= f;
            ld->gen_rate *= f;
            ld->gen_max *= f;
            ld->trap_damage *= f;
            ld->ene_attack = 1.0f / (f * ld->ene_attack);
            ld->ene_macc = 1.0f / (f * ld->ene_macc);
            ld->ene_mrate = 1.0f / (f * ld->ene_mrate);
            ld->trap_rate = 1.0f / (f * ld->trap_rate);
        }
    }
    for (i = 0; i < world_data->numsounds; i++) {
        sn = &world_data->sounds[i];
        sn->idx = AudioFindSound(sn->desc, 0, 1);
    }
}

void LoadWorldData(int wave)
{
    int world, level;
    unsigned int i;

    if (wave < 0)
        return;
    world = wave >> 8;
    level = wave & 0xFF;
    if (lbl_0011DDB8 != world) {
        for (i = 0; i < 14; i++) {
            if (worlddatas[i].type == world) {
                if (worlddatas[i].exists) {
                    MBSetupWad(&world_data_wad, world_data_array[i]);
                    world_data = WorldDataHost(MBGetFromWad(&world_data_wad,
                        TAG(0011DE4C, 0011DE55, 0011DE5E, 0011DE67), &world_data_num));
                    if (!world_data_num)
                        FatalErrorf(lbl_0011DE6C, i);
                    world_data->levels = MBGetFromWad(&world_data_wad,
                        TAG(0011DE8C, 0011DE95, 0011DE9E, 0011DEA7), 0);
                    world_data->enemies = MBGetFromWad(&world_data_wad,
                        TAG(0011DEAC, 0011DEB5, 0011DEBE, 0011DEC7), 0);
                    world_data->cameras = MBGetFromWad(&world_data_wad,
                        TAG(0011DECC, 0011DED5, 0011DEDE, 0011DEE7), 0);
                    world_data->audio = MBGetFromWad(&world_data_wad,
                        TAG(0011DEEC, 0011DEF5, 0011DEFE, 0011DF07), 0);
                    world_data->sounds = MBGetFromWad(&world_data_wad,
                        TAG(0011DF0C, 0011DF15, 0011DF1E, 0011DF27), 0);
                    world_data->maps = MBGetFromWad(&world_data_wad,
                        TAG(0011DF2C, 0011DF35, 0011DF3E, 0011DF47), 0);
                    world_data->bosscams = MBGetFromWad(&world_data_wad,
                        TAG(0011DF4C, 0011DF55, 0011DF5E, 0011DF67), 0);
                    WorldLevelsHost(world_data);
                    lbl_0011DDB8 = world;
                    world_data_idx = i;
                    if (worlddatas[i].nlevels < 0)
                        worlddatas[i].nlevels = world_data->numlevels;
                    ResolveWorldData();
                    powerup_desc = worlddatas[i].powerups;
                    break;
                }
                FatalErrorf(lbl_0011DF6C, worlddatas[i].name);
            }
        }
        if (i == 14)
            FatalErrorf(lbl_0011DF80, world);
    }
    if (level < 0 || level >= world_data->numlevels)
        level = 0;
    world_data->curlevel = level;
    level_data = &world_data->levels[level];
    lbl_00BD4BC0 = level;
    CurWorld = world;
    SecretWorld = world == 12;
    game_wave = wave;
    level++;
    lbl_00BED088 = level_data->bosstype;
    while (level < world_data->numlevels && !(world_data->levels[level].enabled & 1))
        level++;
    if (level < world_data->numlevels)
        next_level_data = &world_data->levels[level];
    lbl_00BD4B9C = lbl_00BD4BBC = 9;
}

int NextWorldLevel(int mask)
{
    unsigned int w = world_data_idx;
    int level;

    if (!world_data)
        return lbl_00BD4D44;
    if (mask == -1) {
        level = 99;
    } else {
        level = world_data->curlevel + 1;
        if (mask) {
            while (level < world_data->numlevels && !(world_data->levels[level].enabled & mask))
                level++;
        }
    }
    if (level >= world_data->numlevels) {
        level = 0;
        do {
            w++;
            if (w >= 14)
                w = 0;
        } while (!worlddatas[w].exists && w != world_data_idx);
    }
    return (worlddatas[w].type << 8) | (level & 0xFF);
}

int PrevWorldLevel(int mask)
{
    int w = world_data_idx;
    int level;

    if (!world_data)
        return lbl_00BD4D44;
    if (mask == -1) {
        level = -1;
    } else {
        level = world_data->curlevel - 1;
        if (mask) {
            while (level >= 0 && !(world_data->levels[level].enabled & mask))
                level--;
        }
    }
    if (level < 0) {
        level = 0;
        do {
            w--;
            if (w < 0)
                w = 13;
        } while (!worlddatas[w].exists && w != world_data_idx);
        if (worlddatas[w].nlevels >= 0)
            level = worlddatas[w].nlevels - 1;
    }
    return (worlddatas[w].type << 8) | (level & 0xFF);
}

int NextAttractWave(int wave)
{
    unsigned int i, prev;
    int type = wave >> 8;
    int level, start, w;

    for (i = 0; i < 14; i++)
        if (worlddatas[i].type == type)
            break;
    if (i == 14)
        i = 0;
    for (;;) {
        prev = i;
        do {
            i++;
            if (i >= 14)
                i = 0;
        } while (!worlddatas[i].exists && i != prev);
        type = worlddatas[i].type;
        level = worlddatas[i].attlevel;
        if (level >= worlddatas[i].nlevels)
            level = 0;
        LoadWorldData((type << 8) | (level & 0xFF));
        if (!(AuxLevels & 0x10)) {
            start = level;
            if (!(world_data->levels[level].enabled & 2)) {
                do {
                    level++;
                    if (level >= worlddatas[i].nlevels)
                        level = 0;
                    if (level == start)
                        break;
                } while (!(world_data->levels[level].enabled & 2));
            }
            if (!(world_data->levels[level].enabled & 2))
                continue;
        }
        break;
    }
    w = (type << 8) | (level & 0xFF);
    LoadWorldData(w);
    level++;
    if (level >= worlddatas[i].nlevels)
        level = 0;
    worlddatas[i].attlevel = level;
    return w;
}

int WorldNumLevels(int type)
{
    unsigned int i;

    for (i = 0; i < 14; i++)
        if (worlddatas[i].type == type)
            break;
    return worlddatas[i].nlevels;
}
