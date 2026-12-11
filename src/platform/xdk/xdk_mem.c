/* Memory for objects the game reads itself (include/xdk/xdk_types.h). */
#include "xdk/xdk_types.h"

#include <stdlib.h>

void *gdl_xdk_calloc(size_t count, size_t size)
{
    return calloc(count, size);
}

void gdl_xdk_free(void *p)
{
    free(p);
}
