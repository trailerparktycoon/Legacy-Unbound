/* The game's textures from the player's extracted disc (texpack_disc.h).
 *
 * Each model folder has OBJECTS.PS2, whose model header lists the textures
 * (ROMTEX, include/shared/mb_model.h in the decomp), and TEXTURES.PS2 with
 * their bits. The game turns each into a D3D texture as it loads the model
 * (pbLoadTex and sXlatTexture, code/mb/pb_texture.cpp); this does the same
 * conversion to RGBA8, so each texture comes out exactly as the renderer
 * decodes it and gets the same key. */
#include "texpack_disc.h"

#include "gdl_texpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

/* MODELHEADER and ROMTEX offsets. */
#define MH_ROMTEX_CNT 0x48
#define MH_ROMTEXS 0x58
#define MH_SIZE 0xA0
#define RT_SIZE 0x40
#define RT_FORMAT 0x00
#define RT_FLAGS 0x08
#define RT_TEXBASE 0x0C
#define RT_WIDTH 0x16
#define RT_HEIGHT 0x18
#define RT_SKIP 0x100 /* Flags: no texture */

/* pbLoadTex's tables (the game's data): the D3D format by pixel storage
 * (Format & 7), and by CLUT kind (Format >> 4): its size in bytes, whether
 * its entries are 16-bit, and the texture's format. 0x13 is 8-bit indexed,
 * 0x14 4-bit, 2 16-bit, 0 32-bit. */
static const int texfmt_direct[5] = {2, 2, 0, 1, 0};
static const int clut_size[5] = {0, 32, 64, 512, 1024};
static const int clut_16bit[5] = {0, 1, 0, 1, 0};
static const int texfmt_clut[5] = {0, 0x14, 0x14, 0x13, 0x13};

