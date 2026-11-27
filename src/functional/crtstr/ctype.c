/* toupper and tolower of the Xbox C runtime, and the locale state they
 * read. */
#include "xcrt.h"

XcrtLocale xcrt_locale;

static int32_t c_mb_cur_max = 1;
static uint32_t c_handle;
static uint16_t c_table[257];           /* EOF (-1) first, as _ctype is laid out */
static const uint16_t *c_pctype = c_table + 1;

static int c_isctype(int c, int mask)
{
    return (c >= -1 && c <= 255) ? (c_pctype[c] & mask) : 0;
}

void xcrt_locale_c(void)
{
    int c;
    for (c = 'A'; c <= 'Z'; c++)
        c_table[1 + c] |= XCRT_UPPER;
    for (c = 'a'; c <= 'z'; c++)
        c_table[1 + c] |= XCRT_LOWER;
    xcrt_locale.mb_cur_max = &c_mb_cur_max;
    xcrt_locale.pctype = &c_pctype;
    xcrt_locale.lc_ctype_handle = &c_handle;
    xcrt_locale.isctype = c_isctype;
}

/* Like the original, c indexes the table unchecked when mb_cur_max is 1:
 * callers pass 0..255 or EOF. */
int xcrt_toupper(int c)
{
    int lower = *xcrt_locale.mb_cur_max > 1 ? xcrt_locale.isctype(c, XCRT_LOWER)
                                            : ((*xcrt_locale.pctype)[c] & XCRT_LOWER);
    return lower ? c - 0x20 : c;
}

int xcrt_tolower(int c)
{
    int upper = *xcrt_locale.mb_cur_max > 1 ? xcrt_locale.isctype(c, XCRT_UPPER)
                                            : ((*xcrt_locale.pctype)[c] & XCRT_UPPER);
    return upper ? c + 0x20 : c;
}
