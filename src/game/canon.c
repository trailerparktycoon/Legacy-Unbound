/* Canonical game images (docs/livecopy.md): the game's state at a gameplay
 * frame's end as bytes that don't depend on the build, so the same state
 * gives the same image on pc64 (MSVC), Linux (gcc) and the rest, and an
 * image from one build can be put into another.
 *
 * A snapshot (netstate.c) is raw memory: the game's .data and .bss, the
 * used part of its memory pool and the host blocks it writes in play. An
 * image holds the same bytes, rearranged:
 *
 *   - the globals one by one, in the order of their names, from the table
 *     the build writes beside the program (tools/scripts/canon_syms.py,
 *     gdl.canon), each padded to 8 bytes;
 *   - the pool's used bottom and its AllocHiMem top, then the host blocks;
 *   - every 8-byte word that points into the pool, a global, a host block,
 *     a function or other named data as a tagged reference (an offset into
 *     the pool or a block, or an entry in the image's list of the names it
 *     refers to, with an offset), and every other word that looks like a
 *     pointer (the renderer's, the mixer's, SDL's, the C runtime's heap) as
 *     a "local" tag with no value: an image's user keeps its own there.
 *
 * The bytes a snapshot leaves out or doesn't compare (netstate.c's holes)
 * are zero. gdl_canon_restore puts an image back, the references moved to
 * this process's addresses.
 *
 *   GDL_CANON_DUMP=every:N:<dir>  write the image every N gameplay frames
 *                                 as <dir>/canon-<frame>.bin, and the
 *                                 index (each global's name, offset and
 *                                 size) as <dir>/canon.idx (game memory:
 *                                 keep it under scratch/, never commit or
 *                                 upload it)
 *   GDL_CANON_DIGEST=F:<file>     at gameplay frame F, the digest a joiner
 *                                 sends; every:N[@F]:<dir> writes one each
 *                                 N frames (from F) as <dir>/d-<frame>.dig
 *                                 (tools/scripts/xplat_diff.py)
 *   GDL_CANON_ROUNDTRIP=F         at gameplay frame F: make the image,
 *                                 scribble over everything it covers, put
 *                                 the image back and check the memory is as
 *                                 it was (the run goes on, so its state
 *                                 hashes can be compared with a plain run's)
 *   GDL_CANON_TABLE=<file>        the symbol table (default: gdl.canon
 *                                 beside the program, else the one built
 *                                 into it: table_path)
 *
 * Off (the default) the hook returns at once. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <malloc/malloc.h>
#include <unistd.h>
#elif defined(__linux__)
#include <link.h> /* dl_iterate_phdr: _GNU_SOURCE from src/game/CMakeLists.txt */
#include <unistd.h>
#endif

#include "gdl_canon.h"
#include "gdl_netstate.h"

int gdl_host_targets(uintptr_t **out); /* src/platform/xdk/xdk_mem.c */

extern int *lbl_00B89168;          /* the pool's base (ml_mem.c) */
extern int lbl_00B891A0;           /* bytes AllocMem has handed out */
extern int MEM_BYTES;              /* the pool's size less AllocHiMem's part */
extern unsigned int himem_alloced; /* AllocHiMem's part, at the top */
extern int lbl_00BCDF8C;           /* main.c's main_state: 9 in play */

void gdl_netstate_mask(unsigned char *buf, uintptr_t at, size_t len);
int gdl_netstate_hole_list(uintptr_t *a, size_t *n, int max);
void gdl_netstate_put_at(void *dst, const void *src, size_t len, const uintptr_t *ha, const size_t *hn, int nh);

/* The holes, taken once before a restore or a scribble writes anything. */
#define MAX_HOLES 128
static uintptr_t hole_a[MAX_HOLES];
static size_t hole_n[MAX_HOLES];
static int nholes;

static void take_holes(void)
{
    nholes = gdl_netstate_hole_list(hole_a, hole_n, MAX_HOLES);
}

static void put_game(void *dst, const void *src, size_t len)
{
    gdl_netstate_put_at(dst, src, len, hole_a, hole_n, nholes);
}
void gdl_netstate_keep(int put);
/* datafill.c's shadow of the Xbox image, for data no symbol covers (string
 * literals, unnamed tables), at their Xbox addresses. Weak where a build
 * has no datafill (the data built in). */
#if defined(__GNUC__) || defined(__clang__)
void gdl_datafill_shadow(const unsigned char **base, size_t *len) __attribute__((weak));
void gdl_datafill_word_slots(void (*f)(unsigned char *at, size_t len, void *arg), void *arg)
    __attribute__((weak));
#else
/* MSVC: these stand-ins where datafill.c isn't linked. */
void gdl_datafill_shadow(const unsigned char **base, size_t *len);
void gdl_canon_no_shadow(const unsigned char **base, size_t *len)
{
    *base = NULL;
    *len = 0;
}
#pragma comment(linker, "/alternatename:gdl_datafill_shadow=gdl_canon_no_shadow")
void gdl_datafill_word_slots(void (*f)(unsigned char *at, size_t len, void *arg), void *arg);
void gdl_canon_no_word_slots(void (*f)(unsigned char *at, size_t len, void *arg), void *arg)
{
    (void)f;
    (void)arg;
}
#pragma comment(linker, "/alternatename:gdl_datafill_word_slots=gdl_canon_no_word_slots")
#endif

/* The table's anchor: its address here against the table's gives the
 * distance the program was loaded at (ASLR). A body of its own, so no
 * linker folds it into another function. */
static volatile int anchor_calls;
void gdl_canon_anchor(void)
{
    anchor_calls++;
}

/* ---- The table ------------------------------------------------------- */

typedef struct {
    char *key;
    uintptr_t addr;
    size_t size;
    char cls; /* D, B, F, R */
} Sym;

static Sym *gl, *fn, *ot; /* globals (key order), functions, other data (address order) */
static int ngl, nfn, notr;
static Sym **gl_addr;     /* the globals in address order */
static Sym **fn_key, **ot_key; /* functions and other data in key order */
static int table_state;   /* 0 not read, 1 read, -1 none */

static char *canon_strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = (char *)malloc(n);
    if (p)
        memcpy(p, s, n);
    return p;
}

static int by_key(const void *a, const void *b)
{
    return strcmp(((const Sym *)a)->key, ((const Sym *)b)->key);
}

static int by_key_p(const void *a, const void *b)
{
    return strcmp((*(Sym *const *)a)->key, (*(Sym *const *)b)->key);
}

static int by_addr(const void *a, const void *b)
{
    uintptr_t x = ((const Sym *)a)->addr, y = ((const Sym *)b)->addr;
    return x < y ? -1 : x > y;
}

static int by_addr_p(const void *a, const void *b)
{
    uintptr_t x = (*(Sym *const *)a)->addr, y = (*(Sym *const *)b)->addr;
    return x < y ? -1 : x > y;
}

/* Where the symbol table is, in this order: GDL_CANON_TABLE; gdl.canon
 * beside the program; on the Mac, the app's Contents/Resources (codesign
 * takes any file in Contents/MacOS for code); the table built into the
 * program itself on Windows and Linux (tools/scripts/canon_embed.py
 * appends it after the program's last byte, outside the loaded image, so
 * the 0.9.7 updaters' fixed file lists carry it); the NRO's romfs on the
 * Switch (its updater swaps gdl.nro alone). table_path gives the file to
 * try (NULL on the Switch without GDL_CANON_TABLE), table_bytes the rest.
 * own_path: this program's path, NULL where it can't be read. */
static char *own_path(void)
{
    char exe[4096];
    size_t n = 0;
#ifdef _WIN32
    n = GetModuleFileNameA(NULL, exe, sizeof exe - 16);
    if (n >= sizeof exe - 16)
        n = 0;
#elif defined(__APPLE__)
    {
        uint32_t sz = sizeof exe - 16;
        n = _NSGetExecutablePath(exe, &sz) == 0 ? strlen(exe) : 0;
    }
#elif defined(__linux__) && !defined(__SWITCH__)
    {
        ssize_t r = readlink("/proc/self/exe", exe, sizeof exe - 16);
        n = r > 0 ? (size_t)r : 0;
    }
#endif
    if (!n)
        return NULL;
    exe[n] = 0;
    return canon_strdup(exe);
}

static char *table_path(void)
{
    const char *e = getenv("GDL_CANON_TABLE");
    char *exe, *slash, *out;

    if (e && *e)
        return canon_strdup(e);
#ifdef __SWITCH__
    (void)exe;
    (void)slash;
    (void)out;
    return NULL;
#else
    exe = own_path();
    if (!exe)
        return NULL;
    slash = strrchr(exe, '/');
#ifdef _WIN32
    if (!slash || strrchr(exe, '\\') > slash)
        slash = strrchr(exe, '\\');
#endif
    if (!slash) {
        free(exe);
        return NULL;
    }
    out = (char *)malloc((size_t)(slash + 1 - exe) + 32);
    if (!out) {
        free(exe);
        return NULL;
    }
    memcpy(out, exe, (size_t)(slash + 1 - exe));
    strcpy(out + (slash + 1 - exe), "gdl.canon");
#ifdef __APPLE__
    {
        FILE *t = fopen(out, "r");
        if (t)
            fclose(t);
        else
            snprintf(out + (slash + 1 - exe), 32, "../Resources/gdl.canon");
    }
#endif
    free(exe);
    return out;
#endif
}

static unsigned char *read_all(FILE *f, long off, size_t n)
{
    unsigned char *b = (unsigned char *)malloc(n + 1);
    if (!b)
        return NULL;
    if (fseek(f, off, SEEK_SET) != 0 || fread(b, 1, n, f) != n) {
        free(b);
        return NULL;
    }
    b[n] = 0;
    return b;
}

static uint32_t crc32_of(const unsigned char *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

/* The table canon_embed.py appended to this program: the table's bytes,
 * then a 24-byte trailer, "GDLCANON", its length (64 bits), its CRC-32 and
 * the trailer's version 1, little-endian. NULL when there is none. */
static unsigned char *embedded_table(size_t *len)
{
#if defined(__SWITCH__) || defined(__APPLE__) || defined(__ANDROID__)
    (void)len;
    return NULL;
#else
    unsigned char t[24], *b = NULL;
    uint64_t n = 0;
    uint32_t crc, ver;
    long size;
    FILE *f;
#ifdef _WIN32
    wchar_t w[4096];
    DWORD wn = GetModuleFileNameW(NULL, w, sizeof w / sizeof w[0]);
    f = wn && wn < sizeof w / sizeof w[0] ? _wfopen(w, L"rb") : NULL;
#else
    f = fopen("/proc/self/exe", "rb");
#endif
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 24 && fseek(f, size - 24, SEEK_SET) == 0 &&
        fread(t, 1, 24, f) == 24 && !memcmp(t, "GDLCANON", 8)) {
        memcpy(&n, t + 8, 8);
        memcpy(&crc, t + 16, 4);
        memcpy(&ver, t + 20, 4);
        if (ver == 1 && n && n <= (uint64_t)(size - 24) && (b = read_all(f, size - 24 - (long)n, (size_t)n))) {
            if (crc32_of(b, (size_t)n) != crc) {
                printf("gdl: canon: the table built into this program is damaged (CRC); not used\n");
                free(b);
                b = NULL;
            } else {
                *len = (size_t)n;
            }
        }
    }
    fclose(f);
    return b;
#endif
}

/* The table's bytes (NUL-ended) into *len, and a label for the log: step 0
 * the file by table_path, step 1 the built-in table (Windows, Linux) or the
 * romfs's (the Switch). NULL when there is none, *label still set. */
static unsigned char *table_bytes(int step, size_t *len, char **label)
{
    char *path = step == 0 ? table_path() : NULL;
    FILE *f = path ? fopen(path, "rb") : NULL;
    unsigned char *b = NULL;
    long size;

    *label = path;
    if (step == 0) {
        if (f) {
            if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0)
                b = read_all(f, 0, (size_t)size), *len = (size_t)size;
            fclose(f);
        }
        return b;
    }
#ifdef __SWITCH__
    *label = canon_strdup("romfs:/gdl.canon");
    if ((f = fopen(*label, "rb")) != NULL) {
        if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0)
            b = read_all(f, 0, (size_t)size), *len = (size_t)size;
        fclose(f);
    }
    return b;
#else
    if ((b = embedded_table(len)) != NULL) {
        char *exe = own_path();
        size_t n = (exe ? strlen(exe) : 1) + 32;
        *label = (char *)malloc(n);
        if (*label)
            snprintf(*label, n, "%s (built in)", exe ? exe : "?");
        free(exe);
    }
    return b;
#endif
}

/* fgets over a NUL-ended buffer. */
static int next_line(const unsigned char *b, size_t len, size_t *pos, char *line, size_t cap)
{
    size_t k = 0;
    if (*pos >= len)
        return 0;
    while (*pos < len && k + 1 < cap) {
        char c = (char)b[(*pos)++];
        line[k++] = c;
        if (c == '\n')
            break;
    }
    line[k] = 0;
    return 1;
}

/* The build id this program carries, which canon_syms.py writes into the
 * table ("build <hex>"): a PE's CodeView PDB GUID and age, an ELF's GNU
 * build-id note (of the module holding the game, so an Android .so's), the
 * NRO header's copy of it on the Switch. 0 bytes if it can't be read, and
 * then no table is used. */
#if defined(__linux__) && !defined(__SWITCH__)
typedef struct {
    unsigned char *id;
    size_t len;
} BuildId;

static int id_phdr(struct dl_phdr_info *info, size_t size, void *data)
{
    BuildId *b = (BuildId *)data;
    uintptr_t me = (uintptr_t)&gdl_canon_anchor;
    int mine = 0;
    (void)size;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        uintptr_t lo = (uintptr_t)(info->dlpi_addr + ph->p_vaddr);
        if (ph->p_type == PT_LOAD && me >= lo && me < lo + ph->p_memsz)
            mine = 1;
    }
    if (!mine)
        return 0;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        const unsigned char *p, *end;
        if (ph->p_type != PT_NOTE)
            continue;
        p = (const unsigned char *)(info->dlpi_addr + ph->p_vaddr);
        end = p + ph->p_memsz;
        while (p + 12 <= end) {
            uint32_t nsz, dsz, typ;
            memcpy(&nsz, p, 4);
            memcpy(&dsz, p + 4, 4);
            memcpy(&typ, p + 8, 4);
            const unsigned char *desc = p + 12 + ((nsz + 3) & ~3u);
            if (typ == 3 && nsz == 4 && !memcmp(p + 12, "GNU", 4) && desc + dsz <= end && dsz <= 64) {
                memcpy(b->id, desc, dsz);
                b->len = dsz;
                return 1;
            }
            p = desc + ((dsz + 3) & ~3u);
        }
    }
    return 1;
}
#endif

#ifdef __SWITCH__
/* The module's start, where its code begins (libnx's switch.ld puts the
 * NRO header there). switch.ld's __start__ is absolute 0, never relocated,
 * so the code region holding a function of ours is asked for instead, as
 * nx_crash.c does. */
#include <switch.h>
static uintptr_t nx_module_base(void)
{
    MemoryInfo mi;
    u32 pi;
    return R_SUCCEEDED(svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&gdl_canon_anchor)) ? (uintptr_t)mi.addr : 0;
}
#endif

#ifdef __APPLE__
static const struct mach_header_64 *own_image(intptr_t *slide);
#endif

