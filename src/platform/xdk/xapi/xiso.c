/* A clean-room reader for XDVDFS, the Xbox game disc file system, written
 * from the public description of the format:
 *
 * - 2048-byte sectors. The volume descriptor is sector 32 of the
 *   partition: the 20-byte magic "MICROSOFT*XBOX*MEDIA", the root
 *   directory's sector (u32) and size in bytes (u32), a timestamp, and the
 *   magic again at byte 0x7EC.
 * - A directory is a table of entries forming a binary search tree:
 *   left and right subtree offsets (u16, in 4-byte units from the table's
 *   start, 0 for none), the data's sector (u32) and size (u32), attributes
 *   (u8, 0x10 for a directory), the name length (u8) and the name. Entries
 *   are 4-byte aligned and never cross a sector; unused space is 0xFF.
 *   Names compare case-insensitively.
 * - Images are either the bare partition (an "XISO", base 0) or a whole
 *   disc dump with the partition further in; the offsets below are the
 *   public ones for the three disc layouts.
 */
#define _FILE_OFFSET_BITS 64
#include "xapi_internal.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <errno.h>
#include <unistd.h>
#endif

static const char magic[20] = {'M', 'I', 'C', 'R', 'O', 'S', 'O', 'F', 'T', '*',
                               'X', 'B', 'O', 'X', '*', 'M', 'E', 'D', 'I', 'A'};

static const uint64_t partition_bases[] = {
    0,           /* XISO: the partition alone */
    0x18300000u, /* full dump, first-generation disc */
    0x0FD90000u, /* full dump, second generation */
    0x02080000u, /* full dump, third generation */
};

#define MAX_DIR_BYTES (64u << 20)
/* gdl_xiso_whole's bounds: the game's disc has 2,479 files. */
#define MAX_DIRS 4096
#define MAX_ENTRIES 65536

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

/* The image's length, or UINT64_MAX where the system can't say. */
static uint64_t image_size(FILE *f)
{
#ifdef _MSC_VER
    int64_t n = _fseeki64(f, 0, SEEK_END) == 0 ? _ftelli64(f) : -1;
#else
    int64_t n = fseeko(f, 0, SEEK_END) == 0 ? (int64_t)ftello(f) : -1;
#endif
    return n < 0 ? UINT64_MAX : (uint64_t)n;
}

/* 1 when size bytes from sector on are in the image. Not in an image that
 * is cut short, or with an entry that is damaged. */
static int inside(const GdlXiso *iso, uint32_t sector, uint32_t size)
{
    uint64_t at = iso->base + (uint64_t)sector * GDL_XISO_SECTOR;

    return at <= iso->size && size <= iso->size - at;
}

static int read_at(GdlXiso *iso, uint64_t pos, void *buf, size_t n)
{
    if (gdl_host_seek(iso->fp, (int64_t)pos) != 0)
        return -1;
    return fread(buf, 1, n, iso->fp) == n ? 0 : -1;
}

#ifdef __ANDROID__
/* "fd:N": a disc image the player picked in Android's file picker
 * (DiscActivity.java), open as descriptor N for the app's life. Each FILE
 * reads it at a position of its own with pread, so handles on different
 * threads don't share one (funopen is funopen64 here, _FILE_OFFSET_BITS
 * 64, which bionic has from API 24; _BSD_SOURCE from the xapi
 * CMakeLists.txt). */
typedef struct FdFile {
    int fd;
    off_t pos;
} FdFile;

static int fd_read(void *c, char *buf, int n)
{
    FdFile *f = (FdFile *)c;
    ssize_t got = pread(f->fd, buf, (size_t)n, f->pos);
    if (got > 0)
        f->pos += got;
    return (int)got;
}

static fpos_t fd_seek(void *c, fpos_t off, int whence)
{
    FdFile *f = (FdFile *)c;
    off_t base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? f->pos : lseek(f->fd, 0, SEEK_END);
    if (base < 0 || base + off < 0) {
        errno = EINVAL;
        return -1;
    }
    f->pos = base + off;
    return f->pos;
}

static int fd_close(void *c)
{
    free(c);
    return 0;
}
#endif

FILE *gdl_xiso_fopen(const char *path)
{
#ifdef __ANDROID__
    if (strncmp(path, "fd:", 3) == 0) {
        FdFile *c = (FdFile *)calloc(1, sizeof(*c));
        FILE *fp;
        if (!c)
            return NULL;
        c->fd = atoi(path + 3);
        fp = funopen(c, fd_read, NULL, fd_seek, fd_close);
        if (!fp)
            free(c);
        return fp;
    }
#endif
    return fopen(path, "rb");
}

