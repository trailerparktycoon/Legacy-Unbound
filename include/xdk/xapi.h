/* XAPI, the Xbox runtime library: the 30 functions the game calls
 * (docs/platform-api.md: pad, file, save, os and timer), plus the few
 * unnamed XAPI helpers its code also reaches (docs/xapi.md).
 *
 * Written clean-room from the API names, the decorated names (they give
 * the stdcall convention and argument bytes) and the game's own call
 * sites. Numeric constants are public facts; each notes where it shows up
 * in the game's use of it.
 *
 * Names Win32 also has are #defined to gdl_<Name>, so the port never
 * defines a symbol kernel32, user32 or winmm also exports. Host code that
 * needs <windows.h> keeps it in its own file and never includes this one.
 */
#ifndef GDL_XDK_XAPI_H
#define GDL_XDK_XAPI_H

#include <stdio.h>

#include "xdk/xdk_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Win32 error codes the XAPI functions return or leave in GetLastError. */
#define ERROR_SUCCESS 0
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_ACCESS_DENIED 5
#define ERROR_INVALID_HANDLE 6
#define ERROR_NOT_ENOUGH_MEMORY 8
#define ERROR_NO_MORE_FILES 18
#define ERROR_HANDLE_EOF 38
#define ERROR_NOT_SUPPORTED 50
#define ERROR_DEVICE_NOT_CONNECTED 1167
#define ERROR_FILE_EXISTS 80
#define ERROR_DISK_FULL 112
#define ERROR_FILE_CORRUPT 1392
#define ERROR_INVALID_PARAMETER 87
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_ALREADY_EXISTS 183
#define ERROR_IO_PENDING 997

/* ---- os: strings, console settings, launching, debug output ---- */

#define lstrcpyA gdl_lstrcpyA
#define lstrcatA gdl_lstrcatA
#define lstrlenW gdl_lstrlenW
#define OutputDebugStringA gdl_OutputDebugStringA
#define GetLastError gdl_GetLastError
#define SetLastError gdl_SetLastError
#define wsprintfW gdl_wsprintfW

/* Like Win32: a NULL argument returns NULL (lstrlenW: 0) instead of
 * faulting. */
LPSTR WINAPI lstrcpyA(LPSTR dst, LPCSTR src);
LPSTR WINAPI lstrcatA(LPSTR dst, LPCSTR src);
int WINAPI lstrlenW(LPCWSTR s);
VOID WINAPI OutputDebugStringA(LPCSTR s);
DWORD WINAPI GetLastError(void);
VOID WINAPI SetLastError(DWORD err);

/* The game formats save names with it (an unnamed XAPI helper). cdecl and
 * variadic. Knows %d %i %u %x %X %c %s %%, the h (narrow) and l (wide)
 * size prefixes on %c and %s, '-', '0' and a width. Writes at most 1024
 * characters, like Win32, and returns the count without the NUL. */
int __cdecl wsprintfW(LPWSTR out, LPCWSTR fmt, ...);

/* XGetVideoStandard: the console's video region. The game tests for
 * PAL_I and then for PAL 60 Hz support. */
#define XC_VIDEO_STANDARD_NTSC_M 1
#define XC_VIDEO_STANDARD_NTSC_J 2
#define XC_VIDEO_STANDARD_PAL_I 3

/* XGetVideoFlags: what the dashboard's video settings allow. */
#define XC_VIDEO_FLAGS_WIDESCREEN 0x00000001
#define XC_VIDEO_FLAGS_HDTV_720p 0x00000002
#define XC_VIDEO_FLAGS_HDTV_1080i 0x00000004
#define XC_VIDEO_FLAGS_HDTV_480p 0x00000008
#define XC_VIDEO_FLAGS_LETTERBOX 0x00000010
#define XC_VIDEO_FLAGS_PAL_60Hz 0x00000040

/* XGetAudioFlags: the low word is the speaker mode (the game reads bit 0,
 * mono, to pick its stereo setting); the high bits allow encoded output. */
#define XC_AUDIO_FLAGS_STEREO 0x00000000
#define XC_AUDIO_FLAGS_MONO 0x00000001
#define XC_AUDIO_FLAGS_SURROUND 0x00000002
#define XC_AUDIO_FLAGS_ENABLE_AC3 0x00010000
#define XC_AUDIO_FLAGS_ENABLE_DTS 0x00020000

