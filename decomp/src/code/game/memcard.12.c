/* code\game\memcard.c, vmu_exists (0x57B20-0x57B52). VMU_blocks_for_a_save,
 * load_player_from_vmu and load_vmu_directory have no code of their own:
 * the PDB places them in the padding after vmu_exists.
 *
 * Non-matching (nonmatching.txt): the original re-tests type != 1 on the
 * last path, where it is known true; our compiler folds it to -1. */
#include "game/memcard.h"

int vmu_exists(void)
{
    int state = aabCardState[0][0];
    int type;
    int result = 0;

    if (state != -1) {
        type = aabCardType[0][0];
        if (type == 1)
            return state == 3 ? 1 : -1;
        result = (type != 1) - 2;
    }
    return result;
}