int gdl_xiso_open(GdlXiso *iso, const char *path)
{
    uint8_t vd[GDL_XISO_SECTOR];

    memset(iso, 0, sizeof(*iso));
    iso->fp = gdl_xiso_fopen(path);
    if (!iso->fp)
        return -1;
    iso->size = image_size(iso->fp);
    for (size_t i = 0; i < sizeof(partition_bases) / sizeof(partition_bases[0]); i++) {
        iso->base = partition_bases[i];
        if (read_at(iso, iso->base + 32u * GDL_XISO_SECTOR, vd, sizeof(vd)) != 0)
            continue;
        if (memcmp(vd, magic, 20) != 0 || memcmp(vd + 0x7EC, magic, 20) != 0)
            continue;
        iso->root_sector = rd32(vd + 20);
        iso->root_size = rd32(vd + 24);
        return 0;
    }
    fclose(iso->fp);
    iso->fp = NULL;
    return -1;
}

void gdl_xiso_close(GdlXiso *iso)
{
    if (iso->fp)
        fclose(iso->fp);
    iso->fp = NULL;
}

static int name_equal(const uint8_t *name, size_t len, const char *want, size_t want_len)
{
    if (len != want_len)
        return 0;
    for (size_t i = 0; i < len; i++)
        if (toupper(name[i]) != toupper((unsigned char)want[i]))
            return 0;
    return 1;
}

static int name_compare(const uint8_t *name, size_t len, const char *want, size_t want_len)
{
    size_t n = len < want_len ? len : want_len;
    for (size_t i = 0; i < n; i++) {
        int a = toupper((unsigned char)want[i]), b = toupper(name[i]);
        if (a != b)
            return a < b ? -1 : 1;
    }
    return want_len == len ? 0 : (want_len < len ? -1 : 1);
}

/* The entry at `off` in the table, or NULL if it isn't a whole entry. */
static const uint8_t *entry_at(const uint8_t *table, uint32_t size, uint32_t off)
{
    if (off + 14 > size || (rd16(table + off) == 0xFFFF && rd16(table + off + 2) == 0xFFFF))
        return NULL;
    if (off + 14u + table[off + 13] > size)
        return NULL;
    return table + off;
}

/* Finds `want` in one directory table: a binary search first, then a walk
 * of the whole tree in case the image sorted names some other way. */
static int find_in_table(const uint8_t *table, uint32_t size, const char *want, size_t want_len,
                         GdlXisoEntry *out)
{
    uint32_t off = 0, *stack;
    uint32_t steps = 0, limit = size / 4 + 1;
    int top = 0, found = 0;
    const uint8_t *e;

    while ((e = entry_at(table, size, off)) != NULL && steps++ < limit) {
        int c = name_compare(e + 14, e[13], want, want_len);
        if (c == 0)
            goto hit;
        off = (uint32_t)(c < 0 ? rd16(e) : rd16(e + 2)) * 4u;
        if (off == 0)
            break;
    }
    stack = malloc(sizeof(uint32_t) * (size_t)limit);
    if (!stack)
        return -1;
    stack[top++] = 0;
    steps = 0;
    while (top > 0 && steps++ < limit) {
        uint16_t l, r;
        off = stack[--top];
        if (!(e = entry_at(table, size, off)))
            continue;
        if (name_equal(e + 14, e[13], want, want_len)) {
            found = 1;
            break;
        }
        l = rd16(e);
        r = rd16(e + 2);
        if (r && top < (int)limit)
            stack[top++] = (uint32_t)r * 4u;
        if (l && top < (int)limit)
            stack[top++] = (uint32_t)l * 4u;
    }
    free(stack);
    if (!found)
        return -1;
hit:
    out->sector = rd32(e + 4);
    out->size = rd32(e + 8);
    out->attributes = e[12];
    return 0;
}

int gdl_xiso_lookup(GdlXiso *iso, const char *path, GdlXisoEntry *out)
{
    GdlXisoEntry cur;

    cur.sector = iso->root_sector;
    cur.size = iso->root_size;
    cur.attributes = GDL_XISO_ATTR_DIRECTORY;
    while (*path) {
        const char *end = path;
        uint8_t *table;
        int r;

        while (*end && *end != '\\' && *end != '/')
            end++;
        if (end == path) {
            path++;
            continue;
        }
        if (!(cur.attributes & GDL_XISO_ATTR_DIRECTORY) || cur.size == 0 ||
            cur.size > MAX_DIR_BYTES || !inside(iso, cur.sector, cur.size))
            return -1;
        table = malloc(cur.size);
        if (!table)
            return -1;
        if (read_at(iso, iso->base + (uint64_t)cur.sector * GDL_XISO_SECTOR, table, cur.size) != 0) {
            free(table);
            return -1;
        }
        r = find_in_table(table, cur.size, path, (size_t)(end - path), &cur);
        free(table);
        if (r != 0)
            return -1;
        path = end;
    }
    *out = cur;
    return 0;
}

