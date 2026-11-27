/* code\game\gauntworld.c, second part: 0x49D30-0x49F30 (PrintWorldMemSizes,
 * InitFog, FogFadeIn). */
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"
#include <string.h>

/* PrintWorldMemSizes, InitFog and FogFadeIn are file statics the asm still
 * calls; symbols_manual.txt gives them C names. */
extern int lbl_00BD4BE0[8];            /* sounds.c keeps the address name */
#define EnemySubType lbl_00BD4BE0
extern int EnemyGenType[8];
extern int other_mem_size;
extern int item_mem_size;
extern int weap_mem_size;
extern int enemy_mem_size[8];
extern int print_world_mem_sizes;
extern int world_mem_size;
extern int node_mem_size;
extern int worldobj_mem_size;
extern int worldanim_mem_size;
extern int lbl_00B891A0;               /* memory in use, in bytes */
extern int DoDebug;
extern int did_fog_init;
extern char *enemy_names[];
extern char lbl_0011DFB8[];
extern char lbl_0011DFDC[];
extern char lbl_0011DFF0[];
extern char lbl_0011E004[];
extern char lbl_0011E018[];
extern char lbl_0011E02C[];
extern char lbl_0011E040[];
extern char lbl_0011E054[];
extern char lbl_0011E068[];
extern char lbl_0011E07C[];
extern char lbl_0011E088[];
extern char lbl_0011E0A4[];

void InitEnemyAudio(void);
void SetEnemyAudio(int idx, char *name);
void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)
/* The PS2 fog call, an empty stub here. */
#define SetFog ((void (*)(unsigned int, int, float, float, float, float, float))AudioEndGame)

/* GetEnemySubtype is gauntworld.4.c; GetEnemyTypes is gauntworld.4c.c. */

void PrintWorldMemSizes(void)
{
    int i, sum;

    if (!print_world_mem_sizes)
        return;
    if (!DoDebug)
        print_world_mem_sizes = 0;
    printf(lbl_0011DFDC, other_mem_size);
    printf(lbl_0011DFF0, world_mem_size);
    printf(lbl_0011E004, node_mem_size);
    printf(lbl_0011E018, worldobj_mem_size);
    printf(lbl_0011E02C, worldanim_mem_size);
    printf(lbl_0011E040, item_mem_size);
    printf(lbl_0011E054, weap_mem_size);
    sum = 0;
    for (i = 0; i < 8; i++)
        sum += enemy_mem_size[i];
    printf(lbl_0011E068, sum);
    for (i = 0; i < 8; i++)
        if (EnemyType[i] >= 0 && enemy_mem_size[i] >= 0)
            printf(lbl_0011E07C, enemy_names[EnemyType[i]], enemy_mem_size[i]);
    printf(lbl_0011E088);
    printf(lbl_0011E0A4, lbl_00B891A0);
    print_world_mem_sizes = 0;
}

void InitFog(void)
{
    unsigned int color = 0;

    if (level_data->fog.max > 0)
        color = (level_data->fog.color[0] << 16) | (level_data->fog.color[1] << 8)
            | level_data->fog.color[2];
    SetFog(color, level_data->fog.type, level_data->fog.min, level_data->fog.max,
           level_data->fog.nearw * 0.1, level_data->fog.farw * 0.1,
           level_data->fog.density * 0.01);
    did_fog_init = 1;
}

void FogFadeIn(float val, unsigned int color)
{
    float fogval = (1.0 - val) * 255.0;

    SetFog(color, 0, fogval, fogval, 32.0f, 0, 0);
}