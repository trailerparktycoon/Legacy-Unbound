/* Base types the XDK headers gave the game, written clean-room from the
 * documented Win32 type names. No XDK or Windows SDK header is included,
 * so host code that needs <windows.h> keeps it in its own file and never
 * includes this one.
 *
 * Sizes follow the Xbox (32-bit MSVC): LONG and DWORD are 4 bytes on every
 * host, which is why they use gdl_long rather than `long`.
 */
#ifndef GDL_XDK_TYPES_H
#define GDL_XDK_TYPES_H

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef gdl_ulong DWORD;
typedef gdl_long LONG;
typedef gdl_ulong ULONG;
typedef int32_t INT;
typedef uint32_t UINT;
typedef int32_t BOOL;
typedef int16_t SHORT;
typedef uint16_t USHORT;
typedef float FLOAT;
typedef char CHAR;
typedef uint16_t WCHAR;
typedef LONG HRESULT;
typedef void VOID;
typedef void *PVOID, *LPVOID, *HANDLE;
typedef const void *LPCVOID;
typedef CHAR *LPSTR;
typedef const CHAR *LPCSTR;
typedef WCHAR *LPWSTR;
typedef const WCHAR *LPCWSTR;
typedef DWORD *LPDWORD;
typedef BYTE *LPBYTE;
typedef int64_t LONGLONG;
typedef uint64_t ULONGLONG;

typedef union GDL_LARGE_INTEGER {
    struct {
        DWORD LowPart;
        LONG HighPart;
    } u;
    LONGLONG QuadPart;
} LARGE_INTEGER, *PLARGE_INTEGER;

typedef union GDL_ULARGE_INTEGER {
    struct {
        DWORD LowPart;
        DWORD HighPart;
    } u;
    ULONGLONG QuadPart;
} ULARGE_INTEGER, *PULARGE_INTEGER;

typedef struct GDL_RECT {
    LONG left, top, right, bottom;
} RECT, *LPRECT;

typedef struct GDL_FILETIME {
    DWORD dwLowDateTime;
    DWORD dwHighDateTime;
} FILETIME;

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define E_FAIL ((HRESULT)0x80004005)
#define E_OUTOFMEMORY ((HRESULT)0x8007000E)
#define E_INVALIDARG ((HRESULT)0x80070057)
#define E_NOTIMPL ((HRESULT)0x80004001)
#define SUCCEEDED(hr) ((HRESULT)(hr) >= 0)
#define FAILED(hr) ((HRESULT)(hr) < 0)

#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)

/* The Xbox calling conventions. The decorated names in docs/platform-api.md
 * say which one each function uses: _Name@N is stdcall, @Name@N fastcall. */
#define WINAPI __stdcall

/* A size check for structs the game's own code lays out, on the 32-bit
 * build only (pointers widen on 64-bit hosts). */
#if GDL_PTR32
#define GDL_XDK_SIZE(type, n) GDL_STATIC_ASSERT(sizeof(type) == (n), #type " must be " #n " bytes")
#else
#define GDL_XDK_SIZE(type, n)
#endif

GDL_XDK_SIZE(LARGE_INTEGER, 8);
GDL_XDK_SIZE(RECT, 16);

/* Memory for objects the game reads itself (D3D resources and their data,
 * DirectSound buffers): the lanes allocate those here. Plain calloc and
 * free, unless a host that keeps the game's memory in a window of its own
 * (the 64-bit recompiled build, docs/recomp.md) sets the hooks so the game
 * can reach them by 32-bit address. */
void *gdl_xdk_calloc(size_t count, size_t size);
void gdl_xdk_free(void *p);
extern void *(*gdl_xdk_calloc_hook)(size_t count, size_t size);
extern void (*gdl_xdk_free_hook)(void *p);

#ifdef __cplusplus
}
#endif

#endif /* GDL_XDK_TYPES_H */
