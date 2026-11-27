/* code\game\memcard.c, the Xbox save games: 0x56C30-0x57260
 * (XBOX_LoadGauntletPlayer, XBOX_SaveGauntletPlayer, XBOX_LoadSaveGameList,
 * XBOX_VerifySavePossible). Each save is the directory
 * U:\0000000000<slot + '0' in hex>\ holding Game.xsv (signature, then the
 * P_SAVE) and SaveMeta.xbx. */
#include "game/memcard.h"
#include "shared/player.h"

typedef unsigned short WCHAR;

/* Xbox SDK types, laid out as shell3D.pdb gives them. */
typedef struct _FILETIME {
    DWORD dwLowDateTime;
    DWORD dwHighDateTime;
} FILETIME;

typedef struct _WIN32_FIND_DATAA {
    DWORD dwFileAttributes;                  /* 0x00 */
    FILETIME ftCreationTime;                 /* 0x04 */
    FILETIME ftLastAccessTime;               /* 0x0C */
    FILETIME ftLastWriteTime;                /* 0x14 */
    DWORD nFileSizeHigh;                     /* 0x1C */
    DWORD nFileSizeLow;                      /* 0x20 */
    DWORD dwReserved0;                       /* 0x24 */
    DWORD dwReserved1;                       /* 0x28 */
    char cFileName[260];                     /* 0x2C */
    char cAlternateFileName[14];             /* 0x130 */
} WIN32_FIND_DATAA; /* 0x140 */

typedef struct _XGAME_FIND_DATA {
    WIN32_FIND_DATAA wfd;                    /* 0x000 */
    char szSaveGameDirectory[260];           /* 0x140 */
    WCHAR szSaveGameName[128];               /* 0x244 */
} XGAME_FIND_DATA; /* 0x344 */
typedef char WIN32_FIND_DATAA_size_check[sizeof(WIN32_FIND_DATAA) == 0x140 ? 1 : -1];
typedef char XGAME_FIND_DATA_size_check[sizeof(XGAME_FIND_DATA) == 0x344 ? 1 : -1];

typedef struct _XCALCSIG_SIGNATURE {
    unsigned char Signature[20];
} XCALCSIG_SIGNATURE;

typedef union _ULARGE_INTEGER {
    struct {
        DWORD LowPart;
        DWORD HighPart;
    } u;
    unsigned __int64 QuadPart;
} ULARGE_INTEGER;
typedef char ULARGE_INTEGER_size_check[sizeof(ULARGE_INTEGER) == 8 ? 1 : -1];

char *__stdcall lstrcpyA(char *dst, const char *src);
char *__stdcall lstrcatA(char *dst, const char *src);
int __stdcall lstrlenW(const WCHAR *s);
int wsprintfW(WCHAR *buf, const WCHAR *fmt, ...);
int __stdcall ReadFile(HANDLE h, void *buf, DWORD len, DWORD *read, void *overlapped);
HANDLE __stdcall XFindFirstSaveGame(const char *root, XGAME_FIND_DATA *data);
int __stdcall XFindNextSaveGame(HANDLE h, XGAME_FIND_DATA *data);
int __stdcall XFindClose(HANDLE h);
DWORD __stdcall XCreateSaveGame(const char *root, const WCHAR *name, DWORD disposition,
                                DWORD flags, char *path, unsigned int size);
DWORD __stdcall XDeleteSaveGame(const char *root, const WCHAR *name);
HANDLE __stdcall XCalculateSignatureBegin(DWORD flags);
DWORD __stdcall XCalculateSignatureUpdate(HANDLE h, const void *data, DWORD size);
DWORD __stdcall XCalculateSignatureEnd(HANDLE h, XCALCSIG_SIGNATURE *sig);
int __stdcall GetDiskFreeSpaceExA(const char *dir, ULARGE_INTEGER *avail,
                                  ULARGE_INTEGER *total, ULARGE_INTEGER *free);
int strcmp(const char *a, const char *b);
int memcmp(const void *a, const void *b, unsigned int n);
unsigned int strlen(const char *s);
char *strcpy(char *dst, const char *src);
#pragma intrinsic(strcmp, memcmp, strlen, strcpy)

