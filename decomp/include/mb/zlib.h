/* The zlib 1.0.4 types and entry points code\mb's inflate files use, laid
 * out from the types in shell3D.pdb (z_stream_s, internal_state,
 * inflate_blocks_state, inflate_codes_state, inflate_huft_s). */
#ifndef MB_ZLIB_H
#define MB_ZLIB_H

#include "shared/gdl_int.h"

typedef unsigned char Byte;
typedef unsigned int uInt;
/* 4 bytes, as on the Xbox: callers pass 32-bit lengths (ml_mem.c). */
typedef gdl_ulong32 uLong;
typedef unsigned char Bytef;
typedef unsigned int uIntf;
typedef uLong uLongf;
typedef void *voidpf;

#define Z_NULL 0

#define Z_NO_FLUSH 0
#define Z_FINISH 4

#define Z_OK 0
#define Z_STREAM_END 1
#define Z_NEED_DICT 2
#define Z_ERRNO (-1)
#define Z_STREAM_ERROR (-2)
#define Z_DATA_ERROR (-3)
#define Z_MEM_ERROR (-4)
#define Z_BUF_ERROR (-5)
#define Z_VERSION_ERROR (-6)

typedef voidpf (*alloc_func)(voidpf opaque, uInt items, uInt size);
typedef void (*free_func)(voidpf opaque, voidpf address);
typedef uLong (*check_func)(uLong check, const Bytef *buf, uInt len);

struct internal_state;

typedef struct z_stream_s {
    Bytef *next_in;                    /* 0x00 */
    uInt avail_in;                     /* 0x04 */
    uLong total_in;                    /* 0x08 */
    Bytef *next_out;                   /* 0x0C */
    uInt avail_out;                    /* 0x10 */
    uLong total_out;                   /* 0x14 */
    char *msg;                         /* 0x18 */
    struct internal_state *state;      /* 0x1C */
    alloc_func zalloc;                 /* 0x20 */
    free_func zfree;                   /* 0x24 */
    voidpf opaque;                     /* 0x28 */
    int data_type;                     /* 0x2C */
    uLong adler;                       /* 0x30 */
    uLong reserved;                    /* 0x34 */
} z_stream;

typedef z_stream *z_streamp;

/* Huffman table entry. */
typedef struct inflate_huft_s inflate_huft;
struct inflate_huft_s {
    union {
        struct {
            Byte Exop;                 /* extra bits or operation */
            Byte Bits;                 /* bits in this code or subcode */
        } what;
        Bytef *pad;
    } word;                            /* 0x00 */
    union {
        uInt Base;
        inflate_huft *Next;
    } more;                            /* 0x04 */
};

typedef struct inflate_codes_state inflate_codes_statef;

typedef enum inflate_block_mode {
    TYPE, LENS, STORED, TABLE, BTREE, DTREE, CODES, DRY, DONE, BAD
} inflate_block_mode;

typedef struct inflate_blocks_state {
    inflate_block_mode mode;           /* 0x00 */
    union {
        uInt left;
        struct {
            uInt table;
            uInt index;
            uIntf *blens;
            uInt bb;
            inflate_huft *tb;
        } trees;
        struct {
            inflate_huft *tl;
            inflate_huft *td;
            inflate_codes_statef *codes;
        } decode;
    } sub;                             /* 0x04 */
    uInt last;                         /* 0x18 */
    uInt bitk;                         /* 0x1C */
    uLong bitb;                        /* 0x20 */
    Bytef *window;                     /* 0x24 */
    Bytef *end;                        /* 0x28 */
    Bytef *read;                       /* 0x2C */
    Bytef *write;                      /* 0x30 */
    check_func checkfn;                /* 0x34 */
    uLong check;                       /* 0x38 */
} inflate_blocks_statef;

/* inflate.c's per-stream state (struct internal_state in the PDB). */
/* enum mode_t in the PDB; I_ added here because inflate_block_mode, in
 * the same header, also has DONE and BAD (the original kept each in its
 * own file). */
typedef enum inflate_mode {
    I_METHOD, I_FLAG, I_DICT4, I_DICT3, I_DICT2, I_DICT1, I_DICT0,
    I_BLOCKS, I_CHECK4, I_CHECK3, I_CHECK2, I_CHECK1, I_DONE, I_BAD
} inflate_mode;

struct internal_state {
    inflate_mode mode;                 /* 0x00 enum mode_t */
    union {
        uInt method;                   /* header byte */
        struct {
            uLong was;                 /* check computed */
            uLong need;                /* check from the stream */
        } check;
        uInt marker;                   /* for inflateSync */
    } sub;                             /* 0x04 */
    int nowrap;                        /* 0x0C no zlib header or check */
    uInt wbits;                        /* 0x10 log2 of the window size */
    inflate_blocks_statef *blocks;     /* 0x14 */
};

#define Z_DEFLATED 8
#define PRESET_DICT 0x20