static size_t own_build_id(unsigned char id[64])
{
#ifdef _WIN32
    unsigned char *base = (unsigned char *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    IMAGE_DEBUG_DIRECTORY *dbg = (IMAGE_DEBUG_DIRECTORY *)(base + dd->VirtualAddress);
    for (unsigned i = 0; dd->VirtualAddress && i < dd->Size / sizeof *dbg; i++)
        if (dbg[i].Type == IMAGE_DEBUG_TYPE_CODEVIEW && dbg[i].AddressOfRawData &&
            !memcmp(base + dbg[i].AddressOfRawData, "RSDS", 4)) {
            memcpy(id, base + dbg[i].AddressOfRawData + 4, 20); /* GUID, then age */
            return 20;
        }
    return 0;
#elif defined(__SWITCH__)
    /* elf2nro copies the note's bytes to 0x40 of the NRO header, which
     * follows the module's first 0x10 bytes, and pads the 32 with zeros. */
    const unsigned char *nro = (const unsigned char *)nx_module_base();
    if (!nro || memcmp(nro + 0x10, "NRO0", 4) != 0)
        return 0;
    memcpy(id, nro + 0x40, 32);
    return 32;
#elif defined(__linux__)
    BuildId b = {id, 0};
    dl_iterate_phdr(id_phdr, &b);
    return b.len;
#elif defined(__APPLE__)
    intptr_t slide;
    const struct mach_header_64 *mh = own_image(&slide);
    const struct load_command *lc = mh ? (const struct load_command *)(mh + 1) : NULL;
    for (uint32_t k = 0; mh && k < mh->ncmds; k++, lc = (const struct load_command *)((const char *)lc + lc->cmdsize))
        if (lc->cmd == LC_UUID) {
            memcpy(id, ((const struct uuid_command *)lc)->uuid, 16);
            return 16;
        }
    return 0;
#else
    (void)id;
    return 0;
#endif
}

/* The table's "build <hex>" is this program's: the same bytes, and any
 * more of ours zeros (the NRO header's padding). */
static int build_matches(const char *hex, const unsigned char *id, size_t len)
{
    size_t n = strlen(hex) / 2, i;
    if (!n || n > len || strspn(hex, "0123456789abcdef") != 2 * n)
        return 0;
    for (i = 0; i < len; i++) {
        unsigned v = 0;
        if (i < n && sscanf(hex + 2 * i, "%2x", &v) != 1)
            return 0;
        if (id[i] != (i < n ? v : 0))
            return 0;
    }
    return 1;
}

/* A table's key as the shipped table has it: 16 hex digits of the name's
 * 64-bit FNV-1a hash (canon_syms.py). A key read from the build folder's
 * table with names (gdl.canon.names) is hashed here, so both give the same
 * images. */
static const char *key_hashed(const char *key)
{
    static char hex[17];
    uint64_t h = 0xcbf29ce484222325ull;
    if (strlen(key) == 16 && strspn(key, "0123456789abcdef") == 16)
        return key;
    for (const unsigned char *p = (const unsigned char *)key; *p; p++)
        h = (h ^ *p) * 0x100000001b3ull;
    snprintf(hex, sizeof hex, "%016llx", (unsigned long long)h);
    return hex;
}

static int load_table(void)
{
    char *path, line[1024], build[130];
    unsigned char id[64], *tb;
    size_t idlen, tlen = 0, pos = 0;
    unsigned long long anchor = 0;
    intptr_t slide;
    int cap[3] = {0, 0, 0};

    if (table_state)
        return table_state > 0;
    table_state = -1;
    idlen = own_build_id(id);
    /* The file first, then the built-in table: a gdl.canon an earlier
     * version left beside the program (the 0.9.7 updaters keep files they
     * don't know) is for another build, so the program's own is taken. Only
     * GDL_CANON_TABLE stops at its file. */
    for (int step = 0;; step++) {
        const char *env = getenv("GDL_CANON_TABLE");
        if (step > 1 || (step == 1 && env && *env)) {
            printf("gdl: canon: no symbol table for this build; a build with debug symbols writes it\n");
            return 0;
        }
        tb = table_bytes(step, &tlen, &path);
        pos = 0;
        if (!tb) {
            if (path)
                printf("gdl: canon: no symbol table at %s\n", path);
            free(path);
            continue;
        }
        if (!next_line(tb, tlen, &pos, line, sizeof line) || strncmp(line, "canon 2", 7) != 0 ||
            !next_line(tb, tlen, &pos, line, sizeof line) || sscanf(line, "anchor %llx", &anchor) != 1 ||
            !next_line(tb, tlen, &pos, line, sizeof line) || sscanf(line, "build %129s", build) != 1) {
            printf("gdl: canon: %s isn't a canon 2 table\n", path);
            free(tb);
            free(path);
            continue;
        }
        if (!build_matches(build, id, idlen)) {
            /* A table from another build would map names to the wrong
             * places: no live copy with it, a split regroups. */
            printf("gdl: canon: %s is for another build (%s, this is ", path, build);
            for (size_t i = 0; i < idlen; i++)
                printf("%02x", id[i]);
            printf("%s); not used\n", idlen ? "" : "unknown");
            free(tb);
            free(path);
            continue;
        }
        break;
    }
    slide = (intptr_t)((uintptr_t)&gdl_canon_anchor - (uintptr_t)anchor);
    while (next_line(tb, tlen, &pos, line, sizeof line)) {
        char cls, key[900];
        unsigned long long addr, size;
        Sym **arr;
        int *n, k;
        if (sscanf(line, "%c %llx %llu %899s", &cls, &addr, &size, key) != 4)
            continue;
        if (cls == 'D' || cls == 'B')
            arr = &gl, n = &ngl, k = 0;
        else if (cls == 'F')
            arr = &fn, n = &nfn, k = 1;
        else if (cls == 'R')
            arr = &ot, n = &notr, k = 2;
        else
            continue;
        if (*n == cap[k]) {
            cap[k] = cap[k] ? cap[k] * 2 : 4096;
            *arr = (Sym *)realloc(*arr, sizeof(Sym) * (size_t)cap[k]);
        }
        (*arr)[*n].key = canon_strdup(key_hashed(key));
        (*arr)[*n].addr = (uintptr_t)addr + (uintptr_t)slide;
        (*arr)[*n].size = (size_t)size;
        (*arr)[*n].cls = cls;
        (*n)++;
    }
    free(tb);
    qsort(gl, (size_t)ngl, sizeof(Sym), by_key);
    qsort(fn, (size_t)nfn, sizeof(Sym), by_addr);
    qsort(ot, (size_t)notr, sizeof(Sym), by_addr);
    gl_addr = (Sym **)malloc(sizeof(Sym *) * (size_t)(ngl + 1));
    fn_key = (Sym **)malloc(sizeof(Sym *) * (size_t)(nfn + 1));
    ot_key = (Sym **)malloc(sizeof(Sym *) * (size_t)(notr + 1));
    for (int i = 0; i < ngl; i++)
        gl_addr[i] = &gl[i];
    for (int i = 0; i < nfn; i++)
        fn_key[i] = &fn[i];
    for (int i = 0; i < notr; i++)
        ot_key[i] = &ot[i];
    qsort(gl_addr, (size_t)ngl, sizeof(Sym *), by_addr_p);
    qsort(fn_key, (size_t)nfn, sizeof(Sym *), by_key_p);
    qsort(ot_key, (size_t)notr, sizeof(Sym *), by_key_p);
    printf("gdl: canon: %s: %d globals, %d functions, %d other\n", path, ngl, nfn, notr);
    free(path);
    table_state = 1;
    return 1;
}

/* The symbol of an address-ordered array that holds a, or ends at it and
 * no other starts there; NULL for none. */
static Sym *holder(Sym **p, Sym *v, int n, uintptr_t a, int any_after)
{
    int lo = 0, hi = n - 1, best = -1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        uintptr_t s = p ? p[m]->addr : v[m].addr;
        if (s <= a) {
            best = m;
            lo = m + 1;
        } else {
            hi = m - 1;
        }
    }
    if (best < 0)
        return NULL;
    {
        Sym *s = p ? p[best] : &v[best];
        if (any_after || a < s->addr + s->size || (a == s->addr + s->size && s->size))
            return s;
    }
    return NULL;
}

static Sym *by_name(Sym **p, Sym *v, int n, const char *key)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        Sym *s = p ? p[m] : &v[m];
        int c = strcmp(s->key, key);
        if (!c)
            return s;
        if (c < 0)
            lo = m + 1;
        else
            hi = m - 1;
    }
    return NULL;
}

/* ---- The image -------------------------------------------------------- */

#define MAGIC "GDLCANON"
/* 2: each part starts on a 4 KB page of the image (PAGE), so a live copy's
 * page hashes (net.c) still find a part whose place moved by whole pages
 * (a pool longer on one console than the other). */
#define VERSION 2
#define PAGE 4096
enum { T_POOL = 1, T_REF = 2, T_XBOX = 3, T_HOST = 5, T_LOCAL = 6 };
#define TAG(t, i, o) (((uint64_t)(t) << 60) | ((uint64_t)(i) << 32) | (uint64_t)(o))

typedef struct {
    char magic[8];
    uint32_t version, nglobals;
    uint64_t frame;
    uint64_t keys_off, body_off, pool_off, pool_len, pool_hi_len, host_off;
    uint32_t nhost, nrefs;
    uint64_t refs_off, bits_off, total;
} Header;

typedef struct {
    unsigned char *p;
    size_t len, cap;
} Buf;

static void put(Buf *b, const void *src, size_t n)
{
    if (b->len + n > b->cap) {
        size_t c = b->cap ? b->cap : 1 << 20;
        while (c < b->len + n)
            c *= 2;
        b->p = (unsigned char *)realloc(b->p, c);
        b->cap = c;
    }
    if (src)
        memcpy(b->p + b->len, src, n);
    else
        memset(b->p + b->len, 0, n);
    b->len += n;
}

static void pad8(Buf *b)
{
    while (b->len & 7)
        put(b, NULL, 1);
}

/* Zeros until base + the length is a multiple of PAGE. */
static void pad_page(Buf *b, size_t base)
{
    while ((base + b->len) % PAGE)
        put(b, NULL, 1);
}

static void xbox_shadow(uintptr_t *base, size_t *len)
{
    const unsigned char *b = NULL;
    *len = 0;
#if defined(__GNUC__) || defined(__clang__)
    if (gdl_datafill_shadow)
#endif
        gdl_datafill_shadow(&b, len);
    *base = (uintptr_t)b;
}

/* What one image's making found, for the log. */
static struct {
    unsigned long long pool, xbox, ref_g, ref_f, ref_r, ref_s, host, local, local_img;
    unsigned long long not_f, not_r, not_s, not_g; /* words in the program that are data by the exact rules */
} st;

/* The live regions, masked copies of them, and the referenced names. */
typedef struct {
    GdlNetRegion r[GDL_NET_MAX_REGIONS];
    unsigned char *copy[GDL_NET_MAX_REGIONS];
    int n;
    uintptr_t pool;
    size_t pool_size;
    struct Ref {
        char cls;          /* D (a global), F, R, or S (an unnamed string, by its text) */
        const char *key;
        Sym *sym;
    } *refs;
    int nrefs, refcap;
    uintptr_t img_lo, img_hi, code_lo, code_hi;
    uintptr_t xbox;
    size_t xbox_len;
    int in_pool; /* put_words: the words are the pool's */
} Scan;

#ifdef __SWITCH__
/* libnx's switch.ld */
extern char __end__[], __rodata_start[], __relro_start[];
#elif !defined(_WIN32) && !defined(__APPLE__) && !defined(__ANDROID__)
extern char __executable_start[] __attribute__((weak));
extern char _end[] __attribute__((weak));
#endif

#ifdef __APPLE__
/* The Mach-O image holding the table's anchor (the game's executable), and
 * the distance it was loaded at. */
static const struct mach_header_64 *own_image(intptr_t *slide)
{
    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        const struct mach_header_64 *mh = (const struct mach_header_64 *)_dyld_get_image_header(i);
        const struct load_command *lc = (const struct load_command *)(mh + 1);
        intptr_t sl = _dyld_get_image_vmaddr_slide(i);
        for (uint32_t k = 0; k < mh->ncmds; k++, lc = (const struct load_command *)((const char *)lc + lc->cmdsize)) {
            const struct segment_command_64 *sg = (const struct segment_command_64 *)lc;
            uintptr_t a = (uintptr_t)&gdl_canon_anchor;
            if (lc->cmd == LC_SEGMENT_64 && a >= sg->vmaddr + (uintptr_t)sl && a < sg->vmaddr + (uintptr_t)sl + sg->vmsize) {
                *slide = sl;
                return mh;
            }
        }
    }
    return NULL;
}

/* f(lo, hi) for each of the image's segments (not __PAGEZERO or
 * __LINKEDIT), or with sections, each section that isn't code in __TEXT
 * (string literals, constant tables). */
static void each_segment(int ro_sections, void (*f)(uintptr_t lo, uintptr_t hi, void *arg), void *arg)
{
    intptr_t slide = 0;
    const struct mach_header_64 *mh = own_image(&slide);
    const struct load_command *lc;
    if (!mh)
        return;
    lc = (const struct load_command *)(mh + 1);
    for (uint32_t k = 0; k < mh->ncmds; k++, lc = (const struct load_command *)((const char *)lc + lc->cmdsize)) {
        const struct segment_command_64 *sg = (const struct segment_command_64 *)lc;
        if (lc->cmd != LC_SEGMENT_64 || !sg->vmsize || !strcmp(sg->segname, SEG_PAGEZERO) ||
            !strcmp(sg->segname, SEG_LINKEDIT))
            continue;
        if (!ro_sections) {
            f(sg->vmaddr + (uintptr_t)slide, sg->vmaddr + (uintptr_t)slide + sg->vmsize, arg);
        } else if (!strcmp(sg->segname, SEG_TEXT)) {
            const struct section_64 *sc = (const struct section_64 *)(sg + 1);
            for (uint32_t j = 0; j < sg->nsects; j++, sc++)
                if (!(sc->flags & (S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS)))
                    f(sc->addr + (uintptr_t)slide, sc->addr + (uintptr_t)slide + sc->size, arg);
        }
    }
}

static void widen(uintptr_t lo, uintptr_t hi, void *arg)
{
    uintptr_t *b = (uintptr_t *)arg;
    if (!b[0] || lo < b[0])
        b[0] = lo;
    if (hi > b[1])
        b[1] = hi;
}
#endif

#if defined(__linux__) && !defined(__SWITCH__)
/* The ELF object holding the table's anchor: the executable on Linux,
 * libmain.so on Android (whose dl_iterate_phdr lists app_process first). */
static int own_object(const struct dl_phdr_info *info)
{
    uintptr_t a = (uintptr_t)&gdl_canon_anchor;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        if (ph->p_type == PT_LOAD && a >= info->dlpi_addr + ph->p_vaddr &&
            a < info->dlpi_addr + ph->p_vaddr + ph->p_memsz)
            return 1;
    }
    return 0;
}
#endif

#ifdef __ANDROID__
static int load_bounds(struct dl_phdr_info *info, size_t size, void *data)
{
    uintptr_t *b = (uintptr_t *)data;
    (void)size;
    if (!own_object(info))
        return 0;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        if (ph->p_type == PT_LOAD) {
            uintptr_t lo = (uintptr_t)(info->dlpi_addr + ph->p_vaddr), hi = lo + ph->p_memsz;
            if (!b[0] || lo < b[0])
                b[0] = lo;
            if (hi > b[1])
                b[1] = hi;
        }
    }
    return 1;
}
#endif

static void image_bounds(uintptr_t *lo, uintptr_t *hi, uintptr_t *clo, uintptr_t *chi)
{
    /* From the table itself: every function and every named datum lies
     * inside the program; the code is where the functions are. */
    *clo = nfn ? fn[0].addr : 0;
    *chi = nfn ? fn[nfn - 1].addr + 1 : 0;
    *lo = *clo;
    *hi = *chi;
    if (notr && ot[0].addr < *lo)
        *lo = ot[0].addr;
    if (notr && ot[notr - 1].addr + ot[notr - 1].size > *hi)
        *hi = ot[notr - 1].addr + ot[notr - 1].size;
    if (ngl && gl_addr[0]->addr < *lo)
        *lo = gl_addr[0]->addr;
    if (ngl && gl_addr[ngl - 1]->addr + gl_addr[ngl - 1]->size > *hi)
        *hi = gl_addr[ngl - 1]->addr + gl_addr[ngl - 1]->size;
    /* The whole program where the platform says, unnamed string literals
     * included. */
#ifdef _WIN32
    {
        unsigned char *base = (unsigned char *)GetModuleHandleA(NULL);
        IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
        *lo = (uintptr_t)base;
        *hi = (uintptr_t)base + nt->OptionalHeader.SizeOfImage;
    }
#elif defined(__SWITCH__)
    *lo = nx_module_base();
    *hi = (uintptr_t)__end__;
#elif defined(__APPLE__) || defined(__ANDROID__)
    {
        uintptr_t b[2] = {0, 0};
#ifdef __APPLE__
        each_segment(0, widen, b);
#else
        dl_iterate_phdr(load_bounds, b);
#endif
        if (b[0]) {
            *lo = b[0];
            *hi = b[1];
        }
    }
#else
    if (__executable_start && _end) {
        *lo = (uintptr_t)__executable_start;
        *hi = (uintptr_t)_end;
    }
#endif
}

/* The index of a name (sym) or an unnamed string (str) in the image's
 * list, added when first met. */
static uint32_t ref_index(Scan *s, Sym *sym, const char *str)
{
    for (int i = s->nrefs - 1; i >= 0; i--)
        if (sym ? s->refs[i].sym == sym : !s->refs[i].sym && !strcmp(s->refs[i].key, str))
            return (uint32_t)i;
    if (s->nrefs == s->refcap) {
        s->refcap = s->refcap ? s->refcap * 2 : 1024;
        s->refs = (struct Ref *)realloc(s->refs, sizeof(*s->refs) * (size_t)s->refcap);
    }
    s->refs[s->nrefs].sym = sym;
    s->refs[s->nrefs].key = sym ? sym->key : str;
    s->refs[s->nrefs].cls = sym ? (sym->cls == 'B' ? 'D' : sym->cls) : 'S';
    return (uint32_t)s->nrefs++;
}

