/* The session's saves, in memory (savestore.h, docs/netplay.md "Each
 * player's own characters"). */
#include "savestore.h"

#include "xdk/xapi.h"
#include "xapi_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENTS 64
#define FILE_MAX (64u * 1024u)
#define PATH_LEN 48
#define XSV_SIZE (20u + GDL_CHAR_SIZE)

struct GdlMemFile {
    int used, dir;
    char path[PATH_LEN]; /* "U:\000000000030\GAME.XSV", upper case */
    unsigned char *data;
    uint32_t size;
};

static GdlMemFile ents[ENTS];
static int active;
static unsigned my_seat;
static uint8_t slot_owner[GDL_CHAR_SLOTS];
static int real_of[GDL_CHAR_SLOTS]; /* this console's own save slot, -1 none yet, -2 none free */

/* What gdl_store_mine read: this console's own characters, by its save
 * slot, as checked records' bodies. */
static uint8_t mine_mask;
static unsigned mine_seat = GDL_STORE_NOBODY;
static unsigned char mine_body[GDL_CHAR_SLOTS][GDL_CHAR_SIZE];

/* Paths ---------------------------------------------------------------- */

/* "u:/000000000030//game.xsv" to "U:\000000000030\GAME.XSV"; a drive
 * root is "U:". -1 for anything else, "." and ".." among them. */
static int norm(const char *in, char out[PATH_LEN])
{
    size_t n = 2;

    if (!in || !isalpha((unsigned char)in[0]) || in[1] != ':')
        return -1;
    out[0] = (char)toupper((unsigned char)in[0]);
    out[1] = ':';
    in += 2;
    while (*in) {
        const char *s;
        size_t k;
        while (*in == '\\' || *in == '/')
            in++;
        if (!*in)
            break;
        s = in;
        while (*in && *in != '\\' && *in != '/')
            in++;
        k = (size_t)(in - s);
        if ((k == 1 && s[0] == '.') || (k == 2 && s[0] == '.' && s[1] == '.'))
            return -1;
        if (n + 1 + k >= PATH_LEN)
            return -1;
        out[n++] = '\\';
        for (size_t i = 0; i < k; i++) {
            unsigned char c = (unsigned char)s[i];
            if (c < 0x20 || c == ':')
                return -1;
            out[n++] = (char)toupper(c);
        }
    }
    out[n] = 0;
    return 0;
}

static GdlMemFile *find(const char *path)
{
    for (int i = 0; i < ENTS; i++)
        if (ents[i].used && strcmp(ents[i].path, path) == 0)
            return &ents[i];
    return NULL;
}

static GdlMemFile *add(const char *path, int dir)
{
    for (int i = 0; i < ENTS; i++)
        if (!ents[i].used) {
            memset(&ents[i], 0, sizeof(ents[i]));
            ents[i].used = 1;
            ents[i].dir = dir;
            snprintf(ents[i].path, PATH_LEN, "%s", path);
            return &ents[i];
        }
    return NULL;
}

static void drop(GdlMemFile *e)
{
    free(e->data);
    memset(e, 0, sizeof(*e));
}

/* A path's folder exists: the drive root always does. */
static int parent_ok(const char *path)
{
    char p[PATH_LEN];
    char *slash;

    snprintf(p, sizeof(p), "%s", path);
    slash = strrchr(p, '\\');
    if (!slash)
        return 0;
    *slash = 0;
    if (strlen(p) == 2)
        return 1;
    {
        GdlMemFile *d = find(p);
        return d && d->dir;
    }
}

static int put_file(const char *path, const void *data, size_t n)
{
    GdlMemFile *e = find(path);

    if (!e && !(e = add(path, 0)))
        return -1;
    free(e->data);
    e->data = n ? (unsigned char *)malloc(n) : NULL;
    if (n && !e->data) {
        drop(e);
        return -1;
    }
    if (n)
        memcpy(e->data, data, n);
    e->size = (uint32_t)n;
    return 0;
}

static void slot_dir(int slot, char out[13])
{
    WCHAR name[2] = {(WCHAR)('0' + slot), 0};
    gdl_save_dir_name(name, out);
}

