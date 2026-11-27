/* code\game\memcard.c, get_vmu_directory (0x57B60-0x57C66). */
#include <string.h>
#include "game/memcard.h"

#pragma intrinsic(memcpy, strcmp, strcpy)

/* The two "Empty" strings are separate copies, the one copied in and the one
 * compared; "_____" is reached by address too, which keeps cl from turning
 * the compare into repe cmpsb. */
extern char lbl_0011FB6C[6];
extern char lbl_0011FB74[];
extern char lbl_0011FB7C[];

/* Reads the save list, names each unused file "Empty" and each unnamed save
 * "NoName", and returns the file count, or -1 when the list cannot be read. */
int get_vmu_directory(int port, int slot)
{
    struct _saved_file_info *f;
    int i;

    if (!XBOX_LoadSaveGameList())
        return -1;
    for (i = 0; i < MC_FILES; i++) {
        f = &all_dirs[port][slot].files[i];
        if (f->level == -1 || !f->name[0])
            memcpy(f->name, lbl_0011FB6C, 6);
        else if (!strcmp(f->name, lbl_0011FB74) || !strcmp(f->name, lbl_0011FB7C))
            strcpy(f->name, "NoName");
    }
    return MC_FILES;
}