/* The program's read-only data (PE .rdata, the ELF's read-only PT_LOAD
 * segments, Mach-O __TEXT's sections that aren't code), where string
 * literals live. */
#define MAX_RO 32
static uintptr_t ro_lo[MAX_RO], ro_hi[MAX_RO];
static int nro = -1;

#ifdef __linux__
static int ro_phdr(struct dl_phdr_info *info, size_t size, void *data)
{
    (void)size;
    (void)data;
    if (!own_object(info))
        return 0;
    for (int i = 0; i < info->dlpi_phnum && nro < MAX_RO; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        if (ph->p_type == PT_LOAD && !(ph->p_flags & PF_W) && !(ph->p_flags & PF_X)) {
            ro_lo[nro] = (uintptr_t)(info->dlpi_addr + ph->p_vaddr);
            ro_hi[nro] = ro_lo[nro] + ph->p_memsz;
            nro++;
        }
    }
    return 1;
}
#endif

#ifdef __APPLE__
static void ro_add(uintptr_t lo, uintptr_t hi, void *arg)
{
    (void)arg;
    if (nro < MAX_RO) {
        ro_lo[nro] = lo;
        ro_hi[nro] = hi;
        nro++;
    }
}
#endif

static int readonly(uintptr_t p)
{
    if (nro < 0) {
        nro = 0;
#ifdef _WIN32
        {
            unsigned char *base = (unsigned char *)GetModuleHandleA(NULL);
            IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
            IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections && nro < MAX_RO; i++, sec++)
                if (!memcmp(sec->Name, ".rdata", 6)) {
                    ro_lo[nro] = (uintptr_t)base + sec->VirtualAddress;
                    ro_hi[nro] = ro_lo[nro] + sec->Misc.VirtualSize;
                    nro++;
                }
        }
#elif defined(__APPLE__)
        each_segment(1, ro_add, NULL);
#elif defined(__SWITCH__)
        ro_lo[0] = (uintptr_t)__rodata_start; /* .rodata to the RELRO, as an ELF's read-only PT_LOAD */
        ro_hi[0] = (uintptr_t)__relro_start;
        nro = 1;
#elif defined(__linux__)
        dl_iterate_phdr(ro_phdr, NULL);
#endif
    }
    for (int i = 0; i < nro; i++)
        if (p >= ro_lo[i] && p < ro_hi[i])
            return 1;
    return 0;
}

/* The text at p when p holds a short NUL-terminated printable string (a
 * string literal in the program), else NULL. */
static const char *literal(uintptr_t p, uintptr_t hi)
{
    const unsigned char *c = (const unsigned char *)p;
    size_t n = 0;
    while (p + n < hi && n < 512 && c[n] && (c[n] >= 0x20 || c[n] == '\n' || c[n] == '\t') && c[n] < 0x7F)
        n++;
    return p + n < hi && n < 512 && !c[n] ? (const char *)c : NULL;
}

#if defined(__ANDROID__) || defined(__APPLE__)
/* malloc's mappings below 1 TB, read when each image starts: Android's (a
 * 39-bit address space puts every heap there), from /proc/self/maps; on
 * the Mac (its malloc keeps a heap range of its own a few GB up) the
 * blocks malloc handed out. */
#define MAX_MAPS 262144
static uintptr_t map_lo[MAX_MAPS], map_hi[MAX_MAPS];
static int nmaps;

#ifdef __APPLE__
/* The blocks malloc has handed out, from every zone's own list (the
 * in-use ranges its introspection gives), so a word counts as a heap
 * pointer only where a block really is: a pair of ints whose top one is
 * 1 to 12 that lands in a region's free part doesn't. Sorted and merged
 * once an image. */
static int maps_cmp(const void *a, const void *b)
{
    uintptr_t x = *(const uintptr_t *)a, y = *(const uintptr_t *)b;
    return x < y ? -1 : x > y;
}

static uintptr_t (*zone_ranges)[2];
static size_t nzone, zone_cap;

static void zone_record(task_t task, void *ctx, unsigned type, vm_range_t *r, unsigned n)
{
    (void)task;
    (void)ctx;
    (void)type;
    for (unsigned i = 0; i < n; i++) {
        if (r[i].address < (1ull << 32) || r[i].address >= (1ull << 40))
            continue;
        if (nzone == zone_cap) {
            /* Never malloc while a zone is being walked: a buffer of the
             * kernel's, twice as big, the old one copied and given back. */
            size_t cap = zone_cap ? zone_cap * 2 : 65536;
            mach_vm_address_t nb = 0;
            if (mach_vm_allocate(mach_task_self(), &nb, cap * sizeof *zone_ranges, VM_FLAGS_ANYWHERE) != KERN_SUCCESS)
                return;
            if (zone_ranges) {
                memcpy((void *)(uintptr_t)nb, zone_ranges, nzone * sizeof *zone_ranges);
                mach_vm_deallocate(mach_task_self(), (mach_vm_address_t)(uintptr_t)zone_ranges,
                                   zone_cap * sizeof *zone_ranges);
            }
            zone_ranges = (uintptr_t(*)[2])(uintptr_t)nb;
            zone_cap = cap;
        }
        zone_ranges[nzone][0] = (uintptr_t)r[i].address;
        zone_ranges[nzone][1] = (uintptr_t)(r[i].address + r[i].size);
        nzone++;
    }
}

static kern_return_t zone_read(task_t task, vm_address_t addr, vm_size_t size, void **out)
{
    (void)task;
    (void)size;
    *out = (void *)addr; /* this process: its own memory as it is */
    return KERN_SUCCESS;
}

static void load_maps(void)
{
    vm_address_t *zones = NULL;
    unsigned count = 0;

    nmaps = 0;
    nzone = 0;
    if (malloc_get_all_zones(mach_task_self(), zone_read, &zones, &count) != KERN_SUCCESS)
        return;
    for (unsigned i = 0; i < count; i++) {
        malloc_zone_t *z = (malloc_zone_t *)zones[i];
        if (z && z->introspect && z->introspect->enumerator)
            z->introspect->enumerator(mach_task_self(), NULL, MALLOC_PTR_IN_USE_RANGE_TYPE, (vm_address_t)z,
                                      zone_read, zone_record);
    }
    qsort(zone_ranges, nzone, sizeof *zone_ranges, maps_cmp);
    for (size_t i = 0; i < nzone && nmaps < MAX_MAPS; i++) {
        if (nmaps && zone_ranges[i][0] <= map_hi[nmaps - 1]) {
            if (zone_ranges[i][1] > map_hi[nmaps - 1])
                map_hi[nmaps - 1] = zone_ranges[i][1];
        } else {
            map_lo[nmaps] = zone_ranges[i][0];
            map_hi[nmaps] = zone_ranges[i][1];
            nmaps++;
        }
    }
}
#else
/* Android's malloc mappings, from /proc/self/maps. Android 11 on tags
 * every malloc pointer (0xB4 in its top byte, local_heap strips it); the
 * address under the tag must still be in one of these. Where malloc tags
 * (heap_tagged), an untagged word is never one of its pointers: Scudo's
 * regions sit at 0x7x'xxxxxxxx, where four letters of text and a fifth
 * ("locks", "heart") would read as one. */
static int heap_tagged = -1;

static void load_maps(void)
{
    FILE *f;
    char line[512];
    nmaps = 0;
    if (heap_tagged < 0) {
        void *p = malloc(16);
        heap_tagged = ((uintptr_t)p >> 56) == 0xB4;
        free(p);
    }
    if (!(f = fopen("/proc/self/maps", "r")))
        return;
    while (nmaps < MAX_MAPS && fgets(line, sizeof line, f)) {
        unsigned long long lo, hi;
        /* malloc's own mappings only: Scudo's, jemalloc's, the brk heap.
         * The rest (the GL driver's, the libraries') would take a pair of
         * ints for a pointer far more often than they hold one the game
         * keeps. */
        if (sscanf(line, "%llx-%llx", &lo, &hi) == 2 && lo >= (1ull << 32) && lo < (1ull << 48) &&
            (strstr(line, "[anon:scudo") || strstr(line, "[anon:libc_malloc") || strstr(line, "[heap]"))) {
            map_lo[nmaps] = (uintptr_t)lo;
            map_hi[nmaps] = (uintptr_t)hi;
            nmaps++;
        }
    }
    fclose(f);
}
#endif

static int mapped(uint64_t v)
{
    int lo = 0, hi = nmaps;
    while (lo < hi) {
        int m = (lo + hi) / 2;
        if (v < map_lo[m])
            hi = m;
        else if (v >= map_hi[m])
            lo = m + 1;
        else
            return 1;
    }
    return 0;
}
#endif

/* A user-space address outside the program, the pool and the blocks:
 * another heap, a library. Heaps sit above 1 TB on the desktops (Windows
 * from 0x1xx'xxxxxxxx, Linux's brk at 0x55xx'xxxxxxxx, mmap at 0x7Fxx), so
 * two small ints side by side don't pass for one. 4-byte aligned at least:
 * the port keeps some in the game's int fields. Between 4 GB and 1 TB,
 * where the Mac's malloc and Android's heaps are, only an address in one
 * of malloc's mappings, or on Android one with the heap's tag in its top
 * byte. A pair of ints
 * that reads as one is then kept as the console's own, which the state
 * hashes after a copy catch; a heap pointer taken for an int would be
 * sent as is, and the console copied to would follow it. */
#ifdef __SWITCH__
/* The Switch's heap sits lower (a 39-bit space, the loader's heap a few
 * GB up wherever ASLR puts it), so there a local pointer is also one into
 * the part of malloc's arena handed out so far: from the heap's start
 * (libsysbase's fake_heap_start) to the break (sbrk(0)), read once an
 * image (local_map). newlib on the Switch has no mmap, so every malloc
 * block is there; the rest of the 3 GB heap is never handed out, and the
 * modules and stacks are not in it. Two ints side by side pass for a
 * pointer only if they name a byte malloc has given out. */
extern char *fake_heap_start;
void *sbrk(ptrdiff_t);
static uint64_t arena_lo, arena_hi;

static void range_map(void)
{
    arena_lo = (uint64_t)(uintptr_t)fake_heap_start;
    arena_hi = (uint64_t)(uintptr_t)sbrk(0);
    if (arena_hi == (uint64_t)-1 || arena_hi < arena_lo)
        arena_hi = arena_lo;
}

static int range_heap(uint64_t v)
{
    if (v & 3)
        return 0;
    /* The desktops' test too: words of other data it takes there (text,
     * two ints whose top one is 256 or more) must be taken here as well,
     * or the same state makes different images. */
    if (v >= (1ull << 40) && v < 0x0000800000000000ull)
        return 1;
    return v >= arena_lo && v < arena_hi;
}
#else
static void range_map(void)
{
}

static int range_heap(uint64_t v)
{
#ifdef __ANDROID__
    if ((v >> 56) == 0xB4) /* Scudo's tagged pointers (Android 11 on) */
        return !(v & 3) && mapped(v & 0x00FFFFFFFFFFFFFFull);
    if (heap_tagged > 0 && v < (1ull << 40))
        return 0;
#endif
#if defined(__ANDROID__) || defined(__APPLE__)
    if (v >= (1ull << 32) && v < (1ull << 40) && !(v & 3))
        return mapped(v);
#endif
    return v >= (1ull << 40) && v < 0x0000800000000000ull && !(v & 3);
}
#endif

/* Host pointers by what they point at (docs/livecopy.md, "Host pointers"):
 * a word is a pointer into the port's own memory, "local", only when it
 * points into a host target (gdl_host_target_add, xdk_mem.c): the D3D and
 * DirectSound objects and their data, the host copies of the models, the
 * world data and a world's objects, freed ones included. Any other word is the game's data and goes
 * into the image as it is, whatever its value looks like. The rule before
 * (any word in a heap's address range, range_heap above) took tens of
 * thousands of data words for pointers, which a copy then left as they
 * were on the console copied to; GDL_CANON_LOCAL=range brings it back. */
static uintptr_t *targets; /* (start, end) pairs, by start */
static int ntargets, range_rule = -1;

static void local_map(void)
{
    if (range_rule < 0) {
        const char *e = getenv("GDL_CANON_LOCAL");
        range_rule = e && !strcmp(e, "range");
    }
    if (range_rule) {
        range_map();
        return;
    }
    free(targets);
    targets = NULL;
    ntargets = gdl_host_targets(&targets);
    if (ntargets < 0)
        ntargets = 0;
    /* Each pair's end becomes the furthest end so far: targets may overlap
     * (a freed one and one allocated inside it later), and the search
     * below finds the last start at or below a word. */
    for (int i = 1; i < ntargets; i++)
        if (targets[2 * i + 1] < targets[2 * i - 1])
            targets[2 * i + 1] = targets[2 * i - 1];
}

/* The targets' bytes, in KB (the log line): what a word of data could hit. */
static unsigned long long target_kb(void)
{
    unsigned long long n = 0;
    uintptr_t end = 0;
    for (int i = 0; i < ntargets; i++) { /* ends are running maxima: count each byte once */
        uintptr_t a = targets[2 * i] > end ? targets[2 * i] : end;
        if (targets[2 * i + 1] > a)
            n += targets[2 * i + 1] - a;
        if (targets[2 * i + 1] > end)
            end = targets[2 * i + 1];
    }
    return n >> 10;
}