/* The slot whose folder this is, or -1. */
static int slot_of_dir(const char *dir)
{
    char d[13];
    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        slot_dir(s, d);
        if (strcmp(d, dir) == 0)
            return s;
    }
    return -1;
}

/* This console's own saves ---------------------------------------------- */

static int read_host(const char *path, unsigned char *buf, size_t want)
{
    FILE *f = fopen(path, "rb");
    size_t got;

    if (!f)
        return -1;
    got = fread(buf, 1, want, f);
    fclose(f);
    return got == want ? 0 : -1;
}

/* Real slot s's body, if it has a save the game would load (its
 * signature matches); its folder's time in *mtime. */
static int read_real(int s, unsigned char body[GDL_CHAR_SIZE], int64_t *mtime)
{
    static unsigned char xsv[XSV_SIZE];
    char d[13], xbox[64], path[GDL_PATH_MAX + 8];
    unsigned char sig[20];
    GdlPath p;

    slot_dir(s, d);
    snprintf(xbox, sizeof(xbox), "U:\\%s", d);
    if (gdl_xapi_resolve(xbox, &p) != 0 || p.kind != GDL_PATH_HOST || !gdl_host_is_dir(p.host_path))
        return -1;
    *mtime = gdl_host_mtime(p.host_path);
    snprintf(path, sizeof(path), "%s/Game.xsv", p.host_path);
    gdl_host_join_ci(path, sizeof(path), p.host_path, "Game.xsv");
    if (read_host(path, xsv, sizeof(xsv)) != 0) {
        /* Between the two renames of a save (hostfs.c gdl_host_commit). */
        strcat(path, ".bak");
        if (read_host(path, xsv, sizeof(xsv)) != 0)
            return -1;
    }
    gdl_save_sign(xsv + 20, GDL_CHAR_SIZE, sig);
    if (memcmp(sig, xsv, 20) != 0)
        return -1;
    memcpy(body, xsv + 20, GDL_CHAR_SIZE);
    return 0;
}

int gdl_store_mine(unsigned seat, unsigned char *recs)
{
    static unsigned char body[GDL_CHAR_SIZE];
    int have[GDL_CHAR_SLOTS], n = 0;
    int64_t when[GDL_CHAR_SLOTS];

    mine_mask = 0;
    mine_seat = seat;
    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        if (read_real(s, body, &when[s]) == 0)
            have[n++] = s;
    /* The most recently saved first; the earlier slot first on a tie. */
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && when[have[j]] > when[have[j - 1]]; j--) {
            int t = have[j];
            have[j] = have[j - 1];
            have[j - 1] = t;
        }
    for (int i = 0; i < n; i++) {
        unsigned char *r = recs + (size_t)i * GDL_CHAR_RECORD;
        read_real(have[i], body, &when[have[i]]);
        gdl_char_pack(r, body, seat, (unsigned)have[i]);
        memcpy(mine_body[have[i]], r + GDL_CHAR_HEADER, GDL_CHAR_SIZE);
        mine_mask |= (uint8_t)(1u << have[i]);
    }
    return n;
}

int gdl_store_own_prefs(unsigned char prefs[GDL_PREFS_SIZE])
{
    GdlPath p;

    if (gdl_xapi_resolve("T:\\GameOptions.opt", &p) != 0 || p.kind != GDL_PATH_HOST)
        return 0;
    if (read_host(p.host_path, prefs, GDL_PREFS_SIZE) != 0) {
        char bak[GDL_PATH_MAX + 8];
        snprintf(bak, sizeof(bak), "%s.bak", p.host_path);
        if (read_host(bak, prefs, GDL_PREFS_SIZE) != 0)
            return 0;
    }
    gdl_prefs_clamp(prefs);
    return 1;
}

/* The set ------------------------------------------------------------- */

