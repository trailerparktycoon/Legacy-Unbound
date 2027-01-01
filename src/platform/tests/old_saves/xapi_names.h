/* The port's names for the Windows calls the game's save code makes, as
 * include/xdk/xapi.h has them. That header's types and the game's own
 * prototypes don't go together, and the game build's forwarders
 * (tools/scripts/switch_stubs.py) aren't in these programs. */
#ifndef GDL_OLD_SAVES_XAPI_NAMES_H
#define GDL_OLD_SAVES_XAPI_NAMES_H

#define CreateFileA gdl_CreateFileA
#define ReadFile gdl_ReadFile
#define WriteFile gdl_WriteFile
#define CloseHandle gdl_CloseHandle
#define GetDiskFreeSpaceExA gdl_GetDiskFreeSpaceExA
#define lstrcpyA gdl_lstrcpyA
#define lstrcatA gdl_lstrcatA
#define lstrlenW gdl_lstrlenW
#define wsprintfW gdl_wsprintfW

#endif
