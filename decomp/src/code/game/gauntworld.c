/* code\game\gauntworld.c, first part: 0x499A0-0x49A70 (LevelEnemyDesc to
 * InLevel), the level lookups. */
#include "shared/gauntworld.h"

int toupper(int c);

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

extern struct worlddata worlddatas[14];
extern int world_data_idx;

/* FindWave (0x49940) is the non-matching unit gauntworld.1b.c, which builds it
 * from here: cl merges its two `return -1` tails, which the original keeps
 * apart (docs/matching.md). */
#ifdef GAUNTWORLD_FINDWAVE
static __inline int FindWorldType(char c)
{
    unsigned int i;

    for (i = 0; i < sizeof(worlddatas) / sizeof(worlddatas[0]); i++)
        if (worlddatas[i].letter == c)
            return worlddatas[i].type;
    return -1;
}

int FindWave(char *desc)
{
    int type = FindWorldType((char)toupper(desc[0]));

    if (type < 0)
        return -1;
    return (type << 8) | (((unsigned char)desc[1] - '1') & 0xFF);
}
#endif
char *LevelEnemyDesc(int etype)
{
    int i;

    for (i = 0; i < 8; i++)
        if (EnemyType[i] == etype && EnemyData[i] && EnemyData[i]->desc[0])
            return EnemyData[i]->desc;
    return world_data->wavename;
}

char *WorldItemDesc(void)
{
    return world_data->wavename;
}

char *LevelItemDesc(void)
{
    return level_data->name;
}

char LevelLetter(int testok)
{
    char c;

    if (world_data_idx < 0)
        return 'A';
    c = worlddatas[world_data_idx].letter;
    if (c == 'T' && !testok)
        c = 'G';
    return c;
}

int InLevel(char *desc)
{
    if (level_data->name[0] == desc[0]
        && (!level_data->name[1] || level_data->name[1] == desc[1])
        && (!level_data->name[2] || level_data->name[2] == desc[2])
        && (!level_data->name[3] || level_data->name[3] == desc[3]))
        return 1;
    return 0;
}
