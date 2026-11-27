/* code\game\memcard.c, fourth part: 0x57C70-0x57CF0 (vmu_directory_exists,
 * add_vmu_file). */
#include "game/memcard.h"

int vmu_directory_exists(void)
{
    int ret = 0;

    if (aabCardState[0][0] == 3 && aabCardType[0][0] == 1 && saveExists(ret, ret, -1))
        ret = 1;
    return ret;
}

int add_vmu_file(int port, int slot, int file, char *desc, int level, int type)
{
    strncpy(all_dirs[port][slot].files[file].name, desc, 8);
    all_dirs[port][slot].files[file].level = level;
    all_dirs[port][slot].files[file].type = type;
    return 1;
}