/* The port's console: NTSC-M, 480p allowed, stereo, no encoded audio.
 * GDL_VIDEO_STANDARD=1/2/3 overrides the region for testing PAL paths. */
DWORD WINAPI XGetVideoStandard(void);
DWORD WINAPI XGetVideoFlags(void);
DWORD WINAPI XGetAudioFlags(void);

/* XLaunchNewImageA's launch data: 3 KB the next image reads back. The
 * game only boots to the dashboard's memory screen (path NULL, reason
 * XLD_LAUNCH_DASHBOARD_MEMORY, parameter 1 the drive letter 'U' and
 * parameter 2 the blocks it needs). */
#define MAX_LAUNCH_DATA_SIZE 3072
#define XLD_LAUNCH_DASHBOARD_MAIN_MENU 0
#define XLD_LAUNCH_DASHBOARD_ERROR 1
#define XLD_LAUNCH_DASHBOARD_MEMORY 2
#define XLD_LAUNCH_DASHBOARD_SETTINGS 3

typedef struct GDL_LAUNCH_DATA {
    BYTE Data[MAX_LAUNCH_DATA_SIZE];
} LAUNCH_DATA, *PLAUNCH_DATA;

typedef struct GDL_LD_LAUNCH_DASHBOARD {
    DWORD dwReason;
    DWORD dwContext;
    DWORD dwParameter1;
    DWORD dwParameter2;
    BYTE Reserved[MAX_LAUNCH_DATA_SIZE - 16];
} LD_LAUNCH_DASHBOARD, *PLD_LAUNCH_DASHBOARD;

GDL_XDK_SIZE(LAUNCH_DATA, 3072);
GDL_XDK_SIZE(LD_LAUNCH_DASHBOARD, 3072);

/* There is no dashboard to boot: with lpTitlePath NULL it logs the
 * request and returns ERROR_NOT_SUPPORTED, so the game carries on (it
 * continues without saving). Any other image logs and exits cleanly. */
DWORD WINAPI XLaunchNewImageA(LPCSTR lpTitlePath, PLAUNCH_DATA pLaunchData);

/* ---- pad: XInput on SDL game controllers, the keyboard or a script ---- */

/* A device type is known by its address; the game passes
 * XDEVICE_TYPE_GAMEPAD to every device call. */
typedef struct _XPP_DEVICE_TYPE {
    DWORD Reserved[3];
} XPP_DEVICE_TYPE, *PXPP_DEVICE_TYPE;

extern XPP_DEVICE_TYPE XDEVICE_TYPE_GAMEPAD_TABLE;
#define XDEVICE_TYPE_GAMEPAD (&XDEVICE_TYPE_GAMEPAD_TABLE)

typedef struct _XDEVICE_PREALLOC_TYPE {
    PXPP_DEVICE_TYPE DeviceType;
    DWORD dwPreallocCount;
} XDEVICE_PREALLOC_TYPE, *PXDEVICE_PREALLOC_TYPE;

#define XGetPortCount() 4
#define XDEVICE_PORT0 0
#define XDEVICE_PORT1 1
#define XDEVICE_PORT2 2
#define XDEVICE_PORT3 3
#define XDEVICE_NO_SLOT 0
#define XDEVICE_TOP_SLOT 0
#define XDEVICE_BOTTOM_SLOT 1

/* XINPUT_GAMEPAD.wButtons */
#define XINPUT_GAMEPAD_DPAD_UP 0x0001
#define XINPUT_GAMEPAD_DPAD_DOWN 0x0002
#define XINPUT_GAMEPAD_DPAD_LEFT 0x0004
#define XINPUT_GAMEPAD_DPAD_RIGHT 0x0008
#define XINPUT_GAMEPAD_START 0x0010
#define XINPUT_GAMEPAD_BACK 0x0020
#define XINPUT_GAMEPAD_LEFT_THUMB 0x0040
#define XINPUT_GAMEPAD_RIGHT_THUMB 0x0080

/* XINPUT_GAMEPAD.bAnalogButtons[], each 0-255. The game counts one as
 * down above 0x20. */
