/* code\mb\ml_mem.c, whole. BackslashMe survives only
 * inlined into get_path; HiMemAvailable, GetHiMemCacheTop, ReserveMem,
 * UnReserveMem, FileSystemReading, busy, rpsVBlankIntrTrap,
 * rpsVBlankThread and rpsInit are not in the image (busy is inlined). */

#include "mb/ml_lane.h"
#include "shared/gdl_int.h"
#include <stdlib.h>
#include <string.h>

void FatalErrorf(const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
int sceOpen(const char *filename, int flag);
int sceClose(int fd);
int sceRead(int fd, void *buf, int nbyte);
int sceLseek(int fd, int offset, int whence);
unsigned char sceFileExists(const char *name);
int sceFileSize(const char *name);

/* printf is empty in the retail build and folded into AudioEndGame. */
#define printf ((void (*)())AudioEndGame)

struct fileinfo {
    void (*complete)();
    char *destbuf;
    int destbufsize;
    int bytes_read;
    int done;           /* enum FinfoState */
    int cmd;            /* enum FileCmds */
    int file_len;
    int fd;
    char filename[0x100];
    int compressed;
    char *comp_buff;
    int decomp_size;
};


extern char lbl_0012E400[];  /* the root path, "D:\" */
extern char lbl_0012E500[];  /* "%s/%s" */
extern char lbl_0012E508[];  /* "%s" */
extern char lbl_0012E50C[];  /* ".ps2" */
extern char lbl_0012E514[];  /* open failed */
extern char lbl_0012E538[];  /* Lseek failed */
extern char lbl_0012E564[];  /* read overflowed */
extern char lbl_0012E5D8[];  /* "\" */

extern int MEM_BYTES;
extern int *lbl_00B89168;       /* the memory base */
extern int lbl_00B891A0;        /* bytes allocated from the base */
extern int lbl_00B891A4;        /* set: AllocMem and friends refuse */
extern int lbl_00B89180[8];     /* LockMem's saved allocation levels */
extern unsigned int lbl_0012ED1C; /* colour for the next FatalErrorf */

/* The file's .bss, in the PDB's order. Explicit zero initialisers keep
 * them in this object's .bss (docs/build.md, "Data units"). busy_loop is
 * static as in the original: do_threaded_io only matches when cl can see
 * that nothing else writes it. The other file statics stay external for
 * now. last_vb_count and loop are the static locals of rpsVBlankIntrTrap
 * and rpsVBlankThread, which are not in the image. */
int alloctot = 0;
struct fileinfo temp_finfo = {0};
int alloclock = 0;
int busy_err = 0;
struct fileinfo finfo_list[1] = {0}; /* done is FINFO_FREE (-1) when idle */
unsigned int himem_alloced = 0;
unsigned int init_me = 0;
static int busy_loop = 0;
int io_res = 0;
int vb_counter = 0;
int vb_state = 0;
int last_vb_count_0014E5B4 = 0;
int loop_0014E5B8 = 0;

extern int lbl_00B89170;        /* size of the last AllocFile */
extern int lbl_00B891A8;        /* serve_io's next finfo_list slot */

extern char lbl_0012E58C[]; /* AllocFile read failed */
extern char lbl_0012E5A4[]; /* AllocFile report */
extern char lbl_0012E6D4[]; /* "Available Memory = %d\n" */
extern char lbl_0012E6EC[]; /* decompress failed */
extern char lbl_0012E718[]; /* serve timeout */
extern char lbl_0012E738[]; /* high memory in use */
extern char lbl_0012E7A8[]; /* too many open files */
extern char lbl_0012E7C0[]; /* can't open */
extern char lbl_0012E7D4[]; /* can't open (second open) */

int sceIoctl(int fd, int req, void *arg);
int uncompress(void *dest, unsigned int *destLen, const void *source,
               unsigned int sourceLen);

struct WADentry {
    unsigned int tag;
    unsigned int address;
    unsigned int length;
    unsigned int pad;
};

struct WAD {
    unsigned int *base;
    unsigned int TOCentries;
    struct WADentry *TOC;
};

extern char lbl_0012E5DC[]; /* AllocHiMem while locked */
extern char lbl_0012E604[]; /* AllocHiMem out of memory */
extern char lbl_0012E63C[]; /* AllocMem while locked */
extern char lbl_0012E664[]; /* AllocMem out of memory */
extern char lbl_0012E698[]; /* GetMemBase while locked */
extern char lbl_0012E6C0[]; /* LockMem bad level */

static void BackslashMe(char *dest)
{
    while (*dest) {
        if (*dest == '/')
            *dest = '\\';
        dest++;
    }
}

void get_path(char *dest, const char *dir, const char *name)
{
    char tmp[0x100];

    if (dir)
        sprintf(tmp, lbl_0012E500, dir, name);
    else
        sprintf(tmp, lbl_0012E508, name);
    if (!(name[0] == 'W' && name[1] == 'A' && name[2] == 'D')
        && !strrchr(tmp, '.'))
        strcat(tmp, lbl_0012E50C);
    strcpy(dest, lbl_0012E400);
    if (tmp[0] != '/')
        strcat(dest, tmp);
    BackslashMe(dest);
}

void ResetAllocTot(void)
{
    alloctot = 0;
    alloclock = 0;
}

static int xReadFileSection(const char *dir, const char *name, int maxsize,
                            unsigned int *dest)
{
    char fullpath[0x100];
    int fd, size;

    get_path(fullpath, dir, name);
    fd = sceOpen(fullpath, 1);
    if (fd < 0) {
        printf(lbl_0012E514, fullpath);
        return -1;
    }
    size = sceLseek(fd, 0, 2);
    if (size < 0) {
        sceClose(fd);
        printf(lbl_0012E538, fullpath);
        return -1;
    }
    sceLseek(fd, 0, 0);
    if (size & 0xF)
        size += 0x10 - (size & 0xF);
    if (maxsize <= 0 || maxsize > size)
        maxsize = size;
    size = sceRead(fd, dest, maxsize);
    sceClose(fd);
    return size;
}

int MLMReadFile(const char *dir, const char *name, int maxsize,
                unsigned int *dest)
{
    int size = xReadFileSection(dir, name, maxsize, dest);

    if (maxsize > 0 && size > maxsize) {
        lbl_0012ED1C = 0x80;
        FatalErrorf(lbl_0012E564, temp_finfo.filename, size, maxsize);
    }
    return size;
}

int FileExists(char *dir, char *name)
{
    char fullpath[0x100];

    get_path(fullpath, dir, name);
    return sceFileExists(fullpath);
}

int FileSize(const char *dir, const char *name)
{
    char fullpath[0x100];
    int size;

    get_path(fullpath, dir, name);
    size = sceFileSize(fullpath);
    if (size & 0xF)
        size += 0x10 - (size & 0xF);
    return size;
}

int FileMap(char *dir, char *name, char *fsname, int fsname_z, int *offset,
            int *length)
{
    char fullpath[0x100];
    int size;

    *offset = 0;
    get_path(fullpath, dir, name);
    size = sceFileSize(fullpath);
    if (size & 0xF)
        size += 0x10 - (size & 0xF);
    *length = size;
    if (size > 0) {
        strncpy(fsname, dir, fsname_z);
        fsname_z -= strlen(dir);
        if (fsname_z > 0) {
            strcat(fsname, lbl_0012E5D8);
            fsname_z--;
            if (fsname_z > 0)
                strncat(fsname, name, fsname_z);
        }
        return 1;
    }
    return 0;
}

void FreeHiMem(void)
{
    MEM_BYTES += himem_alloced;
    himem_alloced = 0;
}

void *AllocHiMem(int amount)
{
    uintptr_t addr, ret;

    if (lbl_00B891A4) {
        lbl_0012ED1C = 0x808000;
        FatalErrorf(lbl_0012E5DC);
    }
    if (amount & 0xF)
        amount += 0x10 - (amount & 0xF);
    if (lbl_00B891A0 + amount > MEM_BYTES) {
        lbl_0012ED1C = 0x909000;
        FatalErrorf(lbl_0012E604, amount, lbl_00B891A0 - MEM_BYTES + amount);
    }
    addr = (uintptr_t)lbl_00B89168 - amount + MEM_BYTES;
    ret = addr & ~0x7F;
    amount += addr - ret;
    MEM_BYTES -= amount;
    himem_alloced += amount;
    return (void *)ret;
}

void *AllocMem(int amount)
{
    int *ret;

    if (lbl_00B891A4) {
        lbl_0012ED1C = 0xA0A000;
        FatalErrorf(lbl_0012E63C);
    }
    if (amount & 0xF)
        amount += 0x10 - (amount & 0xF);
    ret = &lbl_00B89168[lbl_00B891A0 / 4];
    lbl_00B891A0 += amount;
    if (lbl_00B891A0 > MEM_BYTES) {
        lbl_0012ED1C = 0xC0C000;
        FatalErrorf(lbl_0012E664, amount, lbl_00B891A0 - MEM_BYTES);
    }
    return ret;
}

void *GetMemBase(void)
{
    if (lbl_00B891A4) {
        lbl_0012ED1C = 0xE0E000;
        FatalErrorf(lbl_0012E698);
    }
    return &lbl_00B89168[lbl_00B891A0 / 4];
}

int BytesFree(void)
{
    return MEM_BYTES - lbl_00B891A0;
}

void FreeUnlockedMem(int level)
{
    lbl_00B891A0 = lbl_00B89180[level];
    for (level++; level < 8; level++)
        lbl_00B89180[level] = 0;
    alloctot = alloclock;
}

void LockMem(int level)
{
    if (level >= 8)
        FatalErrorC(lbl_0012E6C0, 0x800000);
    lbl_00B89180[level] = lbl_00B891A0;
    alloclock = alloctot;
}

int FileSystemBusy(void)
{
    int busy = 0;

    if (finfo_list[0].done != -1)
        busy = 1;
    return busy;
}

static int busy(int fd)
{
    int working;

    busy_err = sceIoctl(fd, 1, &working);
    return working;
}

int do_threaded_io(struct fileinfo *finfo)
{
    int working = busy(finfo->fd);

    if (!working) {
        if (finfo->bytes_read >= finfo->file_len) {
            if (finfo->compressed) {
                unsigned int dest_len = finfo->decomp_size;

                if (uncompress(finfo->destbuf, &dest_len, finfo->comp_buff,
                               finfo->file_len)) {
                    lbl_0012ED1C = 0x80;
                    FatalErrorf(lbl_0012E6EC);
                }
            }
            busy_loop = 0;
            while (busy(finfo->fd)) {
                if (++busy_loop > 1500000000) {
                    lbl_0012ED1C = 0xA0;
                    FatalErrorf(lbl_0012E718, finfo->filename);
                }
            }
            io_res = sceClose(finfo->fd);
            FreeHiMem();
            finfo->done = 1;
        } else {
            int len = finfo->file_len - finfo->bytes_read;
            char *buf;

            if (len > 0x8000)
                len = 0x8000;
            if (len & 0xF)
                len += 0x10 - (len & 0xF);
            buf = finfo->compressed ? finfo->comp_buff : finfo->destbuf;
            finfo->cmd = 1;
            if (sceRead(finfo->fd, buf + finfo->bytes_read, len) >= 0)
                finfo->bytes_read += len;
        }
    }
    return !working;
}

struct fileinfo *StartFileRead(const char *dir, const char *name,
                               int XXXstart, int destbufsize, char *destbuf,
                               void (*complete)())
{
    char fullpath[0x100];
    struct fileinfo *finfo;
    int i, fd, len;

    if (himem_alloced) {
        lbl_0012ED1C = 0xFF;
        FatalErrorf(lbl_0012E738);
    }
    for (i = 0; i < 1; i++)
        if (finfo_list[i].done == -1)
            break;
    if (i == 1) {
        lbl_0012ED1C = 0xFF;
        FatalErrorf(lbl_0012E7A8, i);
        return 0;
    }
    finfo = &finfo_list[i];
    get_path(fullpath, dir, name);
    fd = sceOpen(fullpath, 1);
    if (fd < 0) {
        lbl_0012ED1C = 0xFF;
        FatalErrorf(lbl_0012E7C0, fullpath);
        return 0;
    }
    len = sceLseek(fd, 0, 2);
    if (len & 0xF)
        len += 0x10 - (len & 0xF);
    strncpy(finfo->filename, fullpath, 0x100);
    finfo->destbuf = destbuf;
    finfo->destbufsize = destbufsize;
    sceLseek(fd, 0, 0);
    finfo->complete = complete;
    finfo->file_len = len;
    finfo->bytes_read = 0;
    finfo->compressed = 0;
    sceClose(fd);
    fd = sceOpen(fullpath, 0x8001);
    if (fd < 0) {
        lbl_0012ED1C = 0xFF;
        FatalErrorf(lbl_0012E7D4, fullpath);
        return 0;
    }
    finfo->fd = fd;
    finfo->cmd = 0;
    finfo->done = 0;
    return finfo;
}

char MBSetupWad(struct WAD *wad, void *base)
{
    unsigned int i;

    if (!wad)
        return 0;
    wad->base = base;
#if GDL_PTR32
    wad->TOC = (struct WADentry *)(uintptr_t)wad->base[0];
    wad->TOCentries = wad->base[1];
    if ((uintptr_t)wad->TOC >= (uintptr_t)lbl_00B89168)
        return 0;
    wad->TOC = (struct WADentry *)((char *)wad->TOC + (uintptr_t)base);
    wad->base[0] = (uintptr_t)wad->TOC;
    for (i = 0; i < wad->TOCentries; i++) {
        struct WADentry *e = &wad->TOC[i];

        e->address += (uintptr_t)base;
    }
#else
    /* The TOC offset and the entries' addresses are 4-byte offsets from
     * base: they stay so, and MBGetFromWad adds base. */
    (void)i;
    wad->TOC = (struct WADentry *)((char *)base + wad->base[0]);
    wad->TOCentries = wad->base[1];
#endif
    return 1;
}

struct WADentry *MBFindInWad(struct WAD *wad, unsigned int tag)
{
    unsigned int i;

    if (!wad)
        return 0;
    for (i = 0; i < wad->TOCentries; i++)
        if (wad->TOC[i].tag == tag)
            return &wad->TOC[i];
    return 0;
}

void *MBGetFromWad(struct WAD *wad, unsigned int tag, int *length)
{
    struct WADentry *e;

    e = wad ? MBFindInWad(wad, tag) : 0;
    if (!e) {
        if (length)
            *length = 0;
        return 0;
    }
    if (length)
        *length = e->length;
#if GDL_PTR32
    return (void *)(uintptr_t)e->address;
#else
    return (char *)wad->base + e->address;
#endif
}

void serve_io(void)
{
    int i = 0, res = 0;

    do {
        struct fileinfo *f;

        i++;
        if (res)
            break;
        f = &finfo_list[lbl_00B891A8];
        if (f->done != -1 && f->done != 1)
            res = do_threaded_io(f);
        if (++lbl_00B891A8 >= 1)
            lbl_00B891A8 = 0;
    } while (i < 1);
}

int wait_vb(int cnt)
{
    return vb_counter;
}

void *AllocFile(const char *dir, const char *name)
{
    unsigned int *dest = GetMemBase();
    int size = MLMReadFile(dir, name, MEM_BYTES - lbl_00B891A0, dest);
    int before;

    if (size < 0) {
        lbl_0012ED1C = 0xFF;
        FatalErrorf(lbl_0012E58C);
    }
    before = lbl_00B891A0;
    AllocMem(size);
    printf(lbl_0012E5A4, dir, name, before >> 10, lbl_00B891A0 >> 10,
           size >> 10);
    lbl_00B89170 = size;
    return dest;
}

void InitMemHandler(void)
{
    MEM_BYTES = 0x1800000;
    lbl_00B89168 = malloc(MEM_BYTES);
    while (!lbl_00B89168) {
        MEM_BYTES -= 0x4000;
        lbl_00B89168 = malloc(MEM_BYTES);
    }
    memset(lbl_00B89168, 0, MEM_BYTES);
    printf(lbl_0012E6D4, MEM_BYTES);
    lbl_00B89168 = (int *)(((uintptr_t)lbl_00B89168 + 0x3F) & ~(uintptr_t)0x3F);
    MEM_BYTES = (MEM_BYTES & ~0x3F) - 0x40;
    lbl_00B891A0 = 0;
    memset(lbl_00B89180, 0, sizeof(lbl_00B89180));
    finfo_list[0].done = -1;
    vb_counter = 0;
}
