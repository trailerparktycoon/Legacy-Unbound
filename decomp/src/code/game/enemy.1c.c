/* code\game\enemy.c, continued: 0x3C050-0x3C170 (EnemyDesc). n is
 * copied to level so cl takes type in edx and n in eax, as the original
 * does. A static; statics.txt exports it for the asm callers. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include <string.h>
#include "game/enemy.h"

int sprintf(char *buf, const char *fmt, ...);
int toupper(int c);
extern char mbdesc[0x20];
extern char lbl_0011D4B4[];
extern char lbl_0011D4BC[];
extern char lbl_0011D4C4[];
extern char lbl_0011D4CC[];
char *EnemyTypeDesc(int type);

GDL_STATIC char *EnemyDesc(int type, int n, int upper)
{
    unsigned int i;
    char *desc;
    int level = n;

    if (level == 0)
        level = 1;
    if (level >= 4 && level <= 7) {
        sprintf(mbdesc, lbl_0011D4C4, EnemyTypeDesc(type), lbl_0011D4B4[level]);
    } else {
        for (i = 0; i < sizeof(enemy_table) / sizeof(enemy_table[0]); i++) {
            if (enemy_table[i].type == type) {
                desc = enemy_table[i].desc;
                goto found;
            }
        }
        desc = 0;
    found:
        sprintf(mbdesc, lbl_0011D4BC, desc, level);
    }
    if (upper)
        strcat(mbdesc, lbl_0011D4CC);
    for (i = 0; i < strlen(mbdesc); i++)
        mbdesc[i] = toupper(mbdesc[i]);
    return mbdesc;
}

/* Stand-in caller, so cl keeps the static; objfix drops it. */
#ifdef _MSC_VER
int do_ai(int ii)
{
    return (int)EnemyDesc(ii, ii >> 1, ii & 1);
}
#endif
