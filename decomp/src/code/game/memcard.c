/* code\game\memcard.c, first part: 0x57260-0x57280
 * (set_directory_refresh_flags). */
#include "game/memcard.h"

void set_directory_refresh_flags(unsigned int dirty_flag)
{
    gMemCardDirectoryDirtyFlags |= dirty_flag;
}

/* Draft of 0x57280-0x57B20 (updateCardState to saveExists), one unit
 * because updateCardState and getSaveFileName take register arguments.
 * Every function matches except backpollCheck, where cl sinks the
 * push edi into the sceMcSync-done branch and the original saves it at
 * entry (docs/matching.md, Parked). With it, this replaces the first three
 * memcard units. Needs fakelib.h, <string.h> and #pragma intrinsic(strcpy). */
#if 0
#define printf ((void (*)())AudioEndGame)

/* File statics, still external while check_prefs_loaded and the rest of
 * the file are asm. */
extern unsigned char bBackPollPending;
extern int iBackPollCountdown;
extern int iBackPollPort;
extern int iBackPollSlot;
extern void (*pfnIdle)(void);

/* saveExists' own copies of the load messages (not pooled). */
extern char lbl_0011FB04[]; /* "Unable to start load sceMcGetDir" */
extern char lbl_0011FB28[]; /* "Unable to start load sceMcOpen" */
extern char lbl_0011FB48[]; /* "Unable to start load sceMcClose" */
/* backpollCheck's static locals type and format. */
extern int backpollCheck_type;
extern int backpollCheck_format;

/* sceMcSync until the command finishes, idling meanwhile. */
#define MC_WAIT(cmd, result)                      \
    while (!sceMcSync(1, &(cmd), &(result))) {    \
        if (pfnIdle)                              \
            pfnIdle();                            \
    }

static void updateCardState(int port, int slot, int result, int type, int format)
{
    if (result == -1 || result == -2) {
        aabCardState[port][slot] = format ? 3 : 4;
        aabCardFree[port][slot] = -1;
        aabCardType[port][slot] = type;
    } else if (result == -19) {
        aabCardFree[port][slot] = -1;
        aabCardState[port][slot] = 4;
        aabCardType[port][slot] = 1;
    } else {
        aabCardFree[port][slot] = -1;
        aabCardState[port][slot] = -1;
        aabCardType[port][slot] = -1;
    }
}


#define type backpollCheck_type
#define format backpollCheck_format
static void backpollCheck(void)
{
    int result;
    int cmd;
    int ret;

    if (bBackPollPending) {
        ret = sceMcSync(1, &cmd, &result);
        if (ret) {
            if (result)
                updateCardState(iBackPollPort, iBackPollSlot, result, type, format);
            bBackPollPending = 0;
        }
    } else {
        if (++iBackPollSlot >= MC_SLOTS) {
            iBackPollSlot = 0;
            if (++iBackPollPort >= MC_PORTS)
                iBackPollPort = 0;
        }
        if (iBackPollSlot && mtap_card_status[iBackPollPort] != 2) {
            aabCardState[iBackPollPort][iBackPollSlot] = -1;
            aabCardType[iBackPollPort][iBackPollSlot] = -1;
            aabCardFree[iBackPollPort][iBackPollSlot] = -1;
            bBackPollPending = 0;
        } else {
            ret = sceMcGetInfo(iBackPollPort, iBackPollSlot, &type, 0, &format);
            if (ret < 0)
                printf("Unable to start backpoll sceMcGetInfo");
            else if (ret == 0) {
                bBackPollPending = 1;
                iBackPollCountdown = 60;
            } else
                iBackPollSlot--;
        }
    }
}

#undef type
#undef format

#pragma auto_inline(off)
static void backpollWait(void)
{
    while (bBackPollPending) {
        backpollCheck();
        if (pfnIdle)
            pfnIdle();
    }
}
#pragma auto_inline(on)


static unsigned char translatePortAndSlot(int *pport, int *pslot)
{
    if (*pport >= 0 && *pport <= 1)
        return 1;
    return 0;
}