size_t gdl_store_assign(unsigned char *out, const unsigned char *prefs, unsigned seats,
                        const unsigned char *const recs[4], const int nrecs[4])
{
    static unsigned char body[GDL_CHAR_SIZE];
    uint8_t owner[GDL_CHAR_SLOTS], origin[GDL_CHAR_SLOTS];
    const unsigned char *slot_rec[GDL_CHAR_SLOTS] = {0};
    int nseats = 0, each, next = 0;
    size_t at = GDL_STORE_HEAD;
    int count = 0;

    seats = (seats | 1u) & 0xFu;
    for (int i = 0; i < 4; i++)
        nseats += seats >> i & 1;
    memset(owner, 0, sizeof(owner)); /* slots left over are the host's */
    memset(origin, GDL_STORE_NOBODY, sizeof(origin));
    each = nseats == 1 ? GDL_CHAR_SLOTS : GDL_CHAR_SLOTS / nseats;
    for (int seat = 0; seat < 4; seat++) {
        int first = next, used = 0, taken = 0;
        if (!(seats >> seat & 1))
            continue;
        next += each;
        for (int k = first; k < first + each; k++)
            owner[k] = (uint8_t)seat;
        for (int i = 0; recs[seat] && i < nrecs[seat] && used < each; i++) {
            const unsigned char *r = recs[seat] + (size_t)i * GDL_CHAR_RECORD;
            unsigned rs, real;
            int slot;
            /* Each record checked here too: its seat, a real slot once. */
            if (gdl_char_unpack(r, GDL_CHAR_RECORD, body, &rs, &real) != 0 || rs != (unsigned)seat ||
                (taken >> real & 1))
                continue;
            taken |= 1 << real;
            /* Alone, every slot is the host's own as on its disk. */
            slot = nseats == 1 ? (int)real : first + used;
            slot_rec[slot] = r;
            origin[slot] = (uint8_t)real;
            used++;
        }
    }
    memset(out, 0, GDL_STORE_HEAD);
    memcpy(out, "GDLS", 4);
    out[4] = (unsigned char)GDL_STORE_VERSION;
    out[5] = (unsigned char)(GDL_STORE_VERSION >> 8);
    out[7] = prefs != NULL;
    memcpy(out + 8, owner, 8);
    memcpy(out + 16, origin, 8);
    if (prefs) {
        memcpy(out + 24, prefs, GDL_PREFS_SIZE);
        gdl_prefs_clamp(out + 24);
    }
    for (int slot = 0; slot < GDL_CHAR_SLOTS; slot++)
        if (slot_rec[slot]) {
            unsigned rs, real;
            gdl_char_unpack(slot_rec[slot], GDL_CHAR_RECORD, body, &rs, &real);
            gdl_char_pack(out + at, body, rs, (unsigned)slot);
            at += GDL_CHAR_RECORD;
            count++;
        }
    out[6] = (unsigned char)count;
    return at;
}

/* The game's SaveMeta.xbx text, "Name=<name>", UTF-16LE with its mark. */
static size_t meta_text(const unsigned char *body, unsigned char out[64])
{
    char name[9], text[24];
    size_t n, k = 0;

    gdl_char_name(body, name);
    n = (size_t)snprintf(text, sizeof(text), "Name=%s\r\n", name);
    out[k++] = 0xFF;
    out[k++] = 0xFE;
    for (size_t i = 0; i < n; i++) {
        out[k++] = (unsigned char)text[i];
        out[k++] = 0;
    }
    return k;
}