int gdl_xiso_list(GdlXiso *iso, const GdlXisoEntry *dir,
                  int (*fn)(const char *name, const GdlXisoEntry *e, void *ctx), void *ctx)
{
    uint8_t *table, *seen;
    uint32_t *stack, off, limit;
    int top = 0, stop = 0;
    const uint8_t *e;

    if (!(dir->attributes & GDL_XISO_ATTR_DIRECTORY) || dir->size > MAX_DIR_BYTES)
        return -1;
    if (dir->size == 0)
        return 0;
    if (!inside(iso, dir->sector, dir->size))
        return -1;
    limit = dir->size / 4 + 1;
    table = malloc(dir->size);
    stack = malloc(sizeof(uint32_t) * (size_t)limit);
    seen = calloc(limit / 8 + 1, 1); /* by entry, so a damaged tree that loops ends */
    if (!table || !stack || !seen ||
        read_at(iso, iso->base + (uint64_t)dir->sector * GDL_XISO_SECTOR, table, dir->size) != 0) {
        free(table);
        free(stack);
        free(seen);
        return -1;
    }
    stack[top++] = 0;
    while (top > 0 && !stop) {
        char name[256];
        GdlXisoEntry ent;
        uint16_t l, r;
        off = stack[--top];
        if (!(e = entry_at(table, dir->size, off)) || (seen[off / 32] >> (off / 4 % 8) & 1))
            continue;
        seen[off / 32] |= (uint8_t)(1u << (off / 4 % 8));
        memcpy(name, e + 14, e[13]);
        name[e[13]] = 0;
        ent.sector = rd32(e + 4);
        ent.size = rd32(e + 8);
        ent.attributes = e[12];
        if (name[0])
            stop = fn(name, &ent, ctx);
        l = rd16(e);
        r = rd16(e + 2);
        if (r && top < (int)limit)
            stack[top++] = (uint32_t)r * 4u;
        if (l && top < (int)limit)
            stack[top++] = (uint32_t)l * 4u;
    }
    free(table);
    free(stack);
    free(seen);
    return 0;
}

/* gdl_xiso_whole: the folders still to read, and what was seen. */
typedef struct Whole {
    const GdlXiso *iso;
    GdlXisoEntry *dirs;
    int ndirs, cap, entries, cut, bad;
} Whole;

static int whole_visit(const char *name, const GdlXisoEntry *e, void *ctx)
{
    Whole *w = ctx;
    int i;

    (void)name;
    if (++w->entries > MAX_ENTRIES) {
        w->bad = 1;
        return 1;
    }
    if (e->size == 0)
        return 0; /* an empty file's sector can be anything */
    if (!inside(w->iso, e->sector, e->size)) {
        w->cut = 1;
        return 1;
    }
    if (!(e->attributes & GDL_XISO_ATTR_DIRECTORY))
        return 0;
    for (i = 0; i < w->ndirs; i++)
        if (w->dirs[i].sector == e->sector)
            return 0; /* again, or a folder inside itself */
    if (w->ndirs == w->cap) {
        int cap = w->cap ? w->cap * 2 : 256;
        GdlXisoEntry *d = cap <= MAX_DIRS ? realloc(w->dirs, (size_t)cap * sizeof(*d)) : NULL;
        if (!d) {
            w->bad = 1;
            return 1;
        }
        w->dirs = d;
        w->cap = cap;
    }
    w->dirs[w->ndirs++] = *e;
    return 0;
}

int gdl_xiso_whole(GdlXiso *iso)
{
    Whole w;
    GdlXisoEntry d;
    int i;

    memset(&w, 0, sizeof(w));
    w.iso = iso;
    d.sector = iso->root_sector;
    d.size = iso->root_size;
    d.attributes = GDL_XISO_ATTR_DIRECTORY;
    whole_visit("", &d, &w);
    for (i = 0; i < w.ndirs && !w.cut && !w.bad; i++) {
        d = w.dirs[i];
        if (gdl_xiso_list(iso, &d, whole_visit, &w) != 0)
            w.bad = 1;
    }
    free(w.dirs);
    return w.cut ? GDL_XISO_CUT : w.bad ? GDL_XISO_DAMAGED : GDL_XISO_WHOLE;
}

int gdl_xiso_read(GdlXiso *iso, const GdlXisoEntry *file, uint64_t pos, void *buf, size_t n)
{
    if (pos > file->size || n > file->size - pos || !inside(iso, file->sector, file->size))
        return -1;
    return read_at(iso, iso->base + (uint64_t)file->sector * GDL_XISO_SECTOR + pos, buf, n);
}
