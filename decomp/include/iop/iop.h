/* code\iop: the PS2 IOP sound and file layer, as built for Xbox. */
#ifndef IOP_IOP_H
#define IOP_IOP_H

/* code\fakeps2\fakelib.c stubs folded by /OPT:ICF (sceSdSetSwitch and
 * friends). */
#include "shared/fakelib.h"
#include "shared/gdl_int.h"

/* libsd switch registers (core is or'ed into the low byte). */
#define SD_S_KON  0x1500
#define SD_S_KOFF 0x1600

/* fakelib file calls */
int sceOpen(const char *filename, int flag);
int sceClose(int fd);
int sceRead(int fd, void *buf, int nbyte);
int sceLseek(int fd, int offset, int whence);

#ifndef NULL
#define NULL 0
#endif

/* code\iop\buffile.c */
typedef struct FILEBUF_OPEN {
    char *pathname;
    unsigned int start;
    unsigned int length;
} FILEBUF_OPEN;

typedef struct FileBuf {
    int fd;
    int iFile;
    int zFile;
    int nFile;
    int sizeBuf;
    int nBuf;
    unsigned char *posBuf;
    int async;
    void *unused_align_pad[8];
    unsigned char hBuf[0x20000];
} FileBuf;

int _fbOpen(FileBuf *file, FILEBUF_OPEN *fo);
FileBuf *FileBufOpen(FILEBUF_OPEN *fo);
int FileBufGet(FileBuf *file, unsigned char *const dst0, int size);
int FileBufSeek(FileBuf *file, int pos, int seek);
int FileBufClose(FileBuf *file);
void FileBufAsync(FileBuf *file, int async);
int FileBufReopen(FileBuf *file, FILEBUF_OPEN *fo);
int FileBufStart(FileBuf *file);

/* code\game (memory) */
void *AllocMem(int amount);
void *AllocHiMem(int amount);
void FreeHiMem(void);
int BytesFree(void);

/* code\iop\mempool.c */
struct _memblk {
    unsigned char *addr;
    unsigned int size;
    struct _memblk *prev;
    struct _memblk *next;
};

struct _list {
    struct _memblk *head;
};

struct _pool {
    struct _list free;
    struct _list claim;
    int blockbit;
};

int pool_new(struct _pool *pool, unsigned char *addr, int size, int block);
int pool_alloc(struct _pool *pool, struct _memblk *claim, int sizeReq);
int pool_alloc_at(struct _pool *pool, struct _memblk *claim, int sizeReq, unsigned char *addr);
struct _memblk *pool_free(struct _pool *pool, struct _memblk *claim);
int pool_garbage_collect(struct _pool *pool, int (*cb_move)(struct _memblk *, unsigned char *));
int pool_available_largest(struct _pool *pool);

/* code\iop\adstream.c */
typedef struct AdsHeader {
    unsigned char id[4];
    unsigned int size;
    unsigned int format;
    unsigned int rate;
    unsigned int channels;
    unsigned int sizeBlock;
    int loopStart;
    int loopEnd;
} AdsHeader;

typedef struct AdsBody {
    unsigned char id[4];
    unsigned int size;
} AdsBody;

typedef struct NGCADPCMHeader {
    unsigned int Samples;
    unsigned int Nibbles;
    unsigned int SampleRate;
    unsigned short LoopFlag;
    unsigned short Format;
    unsigned int StartAddr;
    unsigned int EndAddr;
    unsigned int CurAddr;
    unsigned short Coefficients[16];
    unsigned short Gain;
    unsigned short Pred_Scale;
    unsigned short YMinus1;
    unsigned short YMinus2;
    unsigned short LoopPred_Scale;
    unsigned short LoopYMinus1;
    unsigned short LoopYMinus2;
    unsigned char UnknownBlock[0x16];
} NGCADPCMHeader;

typedef struct ADS {
    int mode;
    FileBuf *file;
    unsigned char *bufRaw;
    unsigned char *bufSpu;
    int sizeRaw;
    int sizeSpu;
    intptr_t addrSpu;   /* an address on the Xbox */
    unsigned char *eofRaw;
    int nFile;
    unsigned char *outRaw;
    int nRaw;
    int nSpu;
    int spuHalf;
    int voice[2];
    int volume;
    int sigVolume;
    int sigStart;
    int sigStop;
    int sigSplice;
    int status;
    AdsHeader hd;
    AdsBody bd;
    NGCADPCMHeader ADPCMInfo[2];
} ADS;

#endif
