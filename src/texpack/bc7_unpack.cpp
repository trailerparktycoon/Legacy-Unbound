// BC7 to RGBA8 for GPUs that can't sample BC7 (gdl_texpack_bc7_to_rgba),
// over bc7decomp (third_party/, MIT or public domain).
#include "gdl_texpack.h"

#include <string.h>

#include "third_party/bc7decomp.h"

extern "C" void gdl_texpack_bc7_to_rgba(const void *blocks, int w, int h, void *rgba)
{
    const unsigned char *b = (const unsigned char *)blocks;
    unsigned char *out = (unsigned char *)rgba;
    bc7decomp::color_rgba px[16];
    int bx, by, x, y;

    for (by = 0; by < (h + 3) / 4; by++)
        for (bx = 0; bx < (w + 3) / 4; bx++, b += 16) {
            if (!bc7decomp::unpack_bc7(b, px))
                memset(px, 0, sizeof px);
            for (y = 0; y < 4; y++)
                for (x = 0; x < 4; x++) {
                    int ox = bx * 4 + x, oy = by * 4 + y;
                    if (ox < w && oy < h)
                        memcpy(out + ((size_t)oy * w + ox) * 4, &px[y * 4 + x], 4);
                }
        }
}
