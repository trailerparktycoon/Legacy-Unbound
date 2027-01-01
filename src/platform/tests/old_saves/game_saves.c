/* The game's code for a save slot: the decomp's memcard.c as the game build
 * generates it, over the xapi library this is linked with. What it takes
 * from the game's data units, which a build without the player's disc
 * doesn't have, is here: the paths it names and the list it fills. */
#include "xapi_names.h"

#include "src/code/game/memcard.5.c"

#include "game_saves.h"

char lbl_0011F86C[] = "U:\\";
WCHAR lbl_0011F870[] = {'%', 'd', 0};
char lbl_0011F878[] = "U:\\0000000000%0X\\";
char lbl_0011F88C[] = "Game.xsv";
char lbl_0011F898[] = "U:\\";
WCHAR lbl_0011F89C[] = {'%', 'd', 0};
char lbl_0011F8A4[] = "U:\\0000000000%0X\\";
char lbl_0011F8B8[] = "SaveMeta.xbx";
char lbl_0011F8C8[] = "%s%s";
WCHAR lbl_0011F8D0[] = {'%', 'l', 'c', 'N', 'a', 'm', 'e', '=', '%', 'h', 's', '\r', '\n', 0};
char lbl_0011F8EC[] = "Game.xsv";
STR4 lbl_0011F8F8 = {{'X', ':', '\\', 0}};
char lbl_0011F8FC[] = "Game.xsv";
char lbl_0011F908[] = "U:\\";

unsigned int gMemCardDirectoryDirtyFlags;
int aabCardState[MC_PORTS][MC_SLOTS];
int aabCardType[MC_PORTS][MC_SLOTS];
int aabCardFree[MC_PORTS][MC_SLOTS];
struct _all_dir_info all_dirs[MC_PORTS][MC_SLOTS];

void game_list(char names[8][9])
{
    int i, k;

    init_all_dir_info();
    XBOX_LoadSaveGameList();
    for (i = 0; i < 8; i++) {
        for (k = 0; k < 8; k++)
            names[i][k] = all_dirs[0][0].files[i].name[k];
        names[i][8] = 0;
    }
}

int game_load(int slot, void *rec)
{
    unsigned char *p = (unsigned char *)rec;
    int i, r;

    /* The game's own answer for a slot with no save is 1, with nothing
     * read. */
    for (i = 0; i < SAVE_SIZE; i++)
        p[i] = 0xEE;
    r = XBOX_LoadGauntletPlayer((struct P_SAVE *)rec, slot);
    for (i = 0; i < SAVE_SIZE && p[i] == 0xEE; i++)
        ;
    return i == SAVE_SIZE ? -1 : r;
}

int game_save(int slot, const void *rec)
{
    return XBOX_SaveGauntletPlayer((struct P_SAVE *)rec, slot);
}
