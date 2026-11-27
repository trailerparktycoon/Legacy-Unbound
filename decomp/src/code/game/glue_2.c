/* code\game\glue.c, second part: 0x4B810-0x4B870 (AllocModel). */
#include "game/glue.h"

/* The "anim" literals, one per use, in glue.obj's .data. */
extern char str_0011E2D8[];
extern char str_0011E2E0[];

int AllocModel(char *dir, struct atreelist **atreelist)
{
    int model = MBOX_AllocModel(dir);

    if (atreelist) {
        if (FileExists(dir, str_0011E2D8))
            *atreelist = AllocMem(FileSize(dir, str_0011E2E0));
        else
            *atreelist = 0;
    }
    return model;
}