static int local_heap(uint64_t v)
{
    int lo = 0, hi = ntargets;
    if (range_rule)
        return range_heap(v);
    if (!ntargets || v < targets[0])
        return 0;
    while (lo < hi) { /* the last target starting at or below v */
        int mid = (lo + hi) / 2;
        if (targets[2 * mid] <= v)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo > 0 && v < targets[2 * (lo - 1) + 1];
}

/* GDL_CANON_INTERIOR=1 (measuring): each pool word taken for a reference
 * into a datum other than at its start, as datum+offset. */
static void interior_note(const Scan *s, const char *kind, const Sym *sym, uint64_t v)
{
    static int on = -1;
    if (on < 0)
        on = getenv("GDL_CANON_INTERIOR") != NULL;
    if (on && s->in_pool && v != sym->addr)
        fprintf(stderr, "gdl: canon: interior %s %s+0x%llx\n", kind, sym->key, (unsigned long long)(v - sym->addr));
}

/* In the pool a reference into a datum is one only at its start, or inside
 * a datum the game is known to point into (measured: a pc64 and two Linux
 * ASLR runs at the A1 fight, GDL_CANON_INTERIOR). A word of the pool that
 * reads as a place inside any other datum is data: on the Switch the
 * program sits low in a 39-bit space at a new place each launch, and pairs
 * of small ints there read as places inside its data, differently each
 * run (docs/livecopy.md, "References into the program"). The globals keep
 * the wider rule. */
static int interior_ok(const Scan *s, const Sym *sym, uint64_t v)
{
    static const char *const allowed[] = {
        "lbl_00BDFBA0", "5b80721811fbbb99", /* critter.c's crit_header[4]: its 2nd and 3rd */
    };
    /* A node's first blit (mb_blit.cpp's node->data.p): any of the 384,
     * each at its own start. Usually the first in the list, so a copy
     * worked until that one was freed; then the node's word went over as
     * data and the console copied to drew from the host's address. */
    static const char *const blits[] = {"BlitInstanceList", "6999bf69abfd9a1d"};
    if (!s->in_pool || v == sym->addr)
        return 1;
    for (size_t i = 0; i < sizeof allowed / sizeof allowed[0]; i++)
        if (!strcmp(sym->key, allowed[i]))
            return 1;
    for (size_t i = 0; i < sizeof blits / sizeof blits[0]; i++)
        if (!strcmp(sym->key, blits[i]))
            return (v - sym->addr) % (sym->size / 0x180) == 0;
    return 0;
}

/* The canonical form of word v: 1 and *out when it is a pointer. */
static int canon_word(Scan *s, uint64_t v, uint64_t *out)
{
    Sym *sym;
    if (!v)
        return 0;
    if (v >= s->xbox && v < s->xbox + s->xbox_len) {
        st.xbox++;
        *out = TAG(T_XBOX, 0, 0) | (v - s->xbox);
        return 1;
    }
    if (v >= s->pool && v < s->pool + s->pool_size) {
        st.pool++;
        *out = TAG(T_POOL, 0, 0) | (v - s->pool);
        return 1;
    }
    if ((sym = holder(gl_addr, NULL, ngl, (uintptr_t)v, 0))) {
        /* Just past a global's end: another named datum starting there
         * (one the table keeps out of images, R) is what it points at. */
        Sym *r;
        if (v == sym->addr + sym->size && (r = holder(NULL, ot, notr, (uintptr_t)v, 0)) && r->addr == v) {
            st.ref_r++;
            *out = TAG(T_REF, ref_index(s, r, NULL), 0);
            return 1;
        }
        if (!interior_ok(s, sym, v)) {
            interior_note(s, "refused", sym, v);
            st.not_g++;
            return 0;
        }
        st.ref_g++;
        interior_note(s, "g", sym, v);
        *out = TAG(T_REF, ref_index(s, sym, NULL), v - sym->addr);
        return 1;
    }
    for (int i = 0; i < s->n; i++)
        if (s->r[i].kind == GDL_NET_REGION_HOST && v >= (uintptr_t)s->r[i].addr &&
            v < (uintptr_t)s->r[i].addr + s->r[i].len) {
            int k = 0;
            for (int j = 0; j < i; j++)
                k += s->r[j].kind == GDL_NET_REGION_HOST;
            st.host++;
            *out = TAG(T_HOST, k, v - (uintptr_t)s->r[i].addr);
            return 1;
        }
    /* In the program a word is a reference only where it is exactly one: a
     * function's first byte, a 4-aligned place inside a named datum, or
     * the first byte of a string literal. Anything else there is data that
     * happens to read as an address in the program (a Linux build without
     * ASLR puts the program at 0x5555'55554000, where a pair of ints can
     * land), copied as it is (docs/livecopy.md, "References into the
     * program"). */
    if (v >= s->code_lo && v < s->code_hi && (sym = holder(NULL, fn, nfn, (uintptr_t)v, 1)) && v == sym->addr) {
        st.ref_f++;
        *out = TAG(T_REF, ref_index(s, sym, NULL), 0);
        return 1;
    }
    if (v >= s->img_lo && v < s->img_hi) {
        if ((sym = holder(NULL, ot, notr, (uintptr_t)v, 0))) {
            if (((v - sym->addr) & 3) == 0 && interior_ok(s, sym, v)) {
                st.ref_r++;
                interior_note(s, "r", sym, v);
                *out = TAG(T_REF, ref_index(s, sym, NULL), v - sym->addr);
                return 1;
            }
            interior_note(s, "refused", sym, v);
            st.not_r++;
            return 0;
        }
        if (readonly((uintptr_t)v)) {
            const char *str = literal((uintptr_t)v, s->img_hi);
            if (str && (!readonly((uintptr_t)v - 1) || !((const char *)v)[-1])) {
                st.ref_s++;
                *out = TAG(T_REF, ref_index(s, NULL, str), 0);
                return 1;
            }
        }
        if (v >= s->code_lo && v < s->code_hi) {
            /* Inside a function, not at its start: in the globals, a code
             * address this build keeps (two words past lbl_0011BE1C's
             * strings: pbFrameDebugSet+0x334, MBPosLightNew+0x20 on pc64),
             * this process's own; in the pool, data. */
            if (!s->in_pool) {
                st.local_img++;
                *out = TAG(T_LOCAL, 0, 0);
                return 1;
            }
            st.not_f++;
        }
        else
            st.not_s++;
        return 0;
    }
    if (local_heap(v)) {
        st.local++;
        *out = TAG(T_LOCAL, 0, 0);
        return 1;
    }
    return 0;
}

/* Appends n bytes copied from the game's address `at` (a masked copy at
 * src), the pointer words made canonical, and their bits in *bits. */
static void put_words(Scan *s, Buf *b, Buf *bits, const unsigned char *src, uintptr_t at, size_t n)
{
    size_t start = b->len;
    s->in_pool = at >= s->pool && at < s->pool + s->pool_size;
    put(b, src, n);
    pad8(b);
    /* One bit each 4 bytes of the data part (from body_off), set where a
     * tagged word starts. Pointers sit at 8-byte-aligned addresses, but the
     * port keeps some host pointers at 4-byte-aligned ones (the game's
     * 32-bit layouts): those are only taken for local ones. */
    while (bits->len * 32 < b->len)
        put(bits, NULL, 1);
    for (size_t k = 0; !(at & 3) && k + 8 <= n;) {
        uint64_t v, c;
        int ok;
        memcpy(&v, src + k, 8);
        if ((at + k) & 7) {
            ok = local_heap(v);
            if (ok) {
                st.local++;
                c = TAG(T_LOCAL, 0, 0);
            }
        } else {
            ok = canon_word(s, v, &c);
        }
        if (ok) {
            size_t u = (start + k) / 4;
            memcpy(b->p + start + k, &c, 8);
            bits->p[u / 8] |= (unsigned char)(1u << (u % 8));
            k += 8;
        } else {
            k += 4;
        }
    }
}

/* Fields of the game's globals that hold no game state, each the same
 * few bytes repeated: never in an image (zero), and a restore keeps this
 * process's. The point lights' w (pb_global_attribute's plights[12],
 * PBPOSLIGHT 88 bytes from +704, pos[3] at +28): the game copies a light's
 * position from a vector whose w it never sets, so it holds whatever the
 * stack did, and only the renderer reads it. */
typedef struct {
    const char *key;
    size_t first, stride, len;
    int count;
} FieldHole;

static const FieldHole field_holes[] = {
    {"pb_global_attribute", 704 + 28, 88, 4, 12},
    /* main.c's FrameCounter, which counts passes of the main loop: a
     * rollback's replayed frames are passes too, so each console's differs;
     * the game reads it only in the attract mode's fly-by. */
    {"lbl_00136250", 0, 4, 4, 1},
    /* The camera window's cam_pitch and cam_yaw (MBV_WINDOW +0x48, +0x4C):
     * the draw's light setup (pbWinSetupPosLights) works them out from
     * cam_look before pbCameraCalc moves it, so they hold the last drawn
     * frame's, which a rollback's replays and each console's draws make
     * differ; only a debug print (pb_print_cam_ang) reads them. */
    {"pb_window.2:window_list", 0x48, 4, 4, 2},
};

/* And the game's strings the word swaps rewrite (button_words.c): START
 * or PLUS, the Xbox as this machine. Each machine shows its own words, so
 * those bytes are holes too (found once, by datafill.c). */
typedef struct {
    uintptr_t p;
    size_t n;
} TextHole;
static TextHole *text_holes;
static int ntext_holes = -1, cap_text_holes;

static void add_text_hole(unsigned char *at, size_t len, void *arg)
{
    (void)arg;
    if (ntext_holes >= cap_text_holes) {
        int cap = cap_text_holes ? cap_text_holes * 2 : 256;
        TextHole *t = (TextHole *)realloc(text_holes, (size_t)cap * sizeof *t);
        if (!t)
            return;
        text_holes = t;
        cap_text_holes = cap;
    }
    text_holes[ntext_holes].p = (uintptr_t)at;
    text_holes[ntext_holes].n = len;
    ntext_holes++;
}

/* f(at + o, len, arg) for each field hole o bytes into the global key at
 * real (a copy of it at at). */
static void each_field_hole(const char *key, uintptr_t real, uintptr_t at, size_t size,
                            void (*f)(unsigned char *at, size_t len, void *arg), void *arg)
{
    for (size_t i = 0; i < sizeof field_holes / sizeof field_holes[0]; i++) {
        const FieldHole *h = &field_holes[i];
        if (strcmp(key_hashed(h->key), key) != 0) /* the table's keys are hashed */
            continue;
        for (int k = 0; k < h->count; k++) {
            size_t o = h->first + (size_t)k * h->stride;
            if (o + h->len <= size)
                f((unsigned char *)at + o, h->len, arg);
        }
    }
    if (ntext_holes < 0) {
        ntext_holes = 0;
#if defined(__GNUC__) || defined(__clang__)
        if (gdl_datafill_word_slots)
#endif
            gdl_datafill_word_slots(add_text_hole, NULL);
        if (getenv("GDL_CANON_DEBUG"))
            printf("gdl: canon: %d word slots kept out of images\n", ntext_holes);
    }
    for (int i = 0; i < ntext_holes; i++) {
        uintptr_t lo = text_holes[i].p > real ? text_holes[i].p : real;
        uintptr_t hi = text_holes[i].p + text_holes[i].n;
        if (hi > real + size)
            hi = real + size;
        if (lo < hi)
            f((unsigned char *)at + (lo - real), hi - lo, arg);
    }
}

static void zero_field(unsigned char *at, size_t len, void *arg)
{
    (void)arg;
    memset(at, 0, len);
}

typedef struct {
    unsigned char bytes[2048];
    size_t n;
} FieldSave;

static void save_field(unsigned char *at, size_t len, void *arg)
{
    FieldSave *fs = (FieldSave *)arg;
    if (fs->n + len <= sizeof fs->bytes) {
        memcpy(fs->bytes + fs->n, at, len);
        fs->n += len;
    }
}

static void load_field(unsigned char *at, size_t len, void *arg)
{
    FieldSave *fs = (FieldSave *)arg;
    if (fs->n + len <= sizeof fs->bytes) {
        memcpy(at, fs->bytes + fs->n, len);
        fs->n += len;
    }
}

static const unsigned char *masked(Scan *s, uintptr_t a, size_t len)
{
    for (int i = 0; i < s->n; i++)
        if (a >= (uintptr_t)s->r[i].addr && a + len <= (uintptr_t)s->r[i].addr + s->r[i].len)
            return s->copy[i] + (a - (uintptr_t)s->r[i].addr);
    return NULL;
}

static void scan_free(Scan *s)
{
    for (int i = 0; i < s->n; i++)
        free(s->copy[i]);
    free(s->refs);
}

/* Makes the image of the game now into *out (malloc'd); its length, 0 when
 * it can't. idx, when given, gets the index's text. */
static size_t make_image(uint64_t frame, unsigned char **out, FILE *idx)
{
    Scan s;
    Buf b = {0}, bits = {0};
    Header h;
    size_t body;
    unsigned missing = 0;

    memset(&s, 0, sizeof s);
    memset(&st, 0, sizeof st);
    if (!load_table() || !lbl_00B89168)
        return 0;
    local_map();
    s.n = gdl_netstate_regions(s.r, GDL_NET_MAX_REGIONS);
    if (!s.n)
        return 0;
    s.pool = (uintptr_t)lbl_00B89168;
    s.pool_size = (size_t)MEM_BYTES + himem_alloced;
    image_bounds(&s.img_lo, &s.img_hi, &s.code_lo, &s.code_hi);
#if defined(__ANDROID__) || defined(__APPLE__)
    load_maps();
#endif
    xbox_shadow(&s.xbox, &s.xbox_len);
    for (int i = 0; i < s.n; i++) {
        s.copy[i] = (unsigned char *)malloc(s.r[i].len ? s.r[i].len : 1);
        if (!s.copy[i]) {
            printf("gdl: canon: frame %llu: no memory for a copy of the game (%zu bytes)\n",
                   (unsigned long long)frame, s.r[i].len);
            scan_free(&s);
            return 0;
        }
        memcpy(s.copy[i], s.r[i].addr, s.r[i].len);
        gdl_netstate_mask(s.copy[i], (uintptr_t)s.r[i].addr, s.r[i].len);
    }

    memset(&h, 0, sizeof h);
    put(&b, &h, sizeof h);
    /* The names: each global's size and name. */
    h.keys_off = b.len;
    for (int i = 0; i < ngl; i++) {
        uint32_t sz = (uint32_t)gl[i].size;
        uint16_t kl = (uint16_t)strlen(gl[i].key);
        put(&b, &sz, 4);
        put(&b, &kl, 2);
        put(&b, gl[i].key, kl);
    }
    pad_page(&b, 0);
    h.body_off = body = b.len;
    /* The data part's bits count words from body_off: keep b's length
     * relative to it while putting. */
    {
        Buf d = {0};
        for (int i = 0; i < ngl; i++) {
            const unsigned char *src = masked(&s, gl[i].addr, gl[i].size);
            unsigned char queue[1024];
            /* The sound queue (canon_syms.py's SOUND_QUEUE) is the game's,
             * but lies in the sound side's data, which no region holds:
             * read it where it is. */
            if (!src && gl[i].size <= sizeof queue) {
                memcpy(queue, (const void *)gl[i].addr, gl[i].size);
                src = queue;
            }
            if (idx)
                fprintf(idx, "%s %zu %zu\n", gl[i].key, (size_t)(body + d.len), gl[i].size);
            if (!src) { /* outside the snapshot's sections */
                missing++;
                put(&d, NULL, gl[i].size);
                pad8(&d);
                continue;
            }
            each_field_hole(gl[i].key, gl[i].addr, (uintptr_t)src, gl[i].size, zero_field, NULL);
            put_words(&s, &d, &bits, src, gl[i].addr, gl[i].size);
        }
        pad_page(&d, body);
        h.pool_off = body + d.len;
        for (int i = 0; i < s.n; i++)
            if (s.r[i].kind == GDL_NET_REGION_POOL) {
                h.pool_len = s.r[i].len;
                put_words(&s, &d, &bits, s.copy[i], (uintptr_t)s.r[i].addr, s.r[i].len);
            }
        for (int i = 0; i < s.n; i++)
            if (s.r[i].kind == GDL_NET_REGION_POOL_HI) {
                h.pool_hi_len = s.r[i].len;
                put_words(&s, &d, &bits, s.copy[i], (uintptr_t)s.r[i].addr, s.r[i].len);
            }
        pad_page(&d, body);
        h.host_off = body + d.len;
        for (int i = 0; i < s.n; i++)
            if (s.r[i].kind == GDL_NET_REGION_HOST) {
                uint64_t l = s.r[i].len;
                h.nhost++;
                put(&d, &l, 8);
                while (bits.len * 32 < d.len)
                    put(&bits, NULL, 1);
                put_words(&s, &d, &bits, s.copy[i], (uintptr_t)s.r[i].addr, s.r[i].len);
            }
        put(&b, d.p, d.len);
        free(d.p);
    }
    /* The names the references point at, in the order first met. */
    pad_page(&b, 0);
    h.refs_off = b.len;
    h.nrefs = (uint32_t)s.nrefs;
    for (int i = 0; i < s.nrefs; i++) {
        uint16_t kl = (uint16_t)strlen(s.refs[i].key);
        put(&b, &s.refs[i].cls, 1);
        put(&b, &kl, 2);
        put(&b, s.refs[i].key, kl);
    }
    pad_page(&b, 0);
    h.bits_off = b.len;
    put(&b, bits.p, bits.len);
    pad8(&b);
    memcpy(h.magic, MAGIC, 8);
    h.version = VERSION;
    h.nglobals = (uint32_t)ngl;
    h.frame = frame;
    h.total = b.len;
    memcpy(b.p, &h, sizeof h);
    free(bits.p);
    scan_free(&s);
    printf("gdl: canon: frame %llu: %zu bytes (globals %llu, pool %llu+%llu, %u host blocks); pointers: "
           "%llu pool, %llu Xbox image, %llu globals, %llu functions, %llu other data, %llu strings, %llu host, %llu local "
           "(%llu in a function, not its start; %d host targets, %llu KB); in the program but data: %llu at no function's start, "
           "%llu unaligned in a datum or inside one in the pool, %llu elsewhere; %u names; %u globals outside the sections\n",
           (unsigned long long)frame, b.len, (unsigned long long)(h.pool_off - h.body_off),
           (unsigned long long)h.pool_len, (unsigned long long)h.pool_hi_len, h.nhost, st.pool, st.xbox, st.ref_g,
           st.ref_f, st.ref_r, st.ref_s, st.host, st.local + st.local_img, st.local_img, ntargets, target_kb(), st.not_f,
           st.not_r + st.not_g, st.not_s, h.nrefs,
           missing);
    *out = b.p;
    return b.len;
}

/* An image's parts, checked to lie inside it (view_open). One a live copy
 * made here comes from another console's bytes: what puts it back or works
 * on it reads it through this. */
typedef struct {
    const unsigned char *p;
    size_t len;
    const Header *h;
    uint32_t ng, nr;
    const char **gkey; /* not NUL-terminated: gkl */
    uint16_t *gkl;
    uint32_t *gsz;
    uint64_t *goff; /* from body_off */
    uint64_t *gname;
    const unsigned char **rkey;
    uint16_t *rkl;
    uint64_t *rhash; /* each name's hash, its class first */
    const unsigned char *bits;
    size_t nbits;            /* bytes */
    uint64_t rest, rest_end; /* the pool and host part, from body_off */
} View;

static int view_open(View *v, const void *p, size_t len);
static void view_free(View *v);
static int vbit(const unsigned char *bits, size_t nbits, uint64_t rel);

/* ---- Back into this process ------------------------------------------ */

/* A reference's place here. */
typedef struct {
    uintptr_t addr; /* 0 when this build lacks the name */
    size_t size;    /* 0 for a function or a string: a word points at its first byte only */
    int data;       /* a named datum: data_place says what else a word may point at */
} RefTo;

typedef struct {
    View v;
    Sym **to;   /* each of the image's globals' here, NULL when this build lacks it or has another size */
    RefTo *ref; /* each of its references' */
    GdlNetRegion host[GDL_NET_MAX_REGIONS];
    int nhost;
    uintptr_t xbox;
    size_t xbox_len;
    uintptr_t pool; /* this process's pool, taken first: its base is a global the restore writes */
    size_t pool_size;
    size_t mem_bytes;   /* where the pool's top part goes: MEM_BYTES once the image is in */
    unsigned char *tmp; /* from_image's, as long as the longest part: taken before anything is written */
    unsigned skipped, sized;
} Restore;

static void restore_end(Restore *r)
{
    view_free(&r->v);
    free(r->to);
    free(r->ref);
    free(r->tmp);
    memset(r, 0, sizeof *r);
}

/* Whether a, past the end of the datum a reference names, is still a place
 * in the program's data: the last symbol at or before it is a datum, not a
 * function, and it is inside that one or another symbol follows. Two builds
 * can record one datum at different sizes, so its size here alone doesn't
 * say that a reference to it is wrong; a place outside the program or in a
 * function's code always is. */
static int data_place(uintptr_t a)
{
    const Sym *g = holder(gl_addr, NULL, ngl, a, 1), *o = holder(NULL, ot, notr, a, 1);
    const Sym *f = holder(NULL, fn, nfn, a, 1), *d = !g || (o && o->addr > g->addr) ? o : g;

    if (!d || (f && f->addr > d->addr))
        return 0;
    return a - d->addr <= d->size || (ngl && a < gl_addr[ngl - 1]->addr) || (notr && a < ot[notr - 1].addr) ||
           (nfn && a < fn[nfn - 1].addr);
}

/* n image bytes at body offset `off` into r->tmp as they are put at the
 * game's address `live`, the tagged words moved to this process. 1 if one
 * had no place here: a name this build lacks, or an offset past the end of
 * what it points into (canon_word makes none of a game's pointers, but an
 * image can come from anyone). That word is left as it is. */
static int from_image(const Restore *r, size_t off, const unsigned char *live, size_t n)
{
    unsigned char *tmp = r->tmp;
    int lost = 0;
    memcpy(tmp, r->v.p + r->v.h->body_off + off, n);
    for (size_t k = 0; k + 8 <= n; k += 4) {
        uint64_t c, o, v = 0;
        uint32_t i;
        int ok = 0;
        if ((off + k) & 3 || !vbit(r->v.bits, r->v.nbits, off + k))
            continue;
        memcpy(&c, tmp + k, 8);
        i = (uint32_t)((c >> 32) & 0x0FFFFFFF);
        o = (uint32_t)c;
        switch ((int)(c >> 60)) {
        case T_POOL:
            o = c & 0x0FFFFFFFFFFFFFFFull;
            ok = o < r->pool_size;
            v = r->pool + o;
            break;
        case T_XBOX: /* without a shadow here, the Xbox address itself */
            o = c & 0x0FFFFFFFFFFFFFFFull;
            ok = o < r->xbox_len || !r->xbox;
            v = r->xbox + o;
            break;
        case T_REF:
            if (i < r->v.nr && r->ref[i].addr) {
                v = r->ref[i].addr + o;
                ok = o <= r->ref[i].size || (r->ref[i].data && data_place((uintptr_t)v));
            }
            break;
        case T_HOST:
            if (i < (uint32_t)r->nhost) {
                ok = o < r->host[i].len;
                v = (uint64_t)(uintptr_t)r->host[i].addr + o;
            }
            break;
        default: /* local: this process's own */
            memcpy(&v, live + k, 8);
            ok = 1;
            break;
        }
        if (!ok) {
            lost = 1;
            memcpy(&v, live + k, 8);
        }
        memcpy(tmp + k, &v, 8);
        k += 4;
    }
    return lost;
}

/* Writes n image bytes at body offset `off` to the game's address dst; 1
 * if a word had no place here (from_image). */
static int put_back(Restore *r, size_t off, unsigned char *dst, size_t n)
{
    int lost = from_image(r, off, dst, n);
    put_game(dst, r->tmp, n);
    return lost;
}

/* The same text as a string literal in this program, NULL if it has none:
 * found in the program's read-only parts, so a game that compares a
 * literal's address still finds its own. */
static const char *find_in(const unsigned char *lo, size_t len, const char *text)
{
    size_t n = strlen(text) + 1;
    const unsigned char *p = lo, *end = lo + len;
    while (p + n <= end) {
        const unsigned char *q = (const unsigned char *)memchr(p, (unsigned char)text[0], (size_t)(end - p - n + 1));
        if (!q)
            return NULL;
        if (!memcmp(q, text, n) && (q == lo || q[-1] == 0))
            return (const char *)q;
        p = q + 1;
    }
    return NULL;
}

static const char *find_literal(const char *text)
{
    readonly(0);
    for (int i = 0; i < nro; i++) {
        const char *f = find_in((const unsigned char *)ro_lo[i], ro_hi[i] - ro_lo[i], text);
        if (f)
            return f;
    }
    return NULL; /* the Mac, the Switch: a copy */
}

/* The most texts an image may name: each is looked for in the whole of the
 * program's read-only part, then among the copies kept, which takes minutes
 * for a list as long as an image could have. A game's image names about a
 * thousand things in all. No more copies than that are kept either, however
 * many images come. */
#define TEXTS_MAX 20000
static char **interned;
static int ninterned, cap_interned;

/* A string from another build's program: the same literal here, else a
 * copy of it, one a text, kept for good (the game only reads them). NULL
 * when there's no memory for one, or TEXTS_MAX are kept already. */
static const char *intern(const char *text)
{
    const char *lit = find_literal(text);
    char *own;

    if (lit)
        return lit;
    for (int i = 0; i < ninterned; i++)
        if (!strcmp(interned[i], text))
            return interned[i];
    if (ninterned >= TEXTS_MAX)
        return NULL;
    if (ninterned == cap_interned) {
        int cap = cap_interned ? cap_interned * 2 : 64;
        char **more = (char **)realloc(interned, sizeof(char *) * (size_t)cap);
        if (!more)
            return NULL;
        interned = more;
        cap_interned = cap;
    }
    own = canon_strdup(text);
    if (own)
        interned[ninterned++] = own;
    return own;
}

/* The bytes the n at address `at` and the global sym share: how many, and
 * where they start in each. */
static size_t shared(uintptr_t at, size_t n, const Sym *sym, size_t *in_at, size_t *in_sym)
{
    uintptr_t lo = at > sym->addr ? at : sym->addr;
    uintptr_t end = at + n < sym->addr + sym->size ? at + n : sym->addr + sym->size;
    if (lo >= end)
        return 0;
    *in_at = lo - at;
    *in_sym = lo - sym->addr;
    return end - lo;
}

/* Whether a restore leaves the game's byte at a, in one of the holes. */
static int held(uintptr_t a)
{
    for (int i = 0; i < nholes; i++)
        if (a >= hole_a[i] && a - hole_a[i] < hole_n[i])
            return 1;
    return 0;
}

/* The game's own globals say where its pool is and how much of it is in
 * use, and an image holds them like any other. gdl_netstate_regions reads
 * them for the next snapshot and image: 0 when, with this image in, they
 * wouldn't describe memory inside this process's pool. *mem gets MEM_BYTES
 * as it will be, where the pool's top part starts: the other console's pool
 * may be split elsewhere (AllocHiMem), or be a smaller one. The globals are
 * worked out one after the other, as restore_apply will write them, but
 * nothing of the game is written. */
static int pool_after(const Restore *r, size_t *mem)
{
    int *base = lbl_00B89168, used = lbl_00B891A0, low = MEM_BYTES;
    unsigned int high = himem_alloced;
    struct {
        uintptr_t at;
        void *v;
        size_t n;
    } w[4];
    size_t a, b, n;

    w[0].at = (uintptr_t)&lbl_00B89168, w[0].v = &base, w[0].n = sizeof base;
    w[1].at = (uintptr_t)&lbl_00B891A0, w[1].v = &used, w[1].n = sizeof used;
    w[2].at = (uintptr_t)&MEM_BYTES, w[2].v = &low, w[2].n = sizeof low;
    w[3].at = (uintptr_t)&himem_alloced, w[3].v = &high, w[3].n = sizeof high;
    for (uint32_t i = 0; i < r->v.ng; i++) {
        const Sym *sym = r->to[i];
        unsigned char *now;
        int any = 0;
        for (int k = 0; sym && k < 4; k++)
            any |= shared(w[k].at, w[k].n, sym, &a, &b) != 0;
        if (!any)
            continue;
        now = (unsigned char *)malloc(sym->size);
        if (!now)
            return 0;
        memcpy(now, (const void *)sym->addr, sym->size);
        for (int k = 0; k < 4; k++)
            if ((n = shared(w[k].at, w[k].n, sym, &a, &b)) != 0)
                memcpy(now + b, (unsigned char *)w[k].v + a, n);
        from_image(r, (size_t)r->v.goff[i], now, sym->size);
        for (int k = 0; k < 4; k++) {
            n = shared(w[k].at, w[k].n, sym, &a, &b);
            for (size_t j = 0; j < n; j++)
                if (!held(w[k].at + a + j))
                    ((unsigned char *)w[k].v)[a + j] = r->tmp[b + j];
        }
        free(now);
    }
    *mem = (size_t)low;
    return base == lbl_00B89168 && low >= 0 && (size_t)low <= r->pool_size && high <= r->pool_size - (size_t)low &&
           used >= 0 && (size_t)used <= r->pool_size;
}

/* What a restore reads of this process before it writes anything: the
 * pool, the host blocks, the holes, the live sound handles in the items,
 * each global's and reference's place here. Everything after that reads
 * only the image. Everything that can be wrong with the image as a whole is
 * found here, so one that is refused has changed nothing. */
static int restore_begin(Restore *rp, const void *buf, size_t len)
{
#define r (*rp)
    const Header *h;
    const char *why = "it isn't an image, or its parts don't fit it";
    GdlNetRegion reg[GDL_NET_MAX_REGIONS];
    char key[1024];
    size_t most = 1;
    int n, rc = -1, texts = 0;

    memset(&r, 0, sizeof r);
    if (view_open(&r.v, buf, len))
        goto refused;
    why = "this console has no symbol table or no game yet";
    if (!load_table() || !lbl_00B89168)
        goto refused;
    h = r.v.h;
    xbox_shadow(&r.xbox, &r.xbox_len);
    r.pool = (uintptr_t)lbl_00B89168;
    r.pool_size = (size_t)MEM_BYTES + himem_alloced;
    rc = -2;
    why = "its pool is longer than this console's";
    if (h->pool_len > r.pool_size) /* not MEM_BYTES: a load here may have taken some of it for now */
        goto refused;
    n = gdl_netstate_regions(reg, GDL_NET_MAX_REGIONS);
    for (int i = 0; i < n; i++)
        if (reg[i].kind == GDL_NET_REGION_HOST)
            r.host[r.nhost++] = reg[i];
    rc = -3;
    why = "its host blocks are others";
    if ((uint32_t)r.nhost != h->nhost)
        goto refused;
    rc = -1;
    why = "it names more texts than a game does";
    for (uint32_t i = 0; i < r.v.nr; i++)
        texts += r.v.rkey[i][-3] == 'S';
    if (texts > TEXTS_MAX)
        goto refused;
    rc = -5;
    why = "there's no memory for it";
    r.to = (Sym **)calloc((size_t)r.v.ng + 1, sizeof(Sym *));
    r.ref = (RefTo *)calloc((size_t)r.v.nr + 1, sizeof(RefTo));
    if (!r.to || !r.ref)
        goto refused;
    /* The globals, by name. */
    for (uint32_t i = 0; i < r.v.ng; i++) {
        size_t kl = r.v.gkl[i] < sizeof key ? r.v.gkl[i] : sizeof key - 1;
        Sym *sym;
        memcpy(key, r.v.gkey[i], kl);
        key[kl] = 0;
        sym = by_name(NULL, gl, ngl, key);
        if (!sym) {
            r.skipped++;
        } else if (sym->size != r.v.gsz[i]) {
            r.sized++;
        } else {
            r.to[i] = sym;
            if (sym->size > most)
                most = sym->size;
        }
    }
    /* The references: each name's address in this build. */
    for (uint32_t i = 0; i < r.v.nr; i++) {
        size_t kl = r.v.rkl[i] < sizeof key ? r.v.rkl[i] : sizeof key - 1;
        char c = (char)r.v.rkey[i][-3]; /* its class, before the key's length */
        Sym *sym;
        memcpy(key, r.v.rkey[i], kl);
        key[kl] = 0;
        if (c == 'S') {
            r.ref[i].addr = (uintptr_t)intern(key);
            continue;
        }
        sym = c == 'D' ? by_name(NULL, gl, ngl, key) : by_name(c == 'F' ? fn_key : ot_key, NULL,
                                                              c == 'F' ? nfn : notr, key);
        if (sym) {
            r.ref[i].addr = sym->addr;
            r.ref[i].data = c != 'F';
            r.ref[i].size = r.ref[i].data ? sym->size : 0;
        }
    }
    if (h->pool_len > most)
        most = (size_t)h->pool_len;
    if (h->pool_hi_len > most)
        most = (size_t)h->pool_hi_len;
    for (int i = 0; i < r.nhost; i++)
        if (r.host[i].len > most)
            most = r.host[i].len;
    r.tmp = (unsigned char *)malloc(most);
    if (!r.tmp)
        goto refused;
    gdl_netstate_keep(0);
    take_holes();
    rc = -4;
    why = "the game's own numbers for its pool would leave this console's";
    if (!pool_after(&r, &r.mem_bytes))
        goto refused;
    rc = -2;
    why = "the top part of its pool is longer than this console's";
    if (h->pool_hi_len > r.pool_size - r.mem_bytes)
        goto refused;
    return 0;
refused:
    printf("gdl: canon: restore: the image is refused (%d): %s\n", rc, why);
    restore_end(&r);
    return rc;
#undef r
}

static int restore_apply(Restore *rp)
{
#define r (*rp)
    const Header *h = r.v.h;
    int lost = 0;
    size_t off;

    /* The globals. */
    for (uint32_t i = 0; i < r.v.ng; i++) {
        const Sym *sym = r.to[i];
        FieldSave fs;
        if (!sym)
            continue;
        fs.n = 0;
        each_field_hole(sym->key, sym->addr, sym->addr, sym->size, save_field, &fs);
        lost |= put_back(&r, (size_t)r.v.goff[i], (unsigned char *)sym->addr, sym->size);
        fs.n = 0;
        each_field_hole(sym->key, sym->addr, sym->addr, sym->size, load_field, &fs);
    }
    /* The pool, its top part, the host blocks (view_open checked each one's
     * length). */
    off = (size_t)(h->pool_off - h->body_off);
    lost |= put_back(&r, off, (unsigned char *)r.pool, (size_t)h->pool_len);
    off += (size_t)((h->pool_len + 7) & ~7ull);
    if (h->pool_hi_len)
        lost |= put_back(&r, off, (unsigned char *)r.pool + r.mem_bytes, (size_t)h->pool_hi_len);
    off = (size_t)(h->host_off - h->body_off);
    for (int i = 0; i < r.nhost; i++) {
        uint64_t l;
        memcpy(&l, r.v.p + h->body_off + off, 8);
        off += 8;
        if (l == r.host[i].len)
            lost |= put_back(&r, off, (unsigned char *)r.host[i].addr, (size_t)l);
        else
            r.skipped++;
        off += (size_t)((l + 7) & ~7ull);
    }
    gdl_netstate_keep(1);
    if (r.skipped || r.sized || lost)
        printf("gdl: canon: restore: %u globals or blocks this build lacks, %u of another size%s\n", r.skipped,
               r.sized, lost ? "; some references have no place here" : "");
    restore_end(&r);
    return 0;
#undef r
}

size_t gdl_canon_image(uint64_t frame, unsigned char **out)
{
    *out = NULL;
    return make_image(frame, out, NULL);
}

uint64_t gdl_canon_hash(const void *p, size_t n)
{
    const unsigned char *b = (const unsigned char *)p;
    uint64_t h = 0x9E3779B97F4A7C15ull ^ (uint64_t)n;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        memcpy(&v, b + i, 8);
        h ^= v * 0xBF58476D1CE4E5B9ull;
        h = (h << 31 | h >> 33) * 0x94D049BB133111EBull;
    }
    for (; i < n; i++) {
        h ^= b[i];
        h *= 0x100000001B3ull;
    }
    h ^= h >> 31;
    h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 29;
    return h;
}

