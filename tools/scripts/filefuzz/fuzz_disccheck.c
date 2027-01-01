/* filefuzz target: the picker's check of a file the player chose
 * (gdl_disc_check, disc_pick.c), on a disc image (discimg.h) or on the
 * input's bytes as they are: any file may be picked. Every answer has to be
 * one of the header's, with words for the player.
 *
 * SOURCES: src/platform/sdl/disc_pick.c src/platform/sdl/disc_find.c src/platform/xdk/xapi/xiso.c
 * FLAGS: -Isrc/platform/xdk/xapi -I/usr/include/SDL2 -D_GNU_SOURCE
 * LIBS: -lSDL2 -lm
 */
#include "discimg.h"
#include "filefuzz.h"

#include "gdl_disc_pick.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>

int gdl_host_seek(FILE *f, int64_t pos)
{
    return fseeko(f, (off_t)pos, SEEK_SET);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static time_t tick = 1000000000;
    struct timespec t[2] = {{0, 0}, {0, 0}};
    const char *path, *why;
    int r;

    if (size < 1)
        return 0;
    path = data[0] & 4 ? di_raw(data + 1, size - 1) : di_file(data[0], data + 1, size - 1);
    /* Another file each time, as far as the check's memory of the last
     * whole image goes. */
    t[0].tv_sec = t[1].tv_sec = tick++;
    if (utimensat(AT_FDCWD, path, t, 0) != 0)
        abort();
    r = gdl_disc_check(path);
    if (r < GDL_DISC_OK || r > GDL_DISC_CUT)
        abort();
    why = gdl_disc_check_text(r);
    if ((r == GDL_DISC_OK) != !why[0])
        abort();
    if (gdl_disc_check(path) != r) /* the same when asked again */
        abort();
    return 0;
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    static const struct {
        size_t at;
        const char *magic;
        size_t n;
    } other[] = {{0, "PK\3\4", 4},   {0, "7z\xBC\xAF\x27\x1C", 6},     {0, "CISO", 4}, {0, "MComprHD", 8},
                 {0, "WBFS", 4},     {0x1C, "\xC2\x33\x9F\x3D", 4}, {0x18, "\x5D\x1C\x9E\xA3", 4},
                 {0x8001, "CD001", 5}};
    size_t n;

    if (max < 0x9000)
        return 0;
    if (i >= 8 && i < 8 + sizeof other / sizeof other[0]) {
        const size_t k = i - 8;
        n = other[k].at + 64;
        memset(out, 0, n + 1);
        out[0] = 4;
        memcpy(out + 1 + other[k].at, other[k].magic, other[k].n);
        return n + 1;
    }
    if (i >= 8 || !(n = di_image(out + 1, max - 1)))
        return 0;
    out[0] = (uint8_t)(i & 3);
    if (i == 4)
        n -= DI_SECTOR; /* cut short */
    if (i == 5)         /* a folder that holds itself */
        di_w32(out + 1 + 2 * DI_SECTOR + 4, 34);
    if (i == 6) /* another region's */
        di_w32(out + 1 + 4 * DI_SECTOR + 0x178 + 0xA0, 4);
    if (i == 7) { /* default.xbe with a section */
        di_w32(out + 1 + 4 * DI_SECTOR + 0x11C, 1);
        di_w32(out + 1 + 4 * DI_SECTOR + 0x120, 0x10300);
        di_w32(out + 1 + 4 * DI_SECTOR + 0x300 + 12, 0x400);
        di_w32(out + 1 + 4 * DI_SECTOR + 0x300 + 16, 0x400);
    }
    return n + 1;
}