int gdl_store_load(const unsigned char *set, size_t len, unsigned seat)
{
    static unsigned char bodies[GDL_CHAR_SLOTS][GDL_CHAR_SIZE];
    int present[GDL_CHAR_SLOTS] = {0}, count;
    const unsigned char *rec;
    unsigned char prefs[GDL_PREFS_SIZE];
    unsigned origins = 0;

    if (!set || len < GDL_STORE_HEAD || memcmp(set, "GDLS", 4) != 0 ||
        (unsigned)(set[4] | set[5] << 8) != GDL_STORE_VERSION || set[6] > GDL_CHAR_SLOTS || set[7] > 1)
        return -1;
    count = set[6];
    if (len != GDL_STORE_HEAD + (size_t)count * GDL_CHAR_RECORD)
        return -1;
    for (int s = 0; s < GDL_CHAR_SLOTS; s++)
        if (set[8 + s] > 3 && set[8 + s] != GDL_STORE_NOBODY)
            return -1;
    rec = set + GDL_STORE_HEAD;
    for (int i = 0; i < count; i++, rec += GDL_CHAR_RECORD) {
        unsigned rs, slot;
        if (gdl_char_unpack(rec, GDL_CHAR_RECORD, bodies[rec[7] % GDL_CHAR_SLOTS], &rs, &slot) != 0 ||
            present[slot] || rs != set[8 + slot])
            return -1;
        present[slot] = 1;
    }
    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        unsigned o = set[16 + s];
        if (set[8 + s] != seat) {
            if (o != GDL_STORE_NOBODY && o >= GDL_CHAR_SLOTS)
                return -1;
            continue;
        }
        /* A slot of ours: empty and new, or one of our own characters,
         * exactly as we sent it, from the save slot it came from. */
        if (o == GDL_STORE_NOBODY) {
            if (present[s])
                return -1;
            continue;
        }
        if (o >= GDL_CHAR_SLOTS || mine_seat != seat || !(mine_mask >> o & 1) || (origins >> o & 1) ||
            !present[s] || memcmp(mine_body[o], bodies[s], GDL_CHAR_SIZE) != 0)
            return -1;
        origins |= 1u << o;
    }

    for (int i = 0; i < ENTS; i++)
        if (ents[i].used)
            drop(&ents[i]);
    for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
        char d[13], path[PATH_LEN];
        static unsigned char xsv[XSV_SIZE];
        unsigned char meta[64];
        slot_owner[s] = set[8 + s];
        real_of[s] = set[8 + s] == seat && set[16 + s] != GDL_STORE_NOBODY ? set[16 + s] : -1;
        if (!present[s])
            continue;
        slot_dir(s, d);
        snprintf(path, sizeof(path), "U:\\%s", d);
        add(path, 1);
        snprintf(path, sizeof(path), "U:\\%s\\SAVEMETA.XBX", d);
        put_file(path, meta, meta_text(bodies[s], meta));
        gdl_save_sign(bodies[s], GDL_CHAR_SIZE, xsv);
        memcpy(xsv + 20, bodies[s], GDL_CHAR_SIZE);
        snprintf(path, sizeof(path), "U:\\%s\\GAME.XSV", d);
        put_file(path, xsv, sizeof(xsv));
    }
    if (set[7]) {
        memcpy(prefs, set + 24, GDL_PREFS_SIZE);
        gdl_prefs_clamp(prefs);
        put_file("T:\\GAMEOPTIONS.OPT", prefs, sizeof(prefs));
    }
    my_seat = seat;
    active = 1;
    return 0;
}

int gdl_store_active(void)
{
    return active;
}

unsigned gdl_store_owner(int slot)
{
    return slot >= 0 && slot < GDL_CHAR_SLOTS ? slot_owner[slot] : GDL_STORE_NOBODY;
}

int gdl_store_slot_ok(int plyr, int slot)
{
    /* A player's console is its seat: the host player 1, the joiners
     * players 2 to 4 (docs/netplay.md). */
    return !active || (slot >= 0 && slot < GDL_CHAR_SLOTS && slot_owner[slot] == (unsigned)plyr);
}

/* Files ---------------------------------------------------------------- */

int gdl_store_claims(const char *xbox_path)
{
    char c;

    if (!active || !xbox_path || !xbox_path[0] || xbox_path[1] != ':')
        return 0;
    c = (char)toupper((unsigned char)xbox_path[0]);
    return c == 'T' || c == 'U';
}