int XBOX_LoadGauntletPlayer(struct P_SAVE *saveInfo, int saveSlotNum);

/* Each function's own copies of the strings (not pooled). */
extern char lbl_0011F86C[];             /* "U:\\" */
extern WCHAR lbl_0011F870[];            /* L"%d" */
extern char lbl_0011F878[];             /* "U:\\0000000000%0X\\" */
extern char lbl_0011F88C[];             /* "Game.xsv" */
extern char lbl_0011F898[];             /* "U:\\" */
extern WCHAR lbl_0011F89C[];            /* L"%d" */
extern char lbl_0011F8A4[];             /* "U:\\0000000000%0X\\" */
extern char lbl_0011F8B8[];             /* "SaveMeta.xbx" */
extern char lbl_0011F8C8[];             /* "%s%s" */
extern WCHAR lbl_0011F8D0[];            /* the metadata line */
extern char lbl_0011F8EC[];             /* "Game.xsv" */
typedef struct { char s[4]; } STR4;
extern STR4 lbl_0011F8F8;              /* "X:\\", szDrive's initialiser */
extern char lbl_0011F8FC[];             /* "Game.xsv" */
extern char lbl_0011F908[];             /* "U:\\" */

#define SAVE_SIZE 0x2A74

int XBOX_LoadGauntletPlayer(struct P_SAVE *saveInfo, int saveSlotNum)
{
    WCHAR wszGameDirName[260];
    char szGamePath[260];
    char szDesiredDirName[260];
    XCALCSIG_SIGNATURE fileSig;
    XGAME_FIND_DATA xgfd;
    XCALCSIG_SIGNATURE rtnsig;
    int rtnval;
    char szPath[260];
    DWORD nbRead;
    HANDLE hFind, hFile, hSig;

    rtnval = 1;
    lstrcpyA(szPath, lbl_0011F86C);
    wsprintfW(wszGameDirName, lbl_0011F870, saveSlotNum);
    sprintf(szDesiredDirName, lbl_0011F878, (char)(saveSlotNum + '0'));
    hFind = XFindFirstSaveGame(szPath, &xgfd);
    if (hFind != INVALID_HANDLE_VALUE) {
    do {
        if (!strcmp(xgfd.szSaveGameDirectory, szDesiredDirName)) {
            lstrcpyA(szGamePath, szDesiredDirName);
            lstrcatA(szGamePath, lbl_0011F88C);
            hFile = CreateFileA(szGamePath, 0xC0000000, 3, 0, 3, 0x10000080, 0);
            if (hFile != INVALID_HANDLE_VALUE) {
                rtnval = 0;
                if (ReadFile(hFile, &fileSig, sizeof(fileSig), &nbRead, 0)
                    && ReadFile(hFile, saveInfo, SAVE_SIZE, &nbRead, 0)) {
                    hSig = XCalculateSignatureBegin(0);
                    if (hSig != INVALID_HANDLE_VALUE
                        && !XCalculateSignatureUpdate(hSig, saveInfo, SAVE_SIZE)
                        && !XCalculateSignatureEnd(hSig, &rtnsig)
                        && !memcmp(&rtnsig, &fileSig, sizeof(rtnsig)))
                        rtnval = 1;
                }
            }
            CloseHandle(hFile);
            XFindClose(hFind);
            return rtnval;
        }
    } while (XFindNextSaveGame(hFind, &xgfd));
    XFindClose(hFind);
    return rtnval;
    }
    return 0;
}

