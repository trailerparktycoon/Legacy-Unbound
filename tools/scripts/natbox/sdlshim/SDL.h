/* The few SDL calls net.c makes, for tools/natbox's Linux probe and
 * tools/scripts/netfuzz (no SDL). */
#ifndef NATBOX_SDL_SHIM_H
#define NATBOX_SDL_SHIM_H
#include <stdint.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>

typedef uint32_t Uint32;

static inline uint64_t SDL_GetPerformanceFrequency(void)
{
    return 1000000000u;
}

static inline uint64_t SDL_GetPerformanceCounter(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

static inline void SDL_Delay(Uint32 ms)
{
    struct timespec ts = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

#define SDL_strcasecmp strcasecmp
#define SDL_toupper toupper
#define SDL_free free
#define SDL_SCANCODE_F1 58
#endif
