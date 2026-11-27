/* code\mb\zutil.c: zlib's allocator hooks, on the game's high heap. */
#include "mb/zlib.h"

/* zlibVersion is not in the retail image (unreferenced); zcfree, an empty
 * function, was folded by the retail link (/OPT:ICF). */

voidpf zcalloc(voidpf opaque, unsigned items, unsigned size)
{
    return AllocHiMem(items * size);
}
