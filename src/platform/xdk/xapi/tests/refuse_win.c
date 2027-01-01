/* test_save_full.c's Windows half, apart from xdk/xapi.h, whose names are
 * windows.h's too. */
#include <windows.h>

/* Other handles can't read or write path from byte `from` on, until
 * refuse_end; it can still be renamed and deleted. NULL when it isn't there. */
void *refuse_begin(const char *path, unsigned from)
{
    OVERLAPPED at;
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, 0, NULL);

    if (h == INVALID_HANDLE_VALUE)
        return NULL;
    ZeroMemory(&at, sizeof at);
    at.Offset = from;
    if (LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 0x7FFFFFFF, 0, &at))
        return h;
    CloseHandle(h);
    return NULL;
}

void refuse_end(void *h)
{
    if (h)
        CloseHandle(h);
}
