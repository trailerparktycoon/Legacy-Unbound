/* YUV 4:2:0 to A8R8G8B8 for the movie overlay (gdl_movie.h).
 *
 * BT.601 with studio range (Y 16-235, U and V 16-240), in 8.8 fixed
 * point: R = 1.164 (Y - 16) + 1.596 (V - 128), G = 1.164 (Y - 16) -
 * 0.391 (U - 128) - 0.813 (V - 128), B = 1.164 (Y - 16) + 2.018 (U - 128).
 * Integer only, so every build shows the same pixels. */
#include "gdl_movie.h"

static uint32_t clamp8(int v)
{
    return v < 0 ? 0u : v > 255 ? 255u : (uint32_t)v;
}

void gdl_movie_yuv420_to_argb(const uint8_t *y, int ypitch, const uint8_t *u, int upitch, const uint8_t *v,
                              int vpitch, int w, int h, uint32_t *out, int pitch)
{
    int i, j;

    for (j = 0; j < h; j++) {
        const uint8_t *yr = y + (size_t)j * ypitch;
        const uint8_t *ur = u + (size_t)(j >> 1) * upitch;
        const uint8_t *vr = v + (size_t)(j >> 1) * vpitch;
        uint32_t *o = (uint32_t *)((uint8_t *)out + (size_t)j * pitch);

        for (i = 0; i < w; i++) {
            int c = 298 * ((int)yr[i] - 16) + 128;
            int d = (int)ur[i >> 1] - 128;
            int e = (int)vr[i >> 1] - 128;
            o[i] = 0xFF000000u | clamp8((c + 409 * e) >> 8) << 16 | clamp8((c - 100 * d - 208 * e) >> 8) << 8 |
                   clamp8((c + 516 * d) >> 8);
        }
    }
}