unsigned char XBOX_SaveGauntletPlayer(struct P_SAVE *saveInfo, int saveSlotNum)
{
    WCHAR wszGameDirName[260];
    char targetPathName[260];
    XCALCSIG_SIGNATURE rtnSig;
    char metaPathName[260];
    WCHAR metaDataString[128];
    char szPath[260];
    DWORD bytesWritten;
    HANDLE hSig, h;
    unsigned char ok;
    int i;

    lstrcpyA(szPath, lbl_0011F898);
    {
        char plName[9];

        for (i = 0; i < 8; i++) {
            plName[i] = saveInfo->name[i];
            if (plName[i] == ' ')
                plName[i] = 0;
        }
    }
    wsprintfW(wszGameDirName, lbl_0011F89C, saveSlotNum);
    XDeleteSaveGame(szPath, wszGameDirName);
    XCreateSaveGame(szPath, wszGameDirName, 1, 0, szPath, 260);
    sprintf(szPath, lbl_0011F8A4, (char)(saveSlotNum + '0'));
    sprintf(metaPathName, lbl_0011F8C8, szPath, lbl_0011F8B8);
    {
    char nmstr[16];

    for (i = 0; i < 8; i++) {
        nmstr[i] = saveInfo->name[i];
        if (nmstr[i] == ' ' && !nmstr[i])
            break;
    }
    nmstr[i] = 0;
    wsprintfW(metaDataString, lbl_0011F8D0, 0xFEFF, nmstr);
    }
    hSig = XCalculateSignatureBegin(0);
    if (hSig == INVALID_HANDLE_VALUE || XCalculateSignatureUpdate(hSig, saveInfo, SAVE_SIZE)
        || XCalculateSignatureEnd(hSig, &rtnSig))
        return 0;
    h = CreateFileA(metaPathName, 0xC0000000, 3, 0, 4, 0x10000080, 0);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    WriteFile(h, metaDataString, lstrlenW(metaDataString) * 2, &bytesWritten, 0);
    CloseHandle(h);
    lstrcpyA(targetPathName, szPath);
    lstrcatA(targetPathName, lbl_0011F8EC);
    h = CreateFileA(targetPathName, 0xC0000000, 3, 0, 4, 0x10000080, 0);
    ok = 0;
    if (h != INVALID_HANDLE_VALUE) {
        if (WriteFile(h, &rtnSig, sizeof(rtnSig), &bytesWritten, 0)
            && WriteFile(h, saveInfo, SAVE_SIZE, &bytesWritten, 0))
            ok = 1;
        CloseHandle(h);
    }
    return ok;
}

static __inline int HEXVAL(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c - '7';
}

int XBOX_LoadSaveGameList(void)
{
    XGAME_FIND_DATA xgfd;
    char szDrive[4];
    char sFullGameName[260];
    struct P_SAVE tempSave;
    HANDLE h;
    int len, slot;
    char c1, c2;

    *(STR4 *)szDrive = lbl_0011F8F8;
    szDrive[0] = 'U';
    h = XFindFirstSaveGame(szDrive, &xgfd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            len = strlen(xgfd.szSaveGameDirectory);
            c1 = xgfd.szSaveGameDirectory[len - 3];
            c2 = xgfd.szSaveGameDirectory[len - 2];
            slot = HEXVAL(c1) << 4;
            slot += HEXVAL(c2);
            slot -= '0';
            lstrcpyA(sFullGameName, xgfd.szSaveGameDirectory);
            lstrcatA(sFullGameName, lbl_0011F8FC);
            if (slot >= 0 && slot < 8 && XBOX_LoadGauntletPlayer(&tempSave, slot)) {
                all_dirs[0][0].files[slot].name[0] = tempSave.name[0];
                all_dirs[0][0].files[slot].name[1] = tempSave.name[1];
                all_dirs[0][0].files[slot].name[2] = tempSave.name[2];
                all_dirs[0][0].files[slot].name[3] = tempSave.name[3];
                all_dirs[0][0].files[slot].name[4] = tempSave.name[4];
                all_dirs[0][0].files[slot].name[5] = tempSave.name[5];
                all_dirs[0][0].files[slot].name[6] = tempSave.name[6];
                all_dirs[0][0].files[slot].name[7] = tempSave.name[7];
                all_dirs[0][0].files[slot].level = 0;
            }
        } while (XFindNextSaveGame(h, &xgfd));
        XFindClose(h);
    }
    aabCardState[0][0] = 3;
    aabCardType[0][0] = 1;
    return 1;
}

int XBOX_VerifySavePossible(void)
{
    ULARGE_INTEGER titleFreeBytes;

    if (GetDiskFreeSpaceExA(lbl_0011F908, &titleFreeBytes, 0, 0)) {
        if (titleFreeBytes.QuadPart < 0x1C000) {
            aabCardType[0][0] = aabCardState[0][0] = -1;
            return 7;
        }
        aabCardState[0][0] = 3;
        aabCardType[0][0] = 1;
    }
    return 0;
}
