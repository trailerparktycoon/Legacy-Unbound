/* code\game\gauntworld.c, sixth part, second unit: 0x4B040-0x4B150
 * (GauntInitWorldData). _world_update (0x4A930) and GauntLoadWorld (0x4AFC0)
 * stay parked. */
#include <stdio.h>
#include "shared/world.h"
#include "shared/gamedefs.h"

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

void LoadWorldData(int wave);
int LoadGauntWorldStart(int level);
int LoadGauntWorldDone(int a, int b);
void DefunctThreads(unsigned int Flags);
int FileExists(char *dir, char *name);
int FileSize(const char *dir, const char *name);
void *AllocMem(int amount);
int MLMReadFile(const char *dir, const char *name, int maxsize, unsigned int *dest);
int LoadValidWave(int wave, int a);
void AudioEndGame();

extern struct worlddata worlddatas[14];
extern void *world_data_array[14];
extern int world_data_idx;
extern int first_wave;
extern int TowerWave;
extern int FirstLevel;
extern struct world_data *world_data;
extern struct level_data *level_data;
extern int lbl_00BD4C00;                     /* CurWorld */
extern int lbl_00BD4BC0;                     /* current level */
#define lbl_00BD4D44 (Options.startwave)     /* the menu's wave */
extern int lbl_0011DDB8;                     /* world type now loaded */
extern char tbuf_001355C0[];
extern char lbl_0011DDC0[], lbl_0011DDC8[], lbl_0011DDD0[], lbl_0011DDD8[], lbl_0011DDE0[];

void GauntInitWorldData(void)
{
    unsigned int i;
    int size;

    for (i = 0; i < 14; i++) {
        sprintf(tbuf_001355C0, lbl_0011DDC0, worlddatas[i].name);
        if (FileExists(lbl_0011DDC8, tbuf_001355C0)) {
            size = FileSize(lbl_0011DDD0, tbuf_001355C0);
            worlddatas[i].exists = 1;
            if (first_wave < 0)
                first_wave = worlddatas[i].type << 8;
            if (!world_data_array[i])
                world_data_array[i] = AllocMem(size);
            MLMReadFile(lbl_0011DDD8, tbuf_001355C0, size, world_data_array[i]);
        } else {
            AudioEndGame(lbl_0011DDE0, tbuf_001355C0);
            world_data_array[i] = 0;
        }
    }
    FirstLevel = lbl_00BD4BC0 = lbl_00BD4C00 = world_data_idx = lbl_0011DDB8 = -1;
    world_data = 0;
    level_data = 0;
    lbl_00BD4D44 = LoadValidWave(lbl_00BD4D44, 1);
    TowerWave = 0xD00;
}