int gdl_canon_restore(const void *buf, size_t len)
{
    Restore r;
    int rc = restore_begin(&r, buf, len);
    return rc ? rc : restore_apply(&r);
}

/* ---- What a live copy sends (net.c, docs/livecopy.md) ------------------
 *
 * The console copied to sends a digest of its image: for each global its
 * name's hash, its size and the hash of its bytes, and the hash of each 4
 * KB page of the rest of the body (the pool, the host blocks). Hashes are
 * of the meaning, not the bytes: a reference counts by the name it points
 * at, not by its index in an image's list, which depends on the order the
 * names were met. So two builds' equal globals hash the same, whatever
 * else either build has.
 *
 * The host answers with a delta: its header, which of the other's globals
 * it has too (and their sizes where they differ), the names only it has,
 * then for each of its globals whether the other has it the same, the
 * bytes of those that differ, and for each page of its rest a page of the
 * other's with the same hash or the bytes. A global only the host has is a
 * dead static the other build left out: zeros there, and nothing to put
 * back. Its list of names comes whole.
 *
 * From the delta and its own image the console copied to makes the host's
 * image byte for byte (its own references renumbered as the host's list
 * has them) and checks it against the hash the host sent: of the host's
 * image with those dead statics zeroed. */

static void view_free(View *v)
{
    free((void *)v->gkey);
    free(v->gkl);
    free(v->gsz);
    free(v->goff);
    free(v->gname);
    free((void *)v->rkey);
    free(v->rkl);
    free(v->rhash);
    memset(v, 0, sizeof *v);
}