#define XINPUT_GAMEPAD_A 0
#define XINPUT_GAMEPAD_B 1
#define XINPUT_GAMEPAD_X 2
#define XINPUT_GAMEPAD_Y 3
#define XINPUT_GAMEPAD_BLACK 4
#define XINPUT_GAMEPAD_WHITE 5
#define XINPUT_GAMEPAD_LEFT_TRIGGER 6
#define XINPUT_GAMEPAD_RIGHT_TRIGGER 7

#define XINPUT_DEVSUBTYPE_GC_GAMEPAD 0x01

/* Packed: the game copies XINPUT_STATE as 22 bytes, and its pad records
 * put XINPUT_CAPABILITIES and the rumble words at the 2-byte offsets these
 * give. */
#pragma pack(push, 2)
typedef struct _XINPUT_GAMEPAD {
    WORD wButtons;
    BYTE bAnalogButtons[8];
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
} XINPUT_GAMEPAD, *PXINPUT_GAMEPAD;

typedef struct _XINPUT_STATE {
    DWORD dwPacketNumber;
    XINPUT_GAMEPAD Gamepad;
} XINPUT_STATE, *PXINPUT_STATE;

typedef struct _XINPUT_RUMBLE {
    WORD wLeftMotorSpeed;
    WORD wRightMotorSpeed;
} XINPUT_RUMBLE, *PXINPUT_RUMBLE;

typedef struct _XINPUT_CAPABILITIES {
    BYTE SubType;
    BYTE Reserved;
    union {
        XINPUT_GAMEPAD Gamepad;
    } In;
    union {
        XINPUT_RUMBLE Rumble;
    } Out;
} XINPUT_CAPABILITIES, *PXINPUT_CAPABILITIES;

/* XInputSetState is asynchronous on the Xbox: dwStatus reads
 * ERROR_IO_PENDING until the pad takes the packet (the game skips a new
 * rumble while it does). The port completes at once. */
typedef struct _XINPUT_FEEDBACK_HEADER {
    DWORD dwStatus;
    HANDLE hEvent;
    BYTE Reserved[58];
} XINPUT_FEEDBACK_HEADER, *PXINPUT_FEEDBACK_HEADER;

typedef struct _XINPUT_FEEDBACK {
    XINPUT_FEEDBACK_HEADER Header;
    union {
        XINPUT_RUMBLE Rumble;
    };
} XINPUT_FEEDBACK, *PXINPUT_FEEDBACK;

typedef struct _XINPUT_POLLING_PARAMETERS {
    BYTE fAutoPoll : 1;
    BYTE fInterruptOut : 1;
    BYTE ReservedMBZ1 : 6;
    BYTE bInputInterval;
    BYTE bOutputInterval;
    BYTE ReservedMBZ2;
} XINPUT_POLLING_PARAMETERS, *PXINPUT_POLLING_PARAMETERS;
#pragma pack(pop)

GDL_XDK_SIZE(XINPUT_GAMEPAD, 18);
GDL_XDK_SIZE(XINPUT_STATE, 22);
GDL_XDK_SIZE(XINPUT_RUMBLE, 4);
GDL_XDK_SIZE(XINPUT_CAPABILITIES, 24);
GDL_XDK_SIZE(XINPUT_FEEDBACK_HEADER, 66);
GDL_XDK_SIZE(XINPUT_FEEDBACK, 70);
GDL_XDK_SIZE(XINPUT_POLLING_PARAMETERS, 4);

VOID WINAPI XInitDevices(DWORD dwPreallocTypeCount, PXDEVICE_PREALLOC_TYPE PreallocTypes);
DWORD WINAPI XGetDevices(PXPP_DEVICE_TYPE DeviceType);
BOOL WINAPI XGetDeviceChanges(PXPP_DEVICE_TYPE DeviceType, LPDWORD pdwInsertions,
                              LPDWORD pdwRemovals);
HANDLE WINAPI XInputOpen(PXPP_DEVICE_TYPE DeviceType, DWORD dwPort, DWORD dwSlot,
                         PXINPUT_POLLING_PARAMETERS pPollingParameters);
VOID WINAPI XInputClose(HANDLE hDevice);
DWORD WINAPI XInputGetState(HANDLE hDevice, PXINPUT_STATE pState);
DWORD WINAPI XInputSetState(HANDLE hDevice, PXINPUT_FEEDBACK pFeedback);
DWORD WINAPI XInputGetCapabilities(HANDLE hDevice, PXINPUT_CAPABILITIES pCapabilities);

