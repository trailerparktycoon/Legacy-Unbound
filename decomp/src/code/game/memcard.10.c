/* code\game\memcard.c, check_prefs_loaded and InitPreferences (0x57CF0-0x57DB0). */
#include "game/memcard.h"

/* Xbox calls only this unit makes. */
int __stdcall ReadFile(HANDLE h, void *buf, DWORD len, DWORD *read,
                       void *overlapped);
unsigned long __stdcall XGetAudioFlags(void);
int check_prefs_loaded(int port, int slot);
void InitPreferences(void);

/* check_prefs_loaded's once-only flag and its own copy of the options path. */
extern int lbl_00136294;
extern char lbl_0011F858[]; /* "T:\GameOptions.opt" */

int check_prefs_loaded(int port, int slot)
{
    DWORD read;
    int size;
    HANDLE h;

    if (!lbl_00136294) {
        size = sizeof(GamePrefs);
        lbl_00136294 = 1;
        h = CreateFileA(lbl_0011F858, 0xC0000000, 3, 0, 3, 0x10000080, 0);
        if (h != INVALID_HANDLE_VALUE) {
            ReadFile(h, &GamePrefs, sizeof(GamePrefs), &read, 0);
            CloseHandle(h);
        }
        saveLoad(port, slot, -2, (char *)&GamePrefs, &size);
        GamePrefs.mono_stereo = ~XGetAudioFlags() & 1;
    }
    return 0;
}

void InitPreferences(void)
{
    if (aabCardState[0][0] != -1 || aabCardType[0][0] != -1) {
        gMemCardDirectoryDirtyFlags = -1;
        if (XBOX_LoadSaveGameList())
            check_prefs_loaded(0, 0);
    }
}