inflate_blocks_statef *inflate_blocks_new(z_streamp z, check_func c, uInt w);
int inflate_blocks(inflate_blocks_statef *s, z_streamp z, int r);
void inflate_blocks_reset(inflate_blocks_statef *s, z_streamp z, uLongf *c);
int inflate_blocks_free(inflate_blocks_statef *s, z_streamp z, uLongf *c);

void *AllocHiMem(int amount);
void *memcpy(void *dst, const void *src, unsigned int n);
#pragma intrinsic(memcpy)

voidpf zcalloc(voidpf opaque, unsigned items, unsigned size);
void zcfree(voidpf opaque, voidpf ptr);

/* The version string the inflateInit macro passes. The original's literal
 * sits in .data ("1.0.4" at 0x12FB48); C names that copy instead of
 * emitting its own. */
extern char zlib_version_str[];
#define ZLIB_VERSION zlib_version_str

int inflateInit_(z_streamp strm, const char *version, int stream_size);
#define inflateInit(strm) inflateInit_((strm), ZLIB_VERSION, sizeof(z_stream))
int inflate(z_streamp strm, int flush);
int inflateEnd(z_streamp strm);

/* infutil.c's table of low-bit masks, inflate_mask[n] = (1 << n) - 1. */
extern uInt inflate_mask[17];

/* infcodes.c's state (struct inflate_codes_state in the PDB); its enum is
 * mode_t there too, C_ added for the same reason as I_. */
typedef enum inflate_codes_mode {
    C_START, C_LEN, C_LENEXT, C_DIST, C_DISTEXT, C_COPY, C_LIT, C_WASH,
    C_END, C_BADCODE
} inflate_codes_mode;

struct inflate_codes_state {
    inflate_codes_mode mode;           /* 0x00 */
    uInt len;                          /* 0x04 */
    union {
        struct {
            inflate_huft *tree;        /* 0x08 */
            uInt need;                 /* 0x0C */
        } code;
        uInt lit;                      /* 0x08 */
        struct {
            uInt get;                  /* 0x08 */
            uInt dist;                 /* 0x0C */
        } copy;
    } sub;                             /* 0x08 */
    Byte lbits;                        /* 0x10 */
    Byte dbits;                        /* 0x11 */
    inflate_huft *ltree;               /* 0x14 */
    inflate_huft *dtree;               /* 0x18 */
};

inflate_codes_statef *inflate_codes_new(uInt bl, uInt bd, inflate_huft *tl,
                                        inflate_huft *td, z_streamp z);
int inflate_codes(inflate_blocks_statef *s, z_streamp z, int r);
void inflate_codes_free(inflate_codes_statef *c, z_streamp z);

/* The bit-buffer and window helpers infcodes.c and infblock.c share, each
 * function keeping the stream's input (p, n), bit buffer (b, k) and window
 * output (q, m) in locals. */
#define ZU_SAVEBITS { s->bitb = b; s->bitk = k; }
#define ZU_SAVEIN { z->avail_in = n; z->total_in += p - z->next_in; z->next_in = p; }
#define ZU_SAVEOUT { s->write = q; }
#define ZU_SAVE { ZU_SAVEBITS ZU_SAVEIN ZU_SAVEOUT }
#define ZU_LEAVE { ZU_SAVE return inflate_flush(s, z, r); }
#define ZU_LOADIN { p = z->next_in; n = z->avail_in; b = s->bitb; k = s->bitk; }
#define ZU_ROOM (uInt)(q < s->read ? s->read - q - 1 : s->end - q)
#define ZU_LOADOUT { q = s->write; m = ZU_ROOM; }
#define ZU_LOAD { ZU_LOADIN ZU_LOADOUT }
#define ZU_BYTE { if (n) r = Z_OK; else ZU_LEAVE }
#define ZU_GETBITS(j) { while (k < (j)) { ZU_BYTE; n--; b |= ((uLong)*p++) << k; k += 8; } }
#define ZU_DROPBITS(j) { b >>= (j); k -= (j); }
#define ZU_WRAP { if (q == s->end && s->read != s->window) { q = s->window; m = ZU_ROOM; } }
#define ZU_FLUSH { ZU_SAVEOUT r = inflate_flush(s, z, r); ZU_LOADOUT }
#define ZU_ROOMOUT { if (m == 0) { ZU_WRAP if (m == 0) { ZU_FLUSH ZU_WRAP if (m == 0) ZU_LEAVE } } r = Z_OK; }
#define ZU_PUT(a) { *q++ = (Byte)(a); m--; }

int inflate_fast(uInt bl, uInt bd, inflate_huft *tl, inflate_huft *td,
                 inflate_blocks_statef *s, z_streamp z);

uLong adler32(uLong adler, const Bytef *buf, uInt len);
int inflate_flush(inflate_blocks_statef *s, z_streamp z, int r);

#endif