GdlMemFile *gdl_store_open(const char *xbox_path, int write, unsigned disposition, unsigned *err)
{
    char path[PATH_LEN];
    GdlMemFile *e;
    int exists;

    *err = ERROR_SUCCESS;
    if (norm(xbox_path, path) != 0 || strlen(path) <= 2) {
        *err = ERROR_PATH_NOT_FOUND;
        return NULL;
    }
    e = find(path);
    if (e && e->dir) {
        *err = ERROR_ACCESS_DENIED;
        return NULL;
    }
    exists = e != NULL;
    switch (disposition) {
    case CREATE_NEW:
        if (exists) {
            *err = ERROR_FILE_EXISTS;
            return NULL;
        }
        break;
    case CREATE_ALWAYS:
        if (exists)
            *err = ERROR_ALREADY_EXISTS;
        break;
    case OPEN_EXISTING:
    case TRUNCATE_EXISTING:
        if (!exists) {
            *err = ERROR_FILE_NOT_FOUND;
            return NULL;
        }
        break;
    case OPEN_ALWAYS:
        if (exists)
            *err = ERROR_ALREADY_EXISTS;
        break;
    default:
        *err = ERROR_INVALID_PARAMETER;
        return NULL;
    }
    if (!exists) {
        if (!write && disposition != CREATE_NEW && disposition != CREATE_ALWAYS && disposition != OPEN_ALWAYS) {
            *err = ERROR_FILE_NOT_FOUND;
            return NULL;
        }
        if (!parent_ok(path)) {
            *err = ERROR_PATH_NOT_FOUND;
            return NULL;
        }
        if (!(e = add(path, 0))) {
            *err = ERROR_NOT_ENOUGH_MEMORY;
            return NULL;
        }
    }
    if (disposition == CREATE_ALWAYS || disposition == TRUNCATE_EXISTING || (!exists && disposition == CREATE_NEW)) {
        free(e->data);
        e->data = NULL;
        e->size = 0;
    }
    return e;
}

uint64_t gdl_store_size(GdlMemFile *f)
{
    return f && f->used ? f->size : 0;
}

size_t gdl_store_read(GdlMemFile *f, uint64_t pos, void *buf, size_t n)
{
    if (!f || !f->used || pos >= f->size)
        return 0;
    if (n > f->size - pos)
        n = (size_t)(f->size - pos);
    memcpy(buf, f->data + pos, n);
    return n;
}

size_t gdl_store_write(GdlMemFile *f, uint64_t pos, const void *buf, size_t n)
{
    uint64_t end = pos + n;

    if (!f || !f->used || end > FILE_MAX)
        return 0;
    if (end > f->size) {
        unsigned char *nd = (unsigned char *)realloc(f->data, (size_t)end);
        if (!nd)
            return 0;
        memset(nd + f->size, 0, (size_t)(end - f->size));
        f->data = nd;
        f->size = (uint32_t)end;
    }
    memcpy(f->data + pos, buf, n);
    return n;
}

/* A first free slot on this console's disk for a new character, not one
 * another of its session slots will save to. */
static int free_real_slot(void)
{
    for (int r = 0; r < GDL_CHAR_SLOTS; r++) {
        char d[13], xbox[64];
        GdlPath p;
        int taken = 0;
        for (int s = 0; s < GDL_CHAR_SLOTS; s++)
            taken |= real_of[s] == r;
        if (taken)
            continue;
        slot_dir(r, d);
        snprintf(xbox, sizeof(xbox), "U:\\%s", d);
        if (gdl_xapi_resolve(xbox, &p) == 0 && p.kind == GDL_PATH_HOST && !gdl_host_is_dir(p.host_path))
            return r;
    }
    return -1;
}

static void persist(GdlMemFile *f)
{
    char dir[PATH_LEN], meta_path[PATH_LEN];
    const char *name;
    GdlMemFile *meta;
    int s;

    if (strcmp(f->path, "T:\\GAMEOPTIONS.OPT") == 0) {
        /* The options are the host's; a joiner's stay in the session. */
        if (my_seat == 0 && gdl_save_put_real_file("T:\\GameOptions.opt", f->data, f->size) != 0)
            fprintf(stderr, "gdl: store: the options weren't saved\n");
        return;
    }
    if (strncmp(f->path, "U:\\", 3) != 0)
        return;
    snprintf(dir, sizeof(dir), "%s", f->path + 3);
    if (!(name = strchr(dir, '\\')) || strcmp(name, "\\GAME.XSV") != 0)
        return;
    dir[name - dir] = 0;
    s = slot_of_dir(dir);
    if (s < 0 || slot_owner[s] != my_seat)
        return; /* another console's character: it saves its own */
    if (f->size != XSV_SIZE) {
        fprintf(stderr, "gdl: store: slot %d's save is %u bytes; not saved\n", s, (unsigned)f->size);
        return;
    }
    if (real_of[s] == -1) {
        int r = free_real_slot();
        real_of[s] = r >= 0 ? r : -2;
    }
    if (real_of[s] < 0) {
        fprintf(stderr, "gdl: store: no free save slot on this console; slot %d is kept for this session only\n", s);
        return;
    }
    snprintf(meta_path, sizeof(meta_path), "U:\\%s\\SAVEMETA.XBX", dir);
    meta = find(meta_path);
    if (gdl_save_put_real(real_of[s], meta ? meta->data : NULL, meta ? meta->size : 0, f->data, f->size) != 0)
        fprintf(stderr, "gdl: store: slot %d not saved to save slot %d\n", s, real_of[s]);
    else
        printf("gdl: store: session slot %d saved to this console's save slot %d\n", s, real_of[s]);
}