static uint64_t name_hash(unsigned char cls, const void *key, size_t kl)
{
    unsigned char b[1100];
    if (kl > sizeof b - 1)
        kl = sizeof b - 1;
    b[0] = cls;
    memcpy(b + 1, key, kl);
    return gdl_canon_hash(b, kl + 1);
}

/* Whether a header is an image's and names its parts in their order, each
 * where the one before it ends or later: checked before anything is read or
 * written at one of its offsets. */
static int parts_in_order(const Header *h)
{
    return memcmp(h->magic, MAGIC, 8) == 0 && h->version == VERSION && h->keys_off >= sizeof(Header) &&
           h->keys_off <= h->body_off && h->body_off <= h->pool_off && h->pool_off <= h->refs_off &&
           h->refs_off <= h->bits_off && h->bits_off <= h->total && (h->refs_off - h->pool_off) % PAGE == 0;
}

/* Whether the pool's two parts end where the host blocks start and each of
 * those, its length first, before the list of names. */
static int rest_fits(const unsigned char *p, const Header *h)
{
    uint64_t at = h->host_off, l;

    if (at < h->pool_off || at > h->refs_off || h->pool_len > at - h->pool_off)
        return 0;
    l = (h->pool_len + 7) & ~7ull;
    if (l > at - h->pool_off || h->pool_hi_len > at - h->pool_off - l)
        return 0;
    for (uint32_t i = 0; i < h->nhost; i++) {
        if (h->refs_off - at < 8)
            return 0;
        memcpy(&l, p + at, 8);
        at += 8;
        if (l > h->refs_off - at || ((l + 7) & ~7ull) > h->refs_off - at)
            return 0;
        at += (l + 7) & ~7ull;
    }
    return 1;
}

static int view_open(View *v, const void *p, size_t len)
{
    const unsigned char *k, *end;
    uint64_t off = 0;
    const Header *h = (const Header *)p;

    memset(v, 0, sizeof *v);
    if (len < sizeof(Header) || !parts_in_order(h) || h->total > len || !rest_fits((const unsigned char *)p, h))
        return -1;
    v->p = (const unsigned char *)p;
    v->len = len;
    v->h = h;
    v->ng = h->nglobals;
    v->nr = h->nrefs;
    /* A global's entry is 6 bytes and its name, a reference's 3 and its name. */
    if (v->ng > 1000000u || v->nr > 1000000u || v->ng > (h->body_off - h->keys_off) / 6 ||
        v->nr > (h->bits_off - h->refs_off) / 3)
        return -1;
    v->gkey = (const char **)calloc(v->ng + 1, sizeof(char *));
    v->gkl = (uint16_t *)calloc(v->ng + 1, 2);
    v->gsz = (uint32_t *)calloc(v->ng + 1, 4);
    v->goff = (uint64_t *)calloc(v->ng + 1, 8);
    v->gname = (uint64_t *)calloc(v->ng + 1, 8);
    v->rkey = (const unsigned char **)calloc(v->nr + 1, sizeof(char *));
    v->rkl = (uint16_t *)calloc(v->nr + 1, 2);
    v->rhash = (uint64_t *)calloc(v->nr + 1, 8);
    if (!v->gkey || !v->gkl || !v->gsz || !v->goff || !v->gname || !v->rkey || !v->rkl || !v->rhash)
        return -1;
    k = v->p + h->keys_off;
    end = v->p + h->body_off;
    for (uint32_t i = 0; i < v->ng; i++) {
        if (end - k < 6)
            return -1;
        memcpy(&v->gsz[i], k, 4);
        memcpy(&v->gkl[i], k + 4, 2);
        if (end - k - 6 < v->gkl[i])
            return -1;
        v->gkey[i] = (const char *)k + 6;
        v->gname[i] = gdl_canon_hash(k + 6, v->gkl[i]);
        v->goff[i] = off;
        off += (v->gsz[i] + 7ull) & ~7ull;
        k += 6 + v->gkl[i];
    }
    if (h->body_off + off > h->pool_off)
        return -1;
    k = v->p + h->refs_off;
    end = v->p + h->bits_off;
    for (uint32_t i = 0; i < v->nr; i++) {
        if (end - k < 3)
            return -1;
        memcpy(&v->rkl[i], k + 1, 2);
        if (end - k - 3 < v->rkl[i])
            return -1;
        v->rkey[i] = k + 3;
        v->rhash[i] = name_hash(k[0], k + 3, v->rkl[i]);
        k += 3 + v->rkl[i];
    }
    v->bits = v->p + h->bits_off;
    v->nbits = (size_t)(h->total - h->bits_off);
    v->rest = h->pool_off - h->body_off;
    v->rest_end = h->refs_off - h->body_off;
    return 0;
}

static int vbit(const unsigned char *bits, size_t nbits, uint64_t rel)
{
    uint64_t u = rel / 4;
    return u / 8 < nbits && (bits[u / 8] >> (u % 8)) & 1;
}

static uint64_t mixw(uint64_t h, uint64_t v)
{
    h ^= v * 0xBF58476D1CE4E5B9ull;
    return (h << 31 | h >> 33) * 0x94D049BB133111EBull;
}

/* The hash of n body bytes from rel (n a multiple of 4, rel of 8), its
 * references by the names they point at. */
static uint64_t norm_hash(const View *v, uint64_t rel, size_t n)
{
    const unsigned char *b = v->p + v->h->body_off + rel;
    uint64_t h = 0x243F6A8885A308D3ull ^ (uint64_t)n;
    size_t k = 0;

    while (k + 4 <= n) {
        if (k + 8 <= n && vbit(v->bits, v->nbits, rel + k)) {
            uint64_t c;
            memcpy(&c, b + k, 8);
            if ((int)(c >> 60) == T_REF) {
                uint32_t i = (uint32_t)((c >> 32) & 0x0FFFFFFF);
                h = mixw(h, 0x7E57);
                h = mixw(h, i < v->nr ? v->rhash[i] : 0);
                h = mixw(h, (uint32_t)c);
            } else {
                h = mixw(h, 0x7A6);
                h = mixw(h, c);
            }
            k += 8;
        } else {
            uint32_t w;
            memcpy(&w, b + k, 4);
            h = mixw(h, w);
            k += 4;
        }
    }
    h ^= h >> 31;
    return h * 0xBF58476D1CE4E5B9ull;
}

static uint64_t gpad(uint32_t sz)
{
    return (sz + 7ull) & ~7ull;
}

/* A global over a page is hashed and sent by the page too (CHUNK). */
#define CHUNK PAGE
static uint32_t nchunks(uint32_t sz)
{
    return gpad(sz) > CHUNK ? (uint32_t)((gpad(sz) + CHUNK - 1) / CHUNK) : 0;
}

static size_t chunk_len(uint32_t sz, uint32_t c)
{
    uint64_t n = gpad(sz) - (uint64_t)c * CHUNK;
    return (size_t)(n < CHUNK ? n : CHUNK);
}

static uint32_t rest_pages(const View *v)
{
    return (uint32_t)((v->rest_end - v->rest) / PAGE);
}

typedef struct {
    uint64_t h, norm;
    uint32_t i, sz;
    uint64_t coff; /* a big global's first chunk hash in the digest: 64 bits, a digest can claim any sizes */
} Key8;

static int key8_cmp(const void *a, const void *b)
{
    const Key8 *x = (const Key8 *)a, *y = (const Key8 *)b;
    return x->h < y->h ? -1 : x->h > y->h ? 1 : x->i < y->i ? -1 : x->i > y->i;
}

static const Key8 *key8_find(const Key8 *t, uint32_t n, uint64_t h)
{
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t m = (lo + hi) / 2;
        if (t[m].h < h)
            lo = m + 1;
        else
            hi = m;
    }
    return lo < n && t[lo].h == h ? &t[lo] : NULL;
}

static void put32(Buf *b, uint32_t v)
{
    put(b, &v, 4);
}

static void put64(Buf *b, uint64_t v)
{
    put(b, &v, 8);
}

/* A reader of a digest or delta; ok goes 0 past the end. A count read from
 * one is another console's word: left() says how many items of n bytes are
 * still to come, before anything is allocated or added up for them. */
typedef struct {
    const unsigned char *p, *end;
    int ok;
} Rd;

static const unsigned char *rd(Rd *r, size_t n)
{
    const unsigned char *q = r->p;
    if (!r->ok || (size_t)(r->end - r->p) < n) {
        r->ok = 0;
        return NULL;
    }
    r->p += n;
    return q;
}

static size_t left(const Rd *r, size_t n)
{
    return r->ok ? (size_t)(r->end - r->p) / n : 0;
}

static uint32_t rd32(Rd *r)
{
    uint32_t v = 0;
    const unsigned char *q = rd(r, 4);
    if (q)
        memcpy(&v, q, 4);
    return v;
}

static uint64_t rd64(Rd *r)
{
    uint64_t v = 0;
    const unsigned char *q = rd(r, 8);
    if (q)
        memcpy(&v, q, 8);
    return v;
}

/* The longest image taken from another console. A game's is about 30 MB: the
 * globals, at most the 24 MB pool, the host blocks, 1/32 of those in bits
 * and the names. */
#define IMAGE_MAX (256ull << 20)

#define DIGEST_MAGIC 0x31474944u /* "DIG1" */
#define DELTA_MAGIC 0x31544C44u  /* "DLT1" */

size_t gdl_canon_digest(const void *img, size_t len, unsigned char **out)
{
    View v;
    Buf b = {0};
    uint32_t np;

    *out = NULL;
    if (view_open(&v, img, len)) {
        view_free(&v);
        return 0;
    }
    put32(&b, DIGEST_MAGIC);
    put32(&b, v.ng);
    for (uint32_t i = 0; i < v.ng; i++) {
        put64(&b, v.gname[i]);
        put32(&b, v.gsz[i]);
        put64(&b, norm_hash(&v, v.goff[i], (size_t)gpad(v.gsz[i])));
    }
    np = rest_pages(&v);
    put32(&b, np);
    for (uint32_t k = 0; k < np; k++)
        put64(&b, norm_hash(&v, v.rest + (uint64_t)k * PAGE, PAGE));
    /* The big globals' chunks, in the order of the globals. */
    for (uint32_t i = 0; i < v.ng; i++)
        for (uint32_t c = 0; c < nchunks(v.gsz[i]); c++)
            put64(&b, norm_hash(&v, v.goff[i] + (uint64_t)c * CHUNK, chunk_len(v.gsz[i], c)));
    view_free(&v);
    *out = b.p;
    return b.len;
}

/* nb bits from bit s of src to bit d of dst, ORed in. */
static void bits_copy(unsigned char *dst, size_t dbytes, uint64_t d, const unsigned char *src, size_t sbytes,
                      uint64_t s, uint64_t nb)
{
    for (uint64_t k = 0; k < nb; k++) {
        uint64_t a = s + k, c = d + k;
        if (a / 8 < sbytes && (src[a / 8] >> (a % 8)) & 1 && c / 8 < dbytes)
            dst[c / 8] |= (unsigned char)(1u << (c % 8));
    }
}

static void put_bits(Buf *b, const unsigned char *bits, size_t nbytes, uint64_t s, uint64_t nb)
{
    size_t at = b->len, n = (size_t)((nb + 7) / 8);
    put(b, NULL, n);
    bits_copy(b->p + at, n, 0, bits, nbytes, s, nb);
}

size_t gdl_canon_delta(const void *img, size_t len, const void *digest, size_t dlen, unsigned char **out,
                       uint64_t *expect)
{
    View v;
    Rd r;
    Buf b = {0}, sized = {0}, only = {0};
    Key8 *t = NULL, *pg = NULL;
    const unsigned char *ch;
    uint32_t tn, tp, np, nsame = 0, nlit = 0, nabs = 0, plit = 0, nsized = 0, chsent = 0;
    unsigned char *common = NULL, *flags = NULL, *zeroed = NULL;
    uint64_t lit_bytes = 0, nch = 0;

    *out = NULL;
    r.p = (const unsigned char *)digest;
    r.end = r.p + dlen;
    r.ok = 1;
    if (view_open(&v, img, len) || rd32(&r) != DIGEST_MAGIC || (tn = rd32(&r)) > 1000000u ||
        tn > left(&r, 8 + 4 + 8)) {
        view_free(&v);
        return 0;
    }
    t = (Key8 *)malloc(sizeof(Key8) * ((size_t)tn + 1));
    for (uint32_t i = 0; t && i < tn; i++) {
        t[i].h = rd64(&r);
        t[i].sz = rd32(&r);
        t[i].norm = rd64(&r);
        t[i].i = i;
        t[i].coff = nch;
        nch += nchunks(t[i].sz);
    }
    tp = rd32(&r);
    if (!t || !r.ok || tp > IMAGE_MAX / PAGE || tp > left(&r, 8))
        goto fail;
    pg = (Key8 *)calloc((size_t)tp + 1, sizeof(Key8));
    for (uint32_t k = 0; pg && k < tp; k++) {
        pg[k].h = rd64(&r);
        pg[k].i = k;
    }
    if (!pg || nch > left(&r, 8) || !(ch = rd(&r, 8 * (size_t)nch)))
        goto fail;
    qsort(t, tn, sizeof(Key8), key8_cmp);
    qsort(pg, tp, sizeof(Key8), key8_cmp);
    common = (unsigned char *)calloc((tn + 7) / 8 + 1, 1);
    flags = (unsigned char *)calloc(v.ng + 1, 1); /* 0 the same there, 1 sent, 2 only here */
    zeroed = (unsigned char *)malloc((size_t)v.h->total + 1);
    if (!common || !flags || !zeroed)
        goto fail;

    put32(&b, DELTA_MAGIC);
    put(&b, v.p, sizeof(Header));
    put64(&b, 0); /* the hash to expect, filled in below */
    for (uint32_t i = 0; i < v.ng; i++) {
        const Key8 *m = key8_find(t, tn, v.gname[i]);
        if (!m) {
            flags[i] = 2;
            nabs++;
            put(&only, &v.gkl[i], 2);
            put(&only, v.gkey[i], v.gkl[i]);
            put32(&only, v.gsz[i]);
            continue;
        }
        common[m->i / 8] |= (unsigned char)(1u << (m->i % 8));
        if (m->sz != v.gsz[i]) {
            put32(&sized, m->i);
            put32(&sized, v.gsz[i]);
            nsized++;
        }
        if (m->sz == v.gsz[i] && m->norm == norm_hash(&v, v.goff[i], (size_t)gpad(v.gsz[i]))) {
            nsame++;
        } else {
            flags[i] = m->sz == v.gsz[i] && nchunks(v.gsz[i]) ? 3 : 1; /* 3: by the chunk */
            nlit++;
        }
    }
    put32(&b, tn);
    put(&b, common, (tn + 7) / 8);
    put32(&b, nsized);
    put(&b, sized.p, sized.len);
    put32(&b, nabs);
    put(&b, only.p, only.len);
    put32(&b, v.ng);
    put(&b, flags, v.ng);
    for (uint32_t i = 0; i < v.ng; i++)
        if (flags[i] == 3) {
            /* A bitmap of the chunks that differ, then those. */
            const Key8 *m = key8_find(t, tn, v.gname[i]);
            uint32_t nc = nchunks(v.gsz[i]);
            size_t at = b.len;
            put(&b, NULL, (nc + 7) / 8);
            for (uint32_t c = 0; c < nc; c++) {
                uint64_t rel = v.goff[i] + (uint64_t)c * CHUNK, theirs;
                size_t cl = chunk_len(v.gsz[i], c);
                memcpy(&theirs, ch + 8 * ((size_t)m->coff + c), 8);
                if (theirs == norm_hash(&v, rel, cl))
                    continue;
                b.p[at + c / 8] |= (unsigned char)(1u << (c % 8));
                put(&b, v.p + v.h->body_off + rel, cl);
                put_bits(&b, v.bits, v.nbits, rel / 4, cl / 4);
                lit_bytes += cl;
                chsent++;
            }
        } else if (flags[i] == 1) {
            uint64_t n = gpad(v.gsz[i]);
            put(&b, v.p + v.h->body_off + v.goff[i], (size_t)n);
            put_bits(&b, v.bits, v.nbits, v.goff[i] / 4, n / 4);
            lit_bytes += n;
        }
    /* The rest, by page. */
    np = rest_pages(&v);
    put32(&b, np);
    {
        size_t at = b.len;
        put(&b, NULL, 4 * (size_t)np);
        for (uint32_t k = 0; k < np; k++) {
            uint64_t rel = v.rest + (uint64_t)k * PAGE;
            const Key8 *m = key8_find(pg, tp, norm_hash(&v, rel, PAGE));
            uint32_t src = m ? m->i : 0xFFFFFFFFu;
            memcpy(b.p + at + 4 * (size_t)k, &src, 4);
            if (!m) {
                put(&b, v.p + v.h->body_off + rel, PAGE);
                put_bits(&b, v.bits, v.nbits, rel / 4, PAGE / 4);
                plit++;
            }
        }
    }
    put32(&b, (uint32_t)(v.h->bits_off - v.h->refs_off));
    put(&b, v.p + v.h->refs_off, (size_t)(v.h->bits_off - v.h->refs_off));
    /* The image the other will make: this one with the dead statics only
     * this build has zeroed. */
    memcpy(zeroed, v.p, (size_t)v.h->total);
    for (uint32_t i = 0; i < v.ng; i++)
        if (flags[i] == 2) {
            uint64_t n = gpad(v.gsz[i]);
            memset(zeroed + v.h->body_off + v.goff[i], 0, (size_t)n);
            for (uint64_t u = v.goff[i] / 4; u < (v.goff[i] + n) / 4; u++)
                if (u / 8 < v.nbits)
                    zeroed[v.h->bits_off + u / 8] &= (unsigned char)~(1u << (u % 8));
        }
    *expect = gdl_canon_hash(zeroed, (size_t)v.h->total);
    memcpy(b.p + 4 + sizeof(Header), expect, 8);
    printf("gdl: canon: delta: globals %u the same, %u sent (%llu KB, %u pages of big ones), %u only here, %u of "
           "another size; pages %u of %u sent; %zu KB in all\n",
           nsame, nlit, (unsigned long long)(lit_bytes / 1024), chsent, nabs, nsized, plit, np, b.len / 1024);
    *out = b.p;
fail: /* b is still empty when the digest or the memory falls short */
    free(zeroed);
    free(t);
    free(pg);
    free(common);
    free(flags);
    free(sized.p);
    free(only.p);
    view_free(&v);
    return b.len;
}

