/* Memory for objects the game reads itself (include/xdk/xdk_types.h). */
#include "xdk/xdk_types.h"

#include <stdlib.h>

void *(*gdl_xdk_calloc_hook)(size_t count, size_t size);
void (*gdl_xdk_free_hook)(void *p);

void *gdl_xdk_calloc(size_t count, size_t size)
{
    return gdl_xdk_calloc_hook ? gdl_xdk_calloc_hook(count, size) : calloc(count, size);
}

void gdl_xdk_free(void *p)
{
    if (gdl_xdk_free_hook)
        gdl_xdk_free_hook(p);
    else
        free(p);
}