void gdl_store_close(GdlMemFile *f, int wrote)
{
    if (f && f->used && wrote)
        persist(f);
}

/* Save folders ---------------------------------------------------------- */

static int folder(char drive, const char *dir, char out[PATH_LEN])
{
    char x[PATH_LEN];
    snprintf(x, sizeof(x), "%c:\\%s", drive, dir);
    return norm(x, out) == 0 && strchr(out + 3, '\\') == NULL ? 0 : -1;
}

int gdl_store_save_exists(char drive, const char *dir)
{
    char p[PATH_LEN];
    GdlMemFile *e;
    return folder(drive, dir, p) == 0 && (e = find(p)) != NULL && e->dir;
}

int gdl_store_save_create(char drive, const char *dir, const uint16_t *name)
{
    char p[PATH_LEN], meta[PATH_LEN];
    unsigned char text[2 + 2 * (MAX_GAMENAME + 8)];
    size_t k = 0;
    static const char key[] = "Name=";

    if (folder(drive, dir, p) != 0)
        return -1;
    if (find(p))
        return 0;
    if (!add(p, 1))
        return -1;
    /* SaveMeta.xbx as save.c writes it on the disk. */
    text[k++] = 0xFF;
    text[k++] = 0xFE;
    for (int i = 0; key[i]; i++) {
        text[k++] = (unsigned char)key[i];
        text[k++] = 0;
    }
    for (int i = 0; name && name[i] && i < MAX_GAMENAME - 1; i++) {
        text[k++] = (unsigned char)name[i];
        text[k++] = (unsigned char)(name[i] >> 8);
    }
    text[k++] = '\r';
    text[k++] = 0;
    text[k++] = '\n';
    text[k++] = 0;
    snprintf(meta, sizeof(meta), "%s\\SAVEMETA.XBX", p);
    return put_file(meta, text, k);
}

int gdl_store_save_delete(char drive, const char *dir)
{
    char p[PATH_LEN];
    size_t n;
    GdlMemFile *d;

    /* Only in the session: a delete never reaches the disk. */
    if (folder(drive, dir, p) != 0 || !(d = find(p)) || !d->dir)
        return -1;
    n = strlen(p);
    for (int i = 0; i < ENTS; i++)
        if (ents[i].used && strncmp(ents[i].path, p, n) == 0 && ents[i].path[n] == '\\')
            drop(&ents[i]);
    drop(d);
    return 0;
}

void gdl_store_save_list(char drive, void (*fn)(const char *dir, void *ctx), void *ctx)
{
    const char *names[ENTS];
    int n = 0;
    char root[3] = {(char)toupper((unsigned char)drive), ':', 0};

    for (int i = 0; i < ENTS; i++)
        if (ents[i].used && ents[i].dir && strncmp(ents[i].path, root, 2) == 0 && ents[i].path[2] == '\\' &&
            !strchr(ents[i].path + 3, '\\'))
            names[n++] = ents[i].path + 3;
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && strcmp(names[j], names[j - 1]) < 0; j--) {
            const char *t = names[j];
            names[j] = names[j - 1];
            names[j - 1] = t;
        }
    for (int i = 0; i < n; i++)
        fn(names[i], ctx);
}

int gdl_store_file(const char *xbox_path, unsigned char *buf, size_t max)
{
    char p[PATH_LEN];
    GdlMemFile *e;

    if (norm(xbox_path, p) != 0 || !(e = find(p)) || e->dir)
        return -1;
    if (max > e->size)
        max = e->size;
    if (max)
        memcpy(buf, e->data, max);
    return (int)max;
}
