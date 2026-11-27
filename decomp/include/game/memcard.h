/* code\game\memcard.c: the Xbox save game layer behind the PS2 memory card
 * calls. */
#ifndef GAME_MEMCARD_H
#define GAME_MEMCARD_H

#include <stddef.h>
#include "shared/gdl_int.h"

/* One port and one slot on the Xbox: the [port][slot] arrays are [1][1]. */
#define MC_PORTS 1
#define MC_SLOTS 1
#define MC_FILES 8

struct _saved_file_info {
    int level;                               /* 0x00 */
    int type;                                /* 0x04 */
    char name[8];                            /* 0x08 */
}; /* 0x10 */

struct _all_dir_info {
    struct _saved_file_info files[MC_FILES]; /* 0x00 */
    int last_file;                           /* 0x80 */
}; /* 0x84 */

extern unsigned int gMemCardDirectoryDirtyFlags;
extern int aabCardState[MC_PORTS][MC_SLOTS];
extern int aabCardType[MC_PORTS][MC_SLOTS];
extern int aabCardFree[MC_PORTS][MC_SLOTS];
extern struct _all_dir_info all_dirs[MC_PORTS][MC_SLOTS];

void set_directory_refresh_flags(unsigned int dirty_flag);
void init_all_dir_info(void);
int saveMount(int portnum, int slotnum, int formatok);
void InitMemCard(void);
int vmu_exists(void);
int vmu_directory_exists(void);
int add_vmu_file(int port, int slot, int file, char *desc, int level, int type);

/* The PS2 directory entry sceMcGetDir fills (PDB type). */
struct sceMcTblGetDir {
    unsigned char _Create[8];                /* 0x00 */
    unsigned char _Modify[8];                /* 0x08 */
    unsigned int FileSizeByte;               /* 0x10 */
    unsigned short AttrFile;                 /* 0x14 */
    unsigned short Reserve1;                 /* 0x16 */
    unsigned int Reserve2;                   /* 0x18 */
    unsigned int PdaAplNo;                   /* 0x1C */
    unsigned char EntryName[0x20];           /* 0x20 */
}; /* 0x40 */

/* The preferences written to T:\GameOptions.opt (PDB type PREFS). */
typedef struct PREFS {
    int sfx_volume;                          /* 0x00 */
    int music_volume;                        /* 0x04 */
    int mono_stereo;                         /* 0x08 */
    int screen_dx;                           /* 0x0C */
    int screen_dy;                           /* 0x10 */
    int difficulty;                          /* 0x14 */
    int compass;                             /* 0x18 */
    int multiplayer;                         /* 0x1C */
} PREFS; /* 0x20 */

extern PREFS GamePrefs;
/* Multitap card status per port (asm data, no name evidence yet). */
extern int lbl_00BEAD90[];
#define mtap_card_status lbl_00BEAD90

int XBOX_LoadSaveGameList(void);
int saveExists(int portnum, int slotnum, int filenum);
int saveGetFreeBytes(int portnum, int slotnum);
int saveLoad(int portnum, int slotnum, int filenum, char *pbuf, int *psizebytes);
unsigned char MemCardCreateGaunt(int portnum, int slotnum);
char *strncpy(char *dst, const char *src, size_t n);
int sprintf(char *buf, const char *fmt, ...);

/* Xbox kernel/API calls memcard.c makes. */
typedef void *HANDLE;
typedef gdl_ulong32 DWORD; /* 4 bytes, as in the XDK */
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
HANDLE __stdcall CreateFileA(const char *name, DWORD access, DWORD share,
                             void *security, DWORD creation, DWORD flags,
                             HANDLE template_file);
int __stdcall WriteFile(HANDLE h, const void *buf, DWORD len, DWORD *written,
                        void *overlapped);
int __stdcall CloseHandle(HANDLE h);

#endif
