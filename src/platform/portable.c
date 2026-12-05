/* Portable mode (gdl_portable.h). */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include "gdl_portable.h"
#include "portable_find.h"

int gdl_portable_game_dir(char *out, size_t n)
{
    return portable_game_dir(out, n);
}

int gdl_portable_dir(char *out, size_t n)
{
    return portable_find(out, n);
}