static uint32_t rd16(const unsigned char *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t rd32(const unsigned char *p) { return rd16(p) | (rd16(p + 2) << 16); }

/* The PS2's CLUT order: bits 3 and 4 of an 8-bit index swap. */
static unsigned clut_index(unsigned i)
{
    return (i & ~0x18u) | ((i & 0x08u) << 1) | ((i & 0x10u) >> 1);
}

/* A 32-bit PS2 colour (alpha 0x80 = opaque) to RGBA, as the game does it:
 * alpha * 255 / 128, kept to 8 bits. */
static void c32(uint32_t s, unsigned char *o)
{
    o[0] = (unsigned char)s;
    o[1] = (unsigned char)(s >> 8);
    o[2] = (unsigned char)(s >> 16);
    o[3] = (unsigned char)(((s >> 24) * 255) >> 7);
}

static unsigned c5(uint32_t v) { return (v & 31) * 255 / 31; }

/* A 16-bit PS2 colour (A1B5G5R5) to RGBA. */
static void c16(uint32_t s, unsigned char *o)
{
    o[0] = (unsigned char)c5(s);
    o[1] = (unsigned char)c5(s >> 5);
    o[2] = (unsigned char)c5(s >> 10);
    o[3] = (s >> 15) & 1 ? 255 : 0;
}

/* One texture to RGBA (w * h * 4 bytes in out). 0 on success. */
static int decode(const unsigned char *rt, const unsigned char *tex, size_t tex_n, unsigned char *out)
{
    unsigned fmt = rt[RT_FORMAT], psm = fmt & 7, cpsm = fmt >> 4;
    int w = (int)rd16(rt + RT_WIDTH), h = (int)rd16(rt + RT_HEIGHT);
    size_t base = rd32(rt + RT_TEXBASE), n = (size_t)w * (size_t)h, i, need;
    unsigned char pal[256][4];
    int kind, entries = 0;

    if (cpsm & 8) {
        /* The game's own alpha ramps (pbLoadPalettes): white, alpha by index. */
        kind = cpsm == 8 ? 0x13 : 0x14;
        entries = kind == 0x13 ? 256 : 16;
        for (i = 0; i < (size_t)entries; i++)
            c32((kind == 0x13 ? (uint32_t)i << 24 : (uint32_t)i * 0x8000000u) | 0xFFFFFFu, pal[i]);
    } else if (cpsm > 0) {
        if (cpsm > 4)
            return -1;
        kind = texfmt_clut[cpsm];
        entries = kind == 0x13 ? 256 : 16;
        if (base + (size_t)clut_size[cpsm] > tex_n)
            return -1;
        for (i = 0; i < (size_t)entries; i++) {
            size_t j = entries == 256 ? clut_index((unsigned)i) : i;
            if (clut_16bit[cpsm])
                c16(rd16(tex + base + 2 * j), pal[i]);
            else
                c32(rd32(tex + base + 4 * j), pal[i]);
        }
        base += (size_t)clut_size[cpsm];
    } else {
        if (psm > 4)
            return -1;
        kind = texfmt_direct[psm];
    }
    switch (kind) {
    case 0x13: need = n; break;
    case 0x14: need = (n + 1) / 2; break;
    case 2: need = n * 2; break;
    case 0: need = n * 4; break;
    default: return -1; /* 24-bit: the game makes no texture of it */
    }
    if (base + need > tex_n)
        return -1;
    tex += base;
    for (i = 0; i < n; i++) {
        unsigned char *o = out + i * 4;
        if (kind == 0x13) {
            memcpy(o, pal[tex[i]], 4);
        } else if (kind == 0x14) {
            memcpy(o, pal[(tex[i / 2] >> ((i & 1) * 4)) & 15], 4);
        } else if (kind == 2) {
            /* Through the D3D texture's A1R5G5B5 and back, as drawn. */
            uint32_t s = rd16(tex + 2 * i);
            unsigned char c[4];
            int k;
            c16(s, c);
            for (k = 0; k < 3; k++) {
                unsigned v = c[k] >> 3;
                o[k] = (unsigned char)((v << 3) | (v >> 2));
            }
            o[3] = c[3];
        } else {
            c32(rd32(tex + 4 * i), o);
        }
    }
    return 0;
}

int tp_disc_model(const unsigned char *objs, size_t objs_n, const unsigned char *tex, size_t tex_n,
                  TpDiscFn fn, void *u, const char *dir)
{
    uint32_t cnt, off, i;
    unsigned char *rgba = NULL;
    size_t cap = 0;
    int found = 0;

    if (objs_n < MH_SIZE)
        return -1;
    cnt = rd32(objs + MH_ROMTEX_CNT);
    off = rd32(objs + MH_ROMTEXS);
    if (cnt > 65536 || off > objs_n || (size_t)cnt * RT_SIZE > objs_n - off)
        return -1;
    for (i = 0; i < cnt; i++) {
        const unsigned char *rt = objs + off + (size_t)i * RT_SIZE;
        int w = (int)rd16(rt + RT_WIDTH), h = (int)rd16(rt + RT_HEIGHT);
        size_t need = (size_t)w * (size_t)h * 4;
        if ((rd16(rt + RT_FLAGS) & RT_SKIP) || w < 1 || h < 1 || w > 4096 || h > 4096)
            continue;
        if (need > cap) {
            unsigned char *nb = (unsigned char *)realloc(rgba, need);
            if (!nb)
                break;
            rgba = nb;
            cap = need;
        }
        if (decode(rt, tex, tex_n, rgba) != 0)
            continue;
        found++;
        if (fn(u, gdl_texpack_key(rgba, w, h), w, h, rgba, dir))
            break;
    }
    free(rgba);
    return found;
}

/* ---- the walk ---- */

typedef struct {
    TpDiscFn fn;
    void *u;
    uint64_t *seen; /* open addressing; 0 is empty */
    size_t seen_cap, seen_n;
    int found, models, stop;
    size_t root_len;
} Walk;

static int seen_add(Walk *w, uint64_t key)
{
    size_t i;

    if (key == 0)
        key = 1;
    if ((w->seen_n + 1) * 2 > w->seen_cap) {
        size_t nc = w->seen_cap ? w->seen_cap * 2 : 65536, j;
        uint64_t *ns = (uint64_t *)calloc(nc, sizeof(uint64_t));
        if (!ns)
            return 1;
        for (j = 0; j < w->seen_cap; j++)
            if (w->seen[j]) {
                size_t k = (size_t)(w->seen[j] * 0x9E3779B97F4A7C15ull >> 20) & (nc - 1);
                while (ns[k])
                    k = (k + 1) & (nc - 1);
                ns[k] = w->seen[j];
            }
        free(w->seen);
        w->seen = ns;
        w->seen_cap = nc;
    }
    i = (size_t)(key * 0x9E3779B97F4A7C15ull >> 20) & (w->seen_cap - 1);
    while (w->seen[i]) {
        if (w->seen[i] == key)
            return 0;
        i = (i + 1) & (w->seen_cap - 1);
    }
    w->seen[i] = key;
    w->seen_n++;
    return 1;
}

static int walk_cb(void *u, uint64_t key, int wd, int ht, const unsigned char *rgba, const char *dir)
{
    Walk *w = (Walk *)u;

    if (!seen_add(w, key))
        return 0;
    w->found++;
    if (w->fn(w->u, key, wd, ht, rgba, dir))
        w->stop = 1;
    return w->stop;
}

static unsigned char *read_all(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    unsigned char *b = NULL;
    long len;

    *n = 0;
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
        (b = (unsigned char *)malloc((size_t)len)) != NULL && fread(b, 1, (size_t)len, f) != (size_t)len) {
        free(b);
        b = NULL;
    }
    if (b)
        *n = (size_t)len;
    fclose(f);
    return b;
}

