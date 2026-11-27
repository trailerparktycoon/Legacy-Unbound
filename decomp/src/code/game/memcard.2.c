/* code\game\memcard.c, second part: 0x574D0-0x57550 (init_all_dir_info,
 * saveMount). The static init_files is inlined here; its out-of-line copy
 * (0x57490, register argument) stays with MemCardCreateGaunt. */
#include <string.h>
#include "game/memcard.h"

#pragma intrinsic(strcpy)

static void init_files(struct _saved_file_info *files)
{
    int i;

    for (i = 0; i < MC_FILES; i++) {
        files[i].level = -1;
        files[i].type = -1;
        strcpy(files[i].name, "Empty");
    }
}

void init_all_dir_info(void)
{
    int port, slot;

    for (port = 0; port < MC_PORTS; port++)
        for (slot = 0; slot < MC_SLOTS; slot++) {
            init_files(all_dirs[port][slot].files);
            all_dirs[port][slot].last_file = 0;
        }
}

int saveMount(int portnum, int slotnum, int formatok)
{
    if (aabCardState[0][0] != -1 || aabCardType[0][0] != -1) {
        gMemCardDirectoryDirtyFlags = -1;
        if (XBOX_LoadSaveGameList())
            return 1;
    }
    return 0;
}