/* Port helpers (not XAPI). A pad script (GDL_PAD_SCRIPT=<file>, format in
 * docs/xapi.md) replaces every real pad. gdl_pad_script_load parses one
 * from text, for tests; it returns 0, or -1 after printing the error.
 * gdl_pad_rumble reads the last rumble set on a port. */
int gdl_pad_script_load(const char *text, const char *name);
void gdl_pad_rumble(DWORD port, WORD *left, WORD *right);

/* ---- file: Xbox paths on the player's disc and the user folder ---- */

#define CreateFileA gdl_CreateFileA
#define ReadFile gdl_ReadFile
#define WriteFile gdl_WriteFile
#define CloseHandle gdl_CloseHandle
#define SetFilePointer gdl_SetFilePointer
#define GetFileSize gdl_GetFileSize

#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 0x00000001
#define FILE_SHARE_WRITE 0x00000002

/* dwCreationDisposition. The game opens its options and saves with
 * OPEN_EXISTING to read and OPEN_ALWAYS to write (which doesn't
 * truncate). */
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5

#define FILE_ATTRIBUTE_READONLY 0x00000001
#define FILE_ATTRIBUTE_DIRECTORY 0x00000010
#define FILE_ATTRIBUTE_NORMAL 0x00000080
#define FILE_FLAG_RANDOM_ACCESS 0x10000000

#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define INVALID_FILE_SIZE ((DWORD)-1)
#define ERROR_NEGATIVE_SEEK 131

typedef struct _OVERLAPPED OVERLAPPED, *LPOVERLAPPED;
typedef struct _SECURITY_ATTRIBUTES SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;

/* Synchronous only: lpOverlapped must be NULL, as every call in the game
 * passes. Sharing modes, security and templates are ignored. */
HANDLE WINAPI CreateFileA(LPCSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode,
                          LPSECURITY_ATTRIBUTES lpSecurityAttributes,
                          DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes,
                          HANDLE hTemplateFile);
BOOL WINAPI ReadFile(HANDLE hFile, LPVOID lpBuffer, DWORD nNumberOfBytesToRead,
                     LPDWORD lpNumberOfBytesRead, LPOVERLAPPED lpOverlapped);
BOOL WINAPI WriteFile(HANDLE hFile, LPCVOID lpBuffer, DWORD nNumberOfBytesToWrite,
                      LPDWORD lpNumberOfBytesWritten, LPOVERLAPPED lpOverlapped);
BOOL WINAPI CloseHandle(HANDLE hObject);
DWORD WINAPI SetFilePointer(HANDLE hFile, LONG lDistanceToMove, LONG *lpDistanceToMoveHigh,
                            DWORD dwMoveMethod);
DWORD WINAPI GetFileSize(HANDLE hFile, LPDWORD lpFileSizeHigh);

/* Port helper (not XAPI): fopen on an Xbox path, for the C library calls
 * in fakeps2 (sceOpen gets "D:\..." paths). Files in a disc image come
 * back as a read-only temporary copy. */
FILE *gdl_fopen(const char *xbox_path, const char *mode);

/* ---- save: save game folders on U:\ and their signatures ---- */

#define GetDiskFreeSpaceExA gdl_GetDiskFreeSpaceExA

#define MAX_PATH 260
#define MAX_GAMENAME 128

typedef struct _WIN32_FIND_DATAA {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
    DWORD dwReserved0;
    DWORD dwReserved1;
    CHAR cFileName[MAX_PATH];
    CHAR cAlternateFileName[14];
} WIN32_FIND_DATAA, *PWIN32_FIND_DATAA;

/* The game reads szSaveGameDirectory at 0x140 ("U:\" + 12 hex digits +
 * "\") and szSaveGameName at 0x244 (XAPI fills it from SaveMeta.xbx). */
typedef struct _XGAME_FIND_DATA {
    WIN32_FIND_DATAA wfd;
    CHAR szSaveGameDirectory[MAX_PATH];
    WCHAR szSaveGameName[MAX_GAMENAME];
} XGAME_FIND_DATA, *PXGAME_FIND_DATA;

