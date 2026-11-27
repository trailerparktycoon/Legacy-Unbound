/* os: lstr* edge cases, wsprintfW, the console settings. */
#include "xdk/xapi.h"

#include <stdlib.h>
#include <string.h>

#include "check.h"

static int wide_eq(LPCWSTR w, const char *s)
{
    while (*s)
        if (*w++ != (WCHAR)(unsigned char)*s++)
            return 0;
    return *w == 0;
}

int main(void)
{
    char buf[32];
    WCHAR w[64];
    static const WCHAR empty[] = {0};
    static const WCHAR abc[] = {'a', 'b', 'c', 0};
    static const WCHAR fmt_d[] = {'%', 'd', 0};
    static const WCHAR fmt_meta[] = {'%', 'l', 'c', 'N', 'a', 'm', 'e', '=', '%', 'h', 's', '\r', '\n', 0};
    static const WCHAR fmt_mix[] = {'[', '%', '-', '4', 'd', ']', '[', '%', '0', '5', 'd', ']', '[', '%',
                                    'X', ']', '[', '%', 's', ']', '[', '%', '%', ']', 0};

    /* lstrcpyA / lstrcatA return dst, and NULL for NULL arguments. */
    static const char root[] = "U:\\", full[] = "U:\\Game.xsv";

    CHECK(lstrcpyA(buf, root) == buf);
    CHECK(strcmp(buf, root) == 0);
    CHECK(lstrcatA(buf, "Game.xsv") == buf);
    CHECK(strcmp(buf, full) == 0);
    CHECK(lstrcpyA(buf, "") == buf && buf[0] == 0);
    CHECK(lstrcatA(buf, "") == buf && buf[0] == 0);
    CHECK(lstrcatA(buf, "x") == buf && strcmp(buf, "x") == 0);
    CHECK(lstrcpyA(NULL, "x") == NULL);
    CHECK(lstrcpyA(buf, NULL) == NULL);
    CHECK(lstrcatA(NULL, "x") == NULL);
    CHECK(lstrcatA(buf, NULL) == NULL);

    /* lstrlenW counts 16-bit units, 0 for NULL or empty. */
    CHECK_EQ(lstrlenW(NULL), 0);
    CHECK_EQ(lstrlenW(empty), 0);
    CHECK_EQ(lstrlenW(abc), 3);

    /* wsprintfW as the game uses it: the save name and SaveMeta.xbx text. */
    CHECK_EQ(wsprintfW(w, fmt_d, 3), 1);
    CHECK(wide_eq(w, "3"));
    CHECK_EQ(wsprintfW(w, fmt_meta, 0xFEFF, "ARCHER"), 14);
    CHECK_EQ(w[0], 0xFEFF);
    CHECK(wide_eq(w + 1, "Name=ARCHER\r\n"));
    wsprintfW(w, fmt_mix, -7, -42, 0xBEEFu, abc);
    CHECK(wide_eq(w, "[-7  ][-0042][BEEF][abc][%]"));

    /* The port's console. */
    CHECK_EQ(XGetVideoStandard(), XC_VIDEO_STANDARD_NTSC_M);
    CHECK_EQ(XGetVideoFlags(), XC_VIDEO_FLAGS_HDTV_480p);
    CHECK_EQ(XGetVideoFlags() & XC_VIDEO_FLAGS_PAL_60Hz, 0);
    CHECK_EQ(XGetAudioFlags() & XC_AUDIO_FLAGS_MONO, 0);
    CHECK_EQ(XGetAudioFlags(), XC_AUDIO_FLAGS_STEREO);

    /* The dashboard can't be booted; the call returns to the game. */
    {
        LD_LAUNCH_DASHBOARD ld;
        memset(&ld, 0, sizeof(ld));
        ld.dwReason = XLD_LAUNCH_DASHBOARD_MEMORY;
        ld.dwParameter1 = 'U';
        ld.dwParameter2 = 7;
        CHECK_EQ(XLaunchNewImageA(NULL, (PLAUNCH_DATA)&ld), ERROR_NOT_SUPPORTED);
        CHECK_EQ(GetLastError(), ERROR_NOT_SUPPORTED);
    }
    OutputDebugStringA("test_os: OutputDebugStringA reaches stderr\n");
    OutputDebugStringA(NULL);
    return check_result("xapi_os");
}