static void getSaveFileName(char *pfn, int filenum)
{
    if (filenum == -2)
        strcpy(pfn, "/BASLUS-20047GDL/BASLUS-20047GameOpts");
    else if (filenum == -1)
        strcpy(pfn, "/BASLUS-20047GDL/BASLUS-20047DirInfo");
    else
        sprintf(pfn, "/BASLUS-20047GDL/BASLUS-20047save%04d", filenum + 1);
}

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

unsigned char MemCardCreateGaunt(int portnum, int slotnum)
{
    HANDLE h;
    DWORD written;

    init_files(all_dirs[portnum][slotnum].files);
    if (!saveMount(portnum, slotnum, 1))
        return 0;
    h = CreateFileA("T:\\GameOptions.opt", 0xC0000000, 3, 0, 4, 0x10000080, 0);
    if (h != INVALID_HANDLE_VALUE) {
        WriteFile(h, &GamePrefs, sizeof(GamePrefs), &written, 0);
        CloseHandle(h);
    }
    return 1;
}

void InitMemCard(void)
{
    init_all_dir_info();
}

int saveGetFreeBytes(int portnum, int slotnum)
{
    int result;
    int freeblk;
    int format;
    int type;
    int cmd;

    if (aabCardFree[portnum][slotnum] >= 0)
        return aabCardFree[portnum][slotnum];
    if (portnum < 0 || portnum > 1)
        return -1;
    backpollWait();
    if (sceMcGetInfo(portnum, slotnum, &type, &freeblk, &format))
        printf("Unable to start freechk sceMcGetInfo");
    MC_WAIT(cmd, result);
    if (result)
        updateCardState(portnum, slotnum, result, type, format);
    if (aabCardState[portnum][slotnum] == 3 && aabCardType[portnum][slotnum] == 1)
        return aabCardFree[portnum][slotnum] = freeblk << 10;
    return -1;
}

int saveLoad(int portnum, int slotnum, int filenum, char *pbuf, int *psizebytes)
{
    int result;
    int cmd;
    char fn[0x40];
    struct sceMcTblGetDir tbl;
    int fd;
    unsigned int size;
    unsigned char ok;

    result = saveMount(portnum, slotnum, 0);
    if (result <= 0)
        return 0;
    if (!translatePortAndSlot(&portnum, &slotnum))
        return 0;
    getSaveFileName(fn, filenum);
    if (sceMcGetDir(portnum, slotnum, fn, 0, 1, &tbl))
        printf("Unable to start load sceMcGetDir");
    MC_WAIT(cmd, result);
    if (result != 1)
        return 0;
    if (tbl.FileSizeByte == 0)
        return 0;
    if (sceMcOpen(portnum, slotnum, fn, 1))
        printf("Unable to start load sceMcOpen");
    MC_WAIT(cmd, result);
    if (result < 0)
        return 0;
    fd = result;
    size = *psizebytes;
    if (size > tbl.FileSizeByte)
        size = tbl.FileSizeByte;
    if (sceMcRead(fd, pbuf, size))
        printf("Unable to start load sceMcRead");
    MC_WAIT(cmd, result);
    if (result < 0) {
        ok = 0;
        *psizebytes = 0;
    } else {
        ok = 1;
        *psizebytes = result;
    }
    if (sceMcClose(fd))
        printf("Unable to start load sceMcClose");
    MC_WAIT(cmd, result);
    return ok != 0;
}

int saveExists(int portnum, int slotnum, int filenum)
{
    int result;
    int cmd;
    char fn[0x40];
    struct sceMcTblGetDir tbl;

    result = saveMount(portnum, slotnum, 0);
    if (result <= 0)
        return 0;
    if (!translatePortAndSlot(&portnum, &slotnum))
        return 0;
    getSaveFileName(fn, filenum);
    if (sceMcGetDir(portnum, slotnum, fn, 0, 1, &tbl))
        printf(lbl_0011FB04);
    MC_WAIT(cmd, result);
    if (result != 1)
        return 0;
    if (sceMcOpen(portnum, slotnum, fn, 1))
        printf(lbl_0011FB28);
    MC_WAIT(cmd, result);
    if (result < 0)
        return 0;
    if (sceMcClose(result))
        printf(lbl_0011FB48);
    MC_WAIT(cmd, result);
    return 1;
}
#endif