GDL_XDK_SIZE(WIN32_FIND_DATAA, 0x140);
GDL_XDK_SIZE(XGAME_FIND_DATA, 0x344);

#define XCALCSIG_SIGNATURE_SIZE 20
#define XCALCSIG_FLAG_NON_ROAMABLE 0x00000001

typedef struct _XCALCSIG_SIGNATURE {
    BYTE Signature[XCALCSIG_SIGNATURE_SIZE];
} XCALCSIG_SIGNATURE, *PXCALCSIG_SIGNATURE;

GDL_XDK_SIZE(XCALCSIG_SIGNATURE, 20);

/* lpRootPathName is a drive root ("U:\"); the save folder's Xbox path,
 * with a trailing '\', goes to lpPathBuffer. */
DWORD WINAPI XCreateSaveGame(LPCSTR lpRootPathName, LPCWSTR lpSaveGameName,
                             DWORD dwCreationDisposition, DWORD dwCreateFlags,
                             LPSTR lpPathBuffer, UINT uSize);
DWORD WINAPI XDeleteSaveGame(LPCSTR lpRootPathName, LPCWSTR lpSaveGameName);
HANDLE WINAPI XFindFirstSaveGame(LPCSTR lpRootPathName, PXGAME_FIND_DATA pFindGameData);
BOOL WINAPI XFindNextSaveGame(HANDLE hFindHandle, PXGAME_FIND_DATA pFindGameData);
BOOL WINAPI XFindClose(HANDLE hFind);
/* Fixed numbers, for repeatable runs: 1 GiB free of 8 GiB.
 * GDL_DISK_FREE=<bytes> overrides the free space (the game wants 7
 * blocks, 0x1C000 bytes). */
BOOL WINAPI GetDiskFreeSpaceExA(LPCSTR lpDirectoryName, PULARGE_INTEGER lpFreeBytesAvailable,
                                PULARGE_INTEGER lpTotalNumberOfBytes,
                                PULARGE_INTEGER lpTotalNumberOfFreeBytes);

/* SHA-1 of the data: stable on every machine, so saves move between them
 * (docs/xapi.md). Begin returns INVALID_HANDLE_VALUE on failure. */
HANDLE WINAPI XCalculateSignatureBegin(DWORD dwFlags);
DWORD WINAPI XCalculateSignatureUpdate(HANDLE hCalcSig, const BYTE *pbData, ULONG cbData);
DWORD WINAPI XCalculateSignatureEnd(HANDLE hCalcSig, PXCALCSIG_SIGNATURE pSignature);

/* Port helper: the 12-hex-digit folder name a save name maps to. */
void gdl_save_dir_name(LPCWSTR lpSaveGameName, char out[13]);

/* ---- timer: multimedia timers and the tick count ---- */

#define timeSetEvent gdl_timeSetEvent
#define timeKillEvent gdl_timeKillEvent
#define GetTickCount gdl_GetTickCount

typedef UINT MMRESULT;
typedef uintptr_t DWORD_PTR;

#define TIME_ONESHOT 0x0000
#define TIME_PERIODIC 0x0001
#define TIMERR_NOERROR 0
#define MMSYSERR_INVALPARAM 11

/* stdcall, 20 argument bytes: the game's callback ends in `ret 0x14`. */
typedef void(__stdcall *LPTIMECALLBACK)(UINT uTimerID, UINT uMsg, DWORD_PTR dwUser,
                                        DWORD_PTR dw1, DWORD_PTR dw2);

/* Under the fixed clock a timer due at t runs from gdl_timer_frame, at the
 * end of the frame that contains t; otherwise on an SDL timer thread, as
 * the Xbox ran it on its own. Returns the timer's id, 0 on failure. */
MMRESULT WINAPI timeSetEvent(UINT uDelay, UINT uResolution, LPTIMECALLBACK lpTimeProc,
                             DWORD_PTR dwUser, UINT fuEvent);
MMRESULT WINAPI timeKillEvent(UINT uTimerID);
/* Milliseconds of game time. Under the fixed clock, repeated calls within
 * one frame advance it by 1 ms each, so the game's busy-wait loops end. */
DWORD WINAPI GetTickCount(void);

#ifdef __cplusplus
}
#endif

#endif /* GDL_XDK_XAPI_H */