typedef struct {
    const char *key;
    uint16_t kl;
    uint32_t sz;
    int own; /* the own image's global, -1 none */
} Entry;

static int entry_cmp(const void *a, const void *b)
{
    const Entry *x = (const Entry *)a, *y = (const Entry *)b;
    size_t n = x->kl < y->kl ? x->kl : y->kl;
    int c = memcmp(x->key, y->key, n);
    return c ? c : (x->kl > y->kl) - (x->kl < y->kl);
}

/* The references in [rel, rel + n) of a made image, from the own list's
 * numbers to the host's. */
static int renumber(unsigned char *img, const Header *h, uint64_t rel, uint64_t n, const int32_t *map, uint32_t nmap)
{
    const unsigned char *bits = img + h->bits_off;
    size_t nbits = (size_t)(h->total - h->bits_off);
    unsigned char *b = img + h->body_off + rel;
    for (uint64_t k = 0; k + 4 <= n;) {
        if (k + 8 <= n && vbit(bits, nbits, rel + k)) {
            uint64_t c;
            memcpy(&c, b + k, 8);
            if ((int)(c >> 60) == T_REF) {
                uint32_t i = (uint32_t)((c >> 32) & 0x0FFFFFFF);
                if (i >= nmap || map[i] < 0)
                    return -1;
                c = TAG(T_REF, (uint32_t)map[i], (uint32_t)c);
                memcpy(b + k, &c, 8);
            }
            k += 8;
        } else {
            k += 4;
        }
    }
    return 0;
}

size_t gdl_canon_apply(const void *own, size_t olen, const void *delta, size_t dlen, unsigned char **out)
{
    View v, hv;
    Rd r;
    Header h;
    uint64_t expect;
    uint32_t tn, nsized, nonly, ng, np, rlen, ne = 0;
    const unsigned char *common, *flags, *refs, *q;
    Entry *e = NULL;
    int32_t *map = NULL;
    uint32_t *size = NULL;
    unsigned char *img = NULL, *to;
    const char *why = "the delta is cut short";
    Key8 *ht = NULL;

    *out = NULL;
    memset(&hv, 0, sizeof hv);
    r.p = (const unsigned char *)delta;
    r.end = r.p + dlen;
    r.ok = 1;
    if (view_open(&v, own, olen) || rd32(&r) != DELTA_MAGIC || !(q = rd(&r, sizeof h))) {
        why = "this console's image or the delta doesn't open";
        goto fail;
    }
    memcpy(&h, q, sizeof h);
    expect = rd64(&r);
    tn = rd32(&r);
    /* The whole header now: what is written at its offsets below, the list
     * of names over nothing but its own part, goes in before view_open
     * checks the image that comes of it. */
    if (!r.ok || tn != v.ng || !parts_in_order(&h) || h.total > IMAGE_MAX || h.nglobals > 1000000u ||
        h.nglobals > tn + left(&r, 2 + 4)) {
        why = "the delta is for another image";
        goto fail;
    }
    common = rd(&r, (tn + 7) / 8);
    nsized = rd32(&r);
    if (!r.ok)
        goto fail;
    /* The host's names: the own ones it has too (some of another size)
     * and the ones only it has, in the order of their names. */
    e = (Entry *)calloc((size_t)h.nglobals + 1, sizeof(Entry));
    size = (uint32_t *)malloc(sizeof(uint32_t) * ((size_t)tn + 1));
    if (!e || !size) {
        why = "there's no memory for it";
        goto fail;
    }
    for (uint32_t i = 0; i < tn; i++)
        size[i] = v.gsz[i];
    for (uint32_t k = 0; k < nsized && r.ok; k++) {
        uint32_t i = rd32(&r), s = rd32(&r);
        if (i < tn)
            size[i] = s;
    }
    for (uint32_t i = 0; i < tn; i++)
        if ((common[i / 8] >> (i % 8)) & 1) {
            if (ne == h.nglobals) {
                why = "the host's names don't add up";
                goto fail;
            }
            e[ne].key = v.gkey[i];
            e[ne].kl = v.gkl[i];
            e[ne].sz = size[i];
            e[ne].own = (int)i;
            ne++;
        }
    nonly = rd32(&r);
    for (uint32_t k = 0; k < nonly && r.ok; k++) {
        uint16_t kl = 0;
        if ((q = rd(&r, 2)) != NULL)
            memcpy(&kl, q, 2);
        if (ne == h.nglobals) {
            why = "the host's names don't add up";
            goto fail;
        }
        e[ne].kl = kl;
        e[ne].key = (const char *)rd(&r, kl);
        e[ne].sz = rd32(&r);
        e[ne].own = -1;
        ne++;
    }
    if (!r.ok || ne != h.nglobals) {
        why = "the host's names don't add up";
        goto fail;
    }
    qsort(e, ne, sizeof(Entry), entry_cmp);
    /* The image as the host made it: the header, the names, ... */
    img = (unsigned char *)calloc((size_t)h.total + 1, 1);
    if (!img) {
        why = "there's no memory for it";
        goto fail;
    }
    memcpy(img, &h, sizeof h);
    to = img + h.keys_off;
    for (uint32_t i = 0; i < ne; i++) {
        if (img + h.body_off - to < 6 + e[i].kl) {
            why = "the host's names don't fit";
            goto fail;
        }
        memcpy(to, &e[i].sz, 4);
        memcpy(to + 4, &e[i].kl, 2);
        memcpy(to + 6, e[i].key, e[i].kl);
        to += 6 + e[i].kl;
    }
    ng = rd32(&r);
    flags = rd(&r, ng);
    if (!r.ok || ng != ne)
        goto fail;
    /* ... its list of names, read first: the own references are
     * renumbered by it ... */
    {
        Rd s = r;
        const unsigned char *srcs;
        for (uint32_t i = 0; i < ne; i++)
            if (flags[i] == 1 && !rd(&s, (size_t)(gpad(e[i].sz) + (gpad(e[i].sz) / 4 + 7) / 8)))
                goto fail;
            else if (flags[i] == 3) {
                uint32_t nc = nchunks(e[i].sz);
                const unsigned char *bm = rd(&s, (nc + 7) / 8);
                if (!bm || !nc)
                    goto fail;
                for (uint32_t c = 0; c < nc; c++)
                    if ((bm[c / 8] >> (c % 8)) & 1 && !rd(&s, chunk_len(e[i].sz, c) + (chunk_len(e[i].sz, c) / 4 + 7) / 8))
                        goto fail;
            }
        np = rd32(&s);
        if (!s.ok || (uint64_t)np * PAGE != h.refs_off - h.pool_off || !(srcs = rd(&s, 4 * (size_t)np)))
            goto fail;
        for (uint32_t k = 0; k < np; k++) {
            uint32_t src;
            memcpy(&src, srcs + 4 * (size_t)k, 4);
            if (src == 0xFFFFFFFFu && !rd(&s, PAGE + PAGE / 32))
                goto fail;
        }
        rlen = rd32(&s);
        refs = rd(&s, rlen);
        if (!s.ok || rlen != h.bits_off - h.refs_off)
            goto fail;
        memcpy(img + h.refs_off, refs, rlen);
    }
    if (view_open(&hv, img, (size_t)h.total)) {
        why = "the host's image doesn't open";
        goto fail;
    }
    /* Each own name's number in the host's list. */
    ht = (Key8 *)malloc(sizeof(Key8) * ((size_t)hv.nr + 1));
    map = (int32_t *)malloc(sizeof(int32_t) * ((size_t)v.nr + 1));
    if (!ht || !map) {
        why = "there's no memory for it";
        goto fail;
    }
    for (uint32_t i = 0; i < hv.nr; i++) {
        ht[i].h = hv.rhash[i];
        ht[i].i = i;
    }
    qsort(ht, hv.nr, sizeof(Key8), key8_cmp);
    for (uint32_t i = 0; i < v.nr; i++) {
        const Key8 *m = key8_find(ht, hv.nr, v.rhash[i]);
        map[i] = m ? (int32_t)m->i : -1;
    }
    /* ... the globals, ... */
    {
        unsigned char *bits = img + h.bits_off;
        size_t nbits = (size_t)(h.total - h.bits_off);
        for (uint32_t i = 0; i < ne; i++) {
            uint64_t n = gpad(e[i].sz), at = hv.goff[i];
            if (flags[i] == 1) {
                const unsigned char *d = rd(&r, (size_t)n), *db = rd(&r, (size_t)((n / 4 + 7) / 8));
                if (!r.ok)
                    goto fail;
                memcpy(img + h.body_off + at, d, (size_t)n);
                bits_copy(bits, nbits, at / 4, db, (size_t)((n / 4 + 7) / 8), 0, n / 4);
            } else if (flags[i] == 0 || flags[i] == 3) {
                /* The own global, renumbered, and for 3 the chunks sent
                 * in place of its own. Those aren't renumbered: where the
                 * two games differ, this one can point at a name nothing in
                 * the host's image does. */
                int o = e[i].own;
                uint32_t nc = flags[i] == 3 ? nchunks(e[i].sz) : 0;
                const unsigned char *bm = nc ? rd(&r, (nc + 7) / 8) : NULL;
                if (o < 0 || gpad(v.gsz[o]) != n || (flags[i] == 3 && !bm)) {
                    why = "a global the host says this console has isn't here";
                    goto fail;
                }
                memcpy(img + h.body_off + at, v.p + v.h->body_off + v.goff[o], (size_t)n);
                bits_copy(bits, nbits, at / 4, v.bits, v.nbits, v.goff[o] / 4, n / 4);
                why = "a global points at a name the host's list lacks";
                if (!nc && renumber(img, &h, at, n, map, v.nr))
                    goto fail;
                for (uint32_t c = 0; c < nc; c++) {
                    size_t cl = chunk_len(e[i].sz, c), bl = (cl / 4 + 7) / 8;
                    uint64_t ca = at + (uint64_t)c * CHUNK;
                    const unsigned char *d, *db;
                    if (!((bm[c / 8] >> (c % 8)) & 1)) {
                        if (renumber(img, &h, ca, cl, map, v.nr))
                            goto fail;
                        continue;
                    }
                    d = rd(&r, cl);
                    db = rd(&r, bl);
                    if (!r.ok) {
                        why = "the delta is cut short";
                        goto fail;
                    }
                    memcpy(img + h.body_off + ca, d, cl);
                    for (uint64_t u = ca / 4; u < (ca + cl) / 4; u++)
                        if (u / 8 < nbits)
                            bits[u / 8] &= (unsigned char)~(1u << (u % 8));
                    bits_copy(bits, nbits, ca / 4, db, bl, 0, cl / 4);
                }
                why = "the delta is cut short";
            }
        }
        /* ... and the rest, by page. */
        np = rd32(&r);
        {
            const unsigned char *srcs = rd(&r, 4 * (size_t)np);
            uint32_t ownp = rest_pages(&v);
            for (uint32_t k = 0; k < np && r.ok; k++) {
                uint32_t src;
                uint64_t at = hv.rest + (uint64_t)k * PAGE;
                memcpy(&src, srcs + 4 * (size_t)k, 4);
                if (src == 0xFFFFFFFFu) {
                    const unsigned char *d = rd(&r, PAGE), *db = rd(&r, PAGE / 32);
                    if (!r.ok)
                        goto fail;
                    memcpy(img + h.body_off + at, d, PAGE);
                    bits_copy(bits, nbits, at / 4, db, PAGE / 32, 0, PAGE / 4);
                } else if (src < ownp) {
                    uint64_t from = v.rest + (uint64_t)src * PAGE;
                    memcpy(img + h.body_off + at, v.p + v.h->body_off + from, PAGE);
                    bits_copy(bits, nbits, at / 4, v.bits, v.nbits, from / 4, PAGE / 4);
                    if (renumber(img, &h, at, PAGE, map, v.nr)) {
                        why = "a page points at a name the host's list lacks";
                        goto fail;
                    }
                } else {
                    goto fail;
                }
            }
        }
    }
    if (!r.ok)
        goto fail;
    if (gdl_canon_hash(img, (size_t)h.total) != expect) {
        why = "the image made here has another hash than the host's";
        goto fail;
    }
    free(e);
    free(size);
    free(map);
    free(ht);
    view_free(&v);
    view_free(&hv);
    *out = img;
    return (size_t)h.total;
fail:
    printf("gdl: canon: the host's image can't be made here: %s\n", why);
    free(e);
    free(size);
    free(map);
    free(ht);
    free(img);
    view_free(&v);
    view_free(&hv);
    return 0;
}

/* ---- The frame hook ---------------------------------------------------- */

static int on = -1;
static unsigned every;
static char dir[512];
static uint64_t roundtrip_at;
static uint64_t put_at, spoil_at; /* GDL_CANON_PUT=F:<image>, GDL_CANON_SPOIL=K (tests) */
static int spoil_queue;           /* GDL_CANON_SPOIL=K:queue: the sound queue emptied, nothing else */
static char put_path[512];
static uint64_t digest_at; /* GDL_CANON_DIGEST=F:<file> (tests) */
static uint64_t digest_every, digest_from; /* GDL_CANON_DIGEST=every:N[@F]:<dir> */
static char digest_path[512];
static uint64_t peek_at; /* GDL_CANON_PEEK=F:<keys file> (tests) */
static char peek_path[512];

void gdl_statehash_spoil_lasting(void); /* statehash.c */
extern int audQuePos[2];                /* audio_whole.c: sounds waiting in each queue */
void gdl_smooth_cancel(void);   /* rollback_smooth.c */
void gdl_mb_rewalk(void);       /* patches.txt, mb_main.cpp */

