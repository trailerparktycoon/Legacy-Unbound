/* A save slot's folder with anything in its files: Game.xsv, its .tmp and
 * .bak, and SaveMeta.xbx (src/platform/xdk/xapi/savebundle.c and save.c).
 * Whatever is there, a whole save among them is found, and stays found
 * after the next save is written or fails.
 *
 * An input is four files: a byte that says which are there (bits 0 to 3)
 * and which get their signature put right (bits 4 to 6), then each one's
 * length (2 bytes) and bytes.
 *
 * SOURCES: src/platform/xdk/xapi/savebundle.c src/platform/xdk/xapi/charrec.c src/platform/xdk/xapi/hostfs.c
 * FLAGS: -Isrc/platform/xdk/xapi -Isrc/platform/xdk/xapi/include -I/usr/include/SDL2 -D_GNU_SOURCE -include include/port_compat.h -fsigned-char -Wl,--unresolved-symbols=ignore-all -no-pie
 * LIBS: -lSDL2 -lm
 */
#include "../../../src/platform/xdk/xapi/save.c"

#include "filefuzz.h"

#include <sys/stat.h>

/* hostfs.c times its folder listings; not here. */
uint64_t gdl_ls_t0(void) { return 0; }
void gdl_ls_add(int kind, uint64_t t0, uint64_t bytes) { (void)kind, (void)t0, (void)bytes; }

static const char *const names[4] = {"Game.xsv", "Game.xsv.tmp", "Game.xsv.bak", "SaveMeta.xbx"};

static void need(int ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "fuzz_slot: %s\n", what);
        abort();
    }
}

static void whole(unsigned char *xsv, unsigned char fill)
{
    memset(xsv + 20, 0, GDL_CHAR_SIZE);
    memset(xsv + 20, fill, 8);
    gdl_save_sign(xsv + 20, GDL_CHAR_SIZE, xsv);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static unsigned char xsv[GDL_XSV_SIZE + 1], next[GDL_XSV_SIZE];
    static GdlLus b;
    char user[600], dir[700], path[800], from[900];
    const char *tmp = getenv("TMPDIR");
    const uint8_t *end = data + size;
    WCHAR name[MAX_GAMENAME];
    unsigned what;
    int found;

    if (!size)
        return 0;
    what = *data++;
    snprintf(user, sizeof user, "%s/slot", tmp && *tmp ? tmp : "/tmp");
    mkdir(user, 0755);
    snprintf(dir, sizeof dir, "%s/U", user);
    mkdir(dir, 0755);
    snprintf(dir, sizeof dir, "%s/U/000000000030", user);
    mkdir(dir, 0755);
    for (int i = 0; i < 4; i++) {
        size_t n = 0;
        uint8_t *d;
        FILE *f;
        snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        remove(path);
        if (end - data >= 2) {
            n = (size_t)(data[0] | data[1] << 8);
            data += 2;
            if (n > (size_t)(end - data))
                n = (size_t)(end - data);
        }
        if (what >> i & 1) {
            d = malloc(n + 1);
            memcpy(d, data, n);
            if (i < 3 && (what >> (4 + i) & 1) && n == GDL_XSV_SIZE)
                gdl_save_sign(d + 20, GDL_CHAR_SIZE, d);
            if (i == 3)
                parse_meta(d, n > 2048 ? 2048 : n, name);
            if ((f = fopen(path, "wb")) != NULL) {
                fwrite(d, 1, n, f);
                fclose(f);
            }
            free(d);
        }
        data += n;
    }
    snprintf(path, sizeof path, "%s/%s", dir, names[0]);
    found = gdl_save_newest(path, from, sizeof from, xsv);
    need(gdl_lus_read(user, &b) == (found != GDL_SAVE_NONE), "the bundle and the game disagree");
    read_meta(dir, name);
    /* The next save: in place, and the one before is still there. */
    whole(next, 'N');
    need(gdl_save_put(path, next, sizeof next) == 0, "a save wasn't written");
    need(gdl_save_newest(path, from, sizeof from, xsv) == GDL_SAVE_FILE && memcmp(xsv, next, sizeof next) == 0,
         "the new save isn't the newest");
    if (found != GDL_SAVE_NONE) {
        remove(path);
        need(gdl_save_newest(path, from, sizeof from, xsv) == GDL_SAVE_BAK, "the save before was lost");
    }
    return 0;
}

size_t fuzz_seed(unsigned i, uint8_t *out, size_t max)
{
    static const uint8_t what[] = {0x1F, 0x7F, 0x4C, 0x2A, 0x68, 0x0F, 0x7E};
    static const char meta[] = "\xFF\xFEN\0a\0m\0e\0=\0H\0E\0R\0O\0\r\0\n\0";
    size_t at = 1;

    if (i >= sizeof what || max < 4 * (GDL_XSV_SIZE + 2) + 1)
        return 0;
    out[0] = what[i];
    for (int k = 0; k < 4; k++) {
        size_t n = k == 3 ? sizeof meta - 1 : GDL_XSV_SIZE;
        out[at++] = (uint8_t)n;
        out[at++] = (uint8_t)(n >> 8);
        if (k == 3)
            memcpy(out + at, meta, n);
        else
            whole(out + at, (unsigned char)('A' + k));
        at += n;
    }
    return at;
}
