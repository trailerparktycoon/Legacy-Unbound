/* The build's version and release feed (CMake: GDL_VERSION, GDL_UPDATE_REPO,
 * GDL_UPDATE_URL). Its own file, so a new version rebuilds only this. */
#include "gdl_update.h"

#include <stdlib.h>
#include <string.h>

#ifndef GDL_VERSION_STR
#define GDL_VERSION_STR "dev"
#endif
#ifndef GDL_UPDATE_URL_STR
#define GDL_UPDATE_URL_STR "https://api.github.com/repos/trailerparktycoon/Legacy-Unbound/releases/latest"
#endif

/* tools/release.py looks for this line in each binary it ships, so a
 * release never carries a build made for another version. */
const char gdl_version_mark[] = "GDL_VERSION=" GDL_VERSION_STR;

const char *gdl_version(void)
{
    return gdl_version_mark + 12;
}

const char *gdl_update_default_url(void)
{
    return GDL_UPDATE_URL_STR;
}

#ifndef GDL_UPDATE_MODE_STR
#define GDL_UPDATE_MODE_STR "apply"
#endif

static int mode_ok(const char *m)
{
    return m && (!strcmp(m, "apply") || !strcmp(m, "notify"));
}

const char *gdl_update_mode(const char *setting)
{
    const char *e = getenv("GDL_UPDATE_MODE");

    if (mode_ok(e))
        return e;
    if (mode_ok(setting))
        return setting;
    return GDL_UPDATE_MODE_STR;
}

int gdl_update_notify_only(const char *setting)
{
    return !strcmp(gdl_update_mode(setting), "notify");
}

const char *gdl_update_current(void)
{
    const char *e = getenv("GDL_UPDATE_CURRENT");
    return e && *e ? e : gdl_version();
}