static void setup(void)
{
    const char *e = getenv("GDL_CANON_DUMP");
    const char *t = getenv("GDL_CANON_ROUNDTRIP");
    on = 0;
    if (e && *e) {
        unsigned n = 0;
        int used = 0;
        if (sscanf(e, "every:%u:%n", &n, &used) == 1 && n && used) {
            every = n;
            snprintf(dir, sizeof dir, "%s", e + used);
            on = 1;
        } else {
            printf("gdl: canon: GDL_CANON_DUMP=every:N:<dir>\n");
        }
    }
    if (t && *t) {
        roundtrip_at = strtoull(t, NULL, 10);
        on = 1;
    }
    t = getenv("GDL_CANON_PUT");
    if (t && *t) {
        int used = 0;
        unsigned long long f = 0;
        if (sscanf(t, "%llu:%n", &f, &used) == 1 && f && used) {
            put_at = f;
            snprintf(put_path, sizeof put_path, "%s", t + used);
            on = 1;
        } else {
            printf("gdl: canon: GDL_CANON_PUT=<frame>:<image>\n");
        }
    }
    t = getenv("GDL_CANON_SPOIL");
    if (t && *t) {
        spoil_at = strtoull(t, NULL, 10);
        spoil_queue = strstr(t, ":queue") != NULL;
        on = 1;
    }
    t = getenv("GDL_CANON_DIGEST");
    if (t && *t) {
        int used = 0;
        unsigned long long f = 0;
        unsigned long long n = 0, from = 0;
        if (sscanf(t, "every:%llu@%llu:%n", &n, &from, &used) == 2 && n && used) {
            digest_every = n;
            digest_from = from;
            snprintf(digest_path, sizeof digest_path, "%s", t + used);
            on = 1;
        } else if ((used = 0, sscanf(t, "every:%llu:%n", &n, &used) == 1) && n && used) {
            digest_every = n;
            snprintf(digest_path, sizeof digest_path, "%s", t + used);
            on = 1;
        } else if ((used = 0, sscanf(t, "%llu:%n", &f, &used) == 1) && f && used) {
            digest_at = f;
            snprintf(digest_path, sizeof digest_path, "%s", t + used);
            on = 1;
        } else {
            printf("gdl: canon: GDL_CANON_DIGEST=<frame>:<file> or every:N[@from]:<dir>\n");
        }
    }
    t = getenv("GDL_CANON_PEEK");
    if (t && *t) {
        int used = 0;
        unsigned long long f = 0;
        if (sscanf(t, "%llu:%n", &f, &used) == 1 && f && used) {
            peek_at = f;
            snprintf(peek_path, sizeof peek_path, "%s", t + used);
            on = 1;
        }
    }
}

static int view_open(View *v, const void *p, size_t len);
static void view_free(View *v);
static int vbit(const unsigned char *bits, size_t nbits, uint64_t rel);

/* GDL_CANON_PEEK (tests): at frame f's end, the image's bytes of the
 * globals whose table keys the file lists (one a line), as text, to
 * <file>.out: a word a line, a tagged reference by the hash of the name it
 * points at, so two builds' files can be diffed (a digest only says that a
 * global differs). */
static void write_peek(uint64_t f)
{
    unsigned char *img = NULL;
    size_t n = make_image(f, &img, NULL);
    char out[600], key[64];
    FILE *in = fopen(peek_path, "r"), *o;
    View v;
    int found = 0;

    snprintf(out, sizeof out, "%s.out", peek_path);
    o = fopen(out, "w");
    if (!n || !in || !o || view_open(&v, img, n)) {
        printf("gdl: canon: peek at %llu: FAILED (image %zu, keys %s, out %s)\n", (unsigned long long)f, n,
               in ? "ok" : peek_path, o ? "ok" : out);
        if (in)
            fclose(in);
        if (o)
            fclose(o);
        free(img);
        return;
    }
    while (fscanf(in, "%63s", key) == 1) {
        uint64_t want = gdl_canon_hash(key, strlen(key));
        for (uint32_t i = 0; i < v.ng; i++) {
            const unsigned char *b;
            if (v.gname[i] != want)
                continue;
            found++;
            fprintf(o, "global %s %u\n", key, v.gsz[i]);
            b = v.p + v.h->body_off + v.goff[i];
            for (uint64_t k = 0; k + 4 <= v.gsz[i];) {
                uint64_t rel = v.goff[i] + k;
                if (k + 8 <= v.gsz[i] && vbit(v.bits, v.nbits, rel)) {
                    uint64_t c;
                    memcpy(&c, b + k, 8);
                    if ((int)(c >> 60) == T_REF) {
                        uint32_t r = (uint32_t)((c >> 32) & 0x0FFFFFFF);
                        fprintf(o, "%llx ref %016llx+%x\n", (unsigned long long)k,
                                (unsigned long long)(r < v.nr ? v.rhash[r] : 0), (unsigned)(uint32_t)c);
                    } else {
                        fprintf(o, "%llx tag %016llx\n", (unsigned long long)k, (unsigned long long)c);
                    }
                    k += 8;
                } else {
                    uint32_t w;
                    memcpy(&w, b + k, 4);
                    fprintf(o, "%llx %08x\n", (unsigned long long)k, w);
                    k += 4;
                }
            }
        }
    }
    fclose(in);
    fclose(o);
    view_free(&v);
    free(img);
    printf("gdl: canon: peek at %llu: %d globals to %s\n", (unsigned long long)f, found, out);
    fflush(stdout);
}

/* GDL_CANON_DIGEST (tests): at frame f's end, the digest a live copy's
 * joiner sends (each global's name hash, size and hash, the pool's page
 * hashes, the big globals' chunk hashes), written to a file. Two builds'
 * digests of the same pads and frame say which globals and pages differ
 * without moving a whole image (tools/scripts/canon_digest_diff.py). */
static void write_digest(uint64_t f)
{
    unsigned char *img = NULL, *dg = NULL;
    size_t n = make_image(f, &img, NULL), dn = n ? gdl_canon_digest(img, n, &dg) : 0;
    char path[700];
    FILE *fp;
    int ok;
    if (digest_every)
        snprintf(path, sizeof path, "%s/d-%06llu.dig", digest_path, (unsigned long long)f);
    else
        snprintf(path, sizeof path, "%s", digest_path);
    fp = dn ? fopen(path, "wb") : NULL;
    ok = fp && fwrite(dg, 1, dn, fp) == dn;
    if (fp && fclose(fp))
        ok = 0;
    printf("gdl: canon: digest at %llu: %s (%zu KB, image %zu KB)\n", (unsigned long long)f,
           ok ? path : "FAILED", dn / 1024, n / 1024);
    fflush(stdout);
    free(img);
    free(dg);
}

/* GDL_CANON_PUT (tests, tools/scripts/livecopy_check.py): at frame f's end,
 * another run's image of the same frame (another build's too) goes in the
 * way a live copy puts it in: this run's image, its digest, the other
 * image's delta against it, the other image made from the delta and this
 * one, then restored. The log says how much a copy would have sent. */
static void put_other(uint64_t f)
{
    FILE *fp = fopen(put_path, "rb");
    unsigned char *other = NULL, *mine = NULL, *dg = NULL, *dl = NULL, *made = NULL;
    size_t on_ = 0, mn, dn = 0, ln = 0, an = 0;
    uint64_t expect = 0;
    long sz;
    int rc = -1;

    if (!fp) {
        printf("gdl: canon: put at %llu: can't open %s\n", (unsigned long long)f, put_path);
        return;
    }
    fseek(fp, 0, SEEK_END);
    sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz > 0 && (other = (unsigned char *)malloc((size_t)sz)) != NULL)
        on_ = fread(other, 1, (size_t)sz, fp);
    fclose(fp);
    mn = make_image(f, &mine, NULL);
    if (mn && on_)
        dn = gdl_canon_digest(mine, mn, &dg);
    if (dn)
        ln = gdl_canon_delta(other, on_, dg, dn, &dl, &expect);
    if (ln)
        an = gdl_canon_apply(mine, mn, dl, ln, &made);
    if (an)
        rc = gdl_canon_restore(made, an);
    if (!rc) {
        gdl_smooth_cancel();
        gdl_mb_rewalk();
    }
    printf("gdl: canon: put at %llu: %s; image %zu KB here, %zu KB the other's; digest %zu KB, delta %zu KB; "
           "made %s\n", (unsigned long long)f, rc ? "FAILED" : "the other image is in", mn / 1024, on_ / 1024,
           dn / 1024, ln / 1024, an ? (gdl_canon_hash(made, an) == expect ? "and checked" : "wrong") : "none");
    fflush(stdout);
    free(other);
    free(mine);
    free(dg);
    free(dl);
    free(made);
}

/* Scribbles over every byte the image puts back but the local words and
 * the holes (put_back keeps the live ones there). */
static void scribble(const unsigned char *img)
{
    const Header *h = (const Header *)img;
    unsigned char *tmp;
    const unsigned char *p = img + h->keys_off;
    const unsigned char *bits = img + h->bits_off;
    size_t off = 0;

    for (uint32_t i = 0; i < h->nglobals; i++) {
        char key[1024];
        uint32_t sz;
        uint16_t kl;
        Sym *sym;
        memcpy(&sz, p, 4);
        memcpy(&kl, p + 4, 2);
        if (kl >= sizeof key)
            return;
        memcpy(key, p + 6, kl);
        key[kl] = 0;
        p += 6 + kl;
        sym = by_name(NULL, gl, ngl, key);
        if (sym && sym->size == sz) {
            tmp = (unsigned char *)malloc(sz ? sz : 1);
            memcpy(tmp, (void *)sym->addr, sz);
            for (size_t k = 0; k < sz; k++) {
                size_t u = (off + k) / 4;
                if (!((off + k) & 3) && k + 8 <= sz && bits[u / 8] & (1u << (u % 8))) {
                    uint64_t c;
                    memcpy(&c, img + h->body_off + off + k, 8);
                    if ((int)(c >> 60) == T_LOCAL) {
                        k += 7;
                        continue;
                    }
                }
                tmp[k] = 0xA5;
            }
            {
                FieldSave fs; /* the field holes keep this process's bytes */
                fs.n = 0;
                each_field_hole(key, sym->addr, sym->addr, sz, save_field, &fs);
                fs.n = 0;
                each_field_hole(key, sym->addr, (uintptr_t)tmp, sz, load_field, &fs);
            }
            put_game((void *)sym->addr, tmp, sz);
            free(tmp);
        }
        off += (sz + 7) & ~(size_t)7;
    }
}

/* Masked copies of the regions, for comparing before and after. */
static size_t regions_copy(unsigned char **out)
{
    GdlNetRegion reg[GDL_NET_MAX_REGIONS];
    int n = gdl_netstate_regions(reg, GDL_NET_MAX_REGIONS);
    size_t total = 0, at = 0;
    for (int i = 0; i < n; i++)
        total += reg[i].len;
    *out = (unsigned char *)malloc(total ? total : 1);
    for (int i = 0; i < n; i++) {
        memcpy(*out + at, reg[i].addr, reg[i].len);
        gdl_netstate_mask(*out + at, (uintptr_t)reg[i].addr, reg[i].len);
        at += reg[i].len;
    }
    return total;
}

/* The round trip's differences, by global (or region and offset), for
 * the log: the first few. */
static void where_differ(const unsigned char *x, const unsigned char *y, size_t len)
{
    GdlNetRegion reg[GDL_NET_MAX_REGIONS];
    int n = gdl_netstate_regions(reg, GDL_NET_MAX_REGIONS), shown = 0;
    size_t at = 0;
    for (int i = 0; i < n && shown < 12; i++) {
        for (size_t k = 0; k < reg[i].len && at + k < len && shown < 12; k++)
            if (x[at + k] != y[at + k]) {
                uintptr_t a = (uintptr_t)reg[i].addr + k;
                Sym *sym = holder(gl_addr, NULL, ngl, a, 0);
                if (sym && getenv("GDL_CANON_DEBUG") && !((a - sym->addr) & 7)) {
                    uint64_t u, w;
                    memcpy(&u, x + at + k, 8);
                    memcpy(&w, y + at + k, 8);
                    printf("gdl: canon:   %s +0x%zX: %016llX, after %016llX\n", sym->key, (size_t)(a - sym->addr),
                           (unsigned long long)u, (unsigned long long)w);
                } else if (sym)
                    printf("gdl: canon:   %s +0x%zX: %02X, after %02X\n", sym->key, (size_t)(a - sym->addr),
                           x[at + k], y[at + k]);
                else
                    printf("gdl: canon:   region %d (kind %d) +0x%zX: %02X, after %02X\n", i, reg[i].kind, k,
                           x[at + k], y[at + k]);
                shown++;
            }
        at += reg[i].len;
    }
}

void gdl_canon_frame(uint64_t frame)
{
    static int pool_noted, nwatch = -1;
    static uint32_t watch_off[16];

    if (!pool_noted && lbl_00B89168) {
        /* GDL_READ_LOG's destinations as pool offsets (xapi/file.c). */
        void gdl_read_log_note(const char *line);
        char line[64];
        snprintf(line, sizeof(line), "pool %llx", (unsigned long long)(uintptr_t)lbl_00B89168);
        gdl_read_log_note(line);
        pool_noted = 1;
    }
    if (nwatch < 0) {
        /* GDL_READ_WATCH=<hex pool offset>,...: a line in the read log at
         * each frame one of these pool words changes. */
        const char *w = getenv("GDL_READ_WATCH");
        nwatch = 0;
        while (w && *w && nwatch < 16) {
            char *end;
            watch_off[nwatch++] = (uint32_t)strtoul(w, &end, 16) & ~3u;
            w = *end == ',' ? end + 1 : "";
        }
    }
    if (nwatch && lbl_00B89168) {
        extern uintptr_t gdl_watch_addr[16]; /* xapi/file.c */
        extern int gdl_watch_n;
        void gdl_watch_check(const char *where);
        static char where[32];
        if (!gdl_watch_n) {
            for (int i = 0; i < nwatch; i++)
                gdl_watch_addr[i] = (uintptr_t)lbl_00B89168 + watch_off[i];
            gdl_watch_n = nwatch;
        }
        snprintf(where, sizeof(where), "frame %llu", (unsigned long long)frame);
        gdl_watch_check(where);
    }
    if (on < 0)
        setup();
    if (!on || lbl_00BCDF8C != 9)
        return;
    if (spoil_at && frame == spoil_at) {
        printf("gdl: canon: GDL_CANON_SPOIL: frame %llu's state spoiled on purpose\n", (unsigned long long)frame);
        if (spoil_queue)
            audQuePos[0] = audQuePos[1] = 0;
        else
            gdl_statehash_spoil_lasting();
    }
    if (put_at && frame == put_at) {
        put_other(frame);
        printf("gdl: canon: %d sounds waiting after the put\n", audQuePos[0] + audQuePos[1]);
    }
    if ((digest_at && frame == digest_at) ||
        (digest_every && frame >= digest_from && (frame - digest_from) % digest_every == 0))
        write_digest(frame);
    if (peek_at && frame == peek_at)
        write_peek(frame);
    if (every && frame % every == 0) {
        static int idx_done;
        char path[700];
        unsigned char *img = NULL;
        FILE *idx = NULL, *f;
        size_t n;
        if (!idx_done) {
            snprintf(path, sizeof path, "%s/canon.idx", dir);
            idx = fopen(path, "w");
            idx_done = 1;
        }
        n = make_image(frame, &img, idx);
        if (idx)
            fclose(idx);
        snprintf(path, sizeof path, "%s/canon-%06llu.bin", dir, (unsigned long long)frame);
        if (n && (f = fopen(path, "wb"))) {
            fwrite(img, 1, n, f);
            fclose(f);
            printf("gdl: canon: image at frame %llu, %d sounds waiting\n", (unsigned long long)frame,
                   audQuePos[0] + audQuePos[1]);
        } else if (n) {
            printf("gdl: canon: can't write %s\n", path);
        }
        free(img);
    }
    if (roundtrip_at && frame == roundtrip_at) {
        unsigned char *img = NULL, *before = NULL, *after = NULL;
        size_t n = make_image(frame, &img, NULL), a, b;
        int rc;
        Restore r;
        if (!n)
            return;
        a = regions_copy(&before);
        rc = restore_begin(&r, img, n);
        if (!rc) {
            scribble(img);
            rc = restore_apply(&r);
        }
        b = regions_copy(&after);
        if (rc || a != b) {
            printf("gdl: canon: round trip at %llu: restore %d, %zu bytes before, %zu after\n",
                   (unsigned long long)frame, rc, a, b);
        } else {
            size_t diff = 0, first = (size_t)-1;
            for (size_t i = 0; i < a; i++)
                if (before[i] != after[i]) {
                    if (first == (size_t)-1)
                        first = i;
                    diff++;
                }
            if (diff) {
                printf("gdl: canon: round trip at %llu: %zu bytes differ, the first at region offset %zu\n",
                       (unsigned long long)frame, diff, first);
                where_differ(before, after, a);
            }
            else
                printf("gdl: canon: round trip at %llu: memory as it was (%zu bytes)\n",
                       (unsigned long long)frame, a);
        }
        fflush(stdout);
        free(img);
        free(before);
        free(after);
    }
}
