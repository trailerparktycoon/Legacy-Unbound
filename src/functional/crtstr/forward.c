/* The game's CRT names that have no host library equivalent under the same
 * name, as gdl_<name> for switch_stubs.py's forwarders (a tail branch from
 * the plain name), on the builds without the boot path's binding
 * (bind_win32.c defines the same names there). The game calls stricmp,
 * which neither newlib nor the UCRT exports under that name; until this,
 * the Switch stubbed it to return 0, "equal", and SetItem took every item
 * description for the first one it compared (hardware run 37). The C
 * locale is set up on first use, as the game never changes it. */
#include "xcrt.h"

static void locale_once(void)
{
    if (!xcrt_locale.lc_ctype_handle)
        xcrt_locale_c();
}

int gdl_stricmp(const char *a, const char *b)
{
    locale_once();
    return xcrt_stricmp(a, b);
}

/* The game's qsort and bsearch (include/gdl_gamemath.h renames its calls). */
void *gdl_bsearch(const void *k, const void *b, uint32_t n, uint32_t w, xcrt_cmp c)
{
    return xcrt_bsearch(k, b, n, w, c);
}

void gdl_qsort(void *b, uint32_t n, uint32_t w, xcrt_cmp c)
{
    xcrt_qsort(b, n, w, c);
}