static int cmp_name(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* The folder's entries, sorted, with a flag byte in front: 'd' or 'f'. */
static char **list_dir(const char *dir, int *count)
{
    char **names = NULL;
    int n = 0, cap = 0;
#ifdef _WIN32
    char pat[1024];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    snprintf(pat, sizeof pat, "%s\\*", dir);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        *count = 0;
        return NULL;
    }
    do {
        const char *nm = fd.cFileName;
        int isdir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    DIR *d = opendir(dir);
    struct dirent *de;
    if (!d) {
        *count = 0;
        return NULL;
    }
    while ((de = readdir(d)) != NULL) {
        const char *nm = de->d_name;
        char full[1024];
        struct stat sb;
        int isdir;
        snprintf(full, sizeof full, "%s/%s", dir, nm);
        isdir = stat(full, &sb) == 0 && S_ISDIR(sb.st_mode);
#endif
        if (!strcmp(nm, ".") || !strcmp(nm, ".."))
            continue;
        if (n == cap) {
            char **nn = (char **)realloc(names, sizeof(char *) * (size_t)(cap = cap ? cap * 2 : 64));
            if (!nn)
                break;
            names = nn;
        }
        names[n] = (char *)malloc(strlen(nm) + 2);
        if (!names[n])
            break;
        names[n][0] = isdir ? 'd' : 'f';
        strcpy(names[n] + 1, nm);
        n++;
#ifdef _WIN32
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    }
    closedir(d);
#endif
    if (names)
        qsort(names, (size_t)n, sizeof(char *), cmp_name);
    *count = n;
    return names;
}

static int ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y)
            return 0;
    }
    return *a == *b;
}

static void walk_dir(Walk *w, const char *dir, int depth)
{
    char **names;
    int n, i;
    const char *objs = NULL, *tex = NULL;

    if (depth > 8 || w->stop)
        return;
    names = list_dir(dir, &n);
    for (i = 0; i < n; i++) {
        if (names[i][0] != 'f')
            continue;
        if (ieq(names[i] + 1, "OBJECTS.PS2"))
            objs = names[i] + 1;
        else if (ieq(names[i] + 1, "TEXTURES.PS2"))
            tex = names[i] + 1;
    }
    if (objs && tex) {
        char po[1024], pt[1024];
        size_t on, tn;
        unsigned char *ob, *tb;
        const char *rel = strlen(dir) > w->root_len ? dir + w->root_len + 1 : "";
        snprintf(po, sizeof po, "%s/%s", dir, objs);
        snprintf(pt, sizeof pt, "%s/%s", dir, tex);
        ob = read_all(po, &on);
        tb = read_all(pt, &tn);
        if (ob && tb && tp_disc_model(ob, on, tb, tn, walk_cb, w, rel) >= 0)
            w->models++;
        free(ob);
        free(tb);
    }
    for (i = 0; i < n && !w->stop; i++) {
        if (names[i][0] == 'd') {
            char sub[1024];
            snprintf(sub, sizeof sub, "%s/%s", dir, names[i] + 1);
            walk_dir(w, sub, depth + 1);
        }
    }
    for (i = 0; i < n; i++)
        free(names[i]);
    free(names);
}

int tp_disc_walk(const char *disc_dir, TpDiscFn fn, void *u)
{
    Walk w;

    memset(&w, 0, sizeof w);
    w.fn = fn;
    w.u = u;
    w.root_len = strlen(disc_dir);
    walk_dir(&w, disc_dir, 0);
    free(w.seen);
    return w.models ? w.found : -1;
}
