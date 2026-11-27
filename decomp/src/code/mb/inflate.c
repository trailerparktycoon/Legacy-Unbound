/* code\mb\inflate.c: the zlib stream wrapper around the block decoder. */
#include "mb/zlib.h"

/* This file's literals, in .data; named so the C refers to the original
 * copies (names invented). */
extern char inflate_version[];          /* "1.0.4" */
extern char inflate_bad_method[];       /* "unknown compression method" */
extern char inflate_bad_window[];       /* "invalid window size" */
extern char inflate_bad_header[];       /* "incorrect header check" */
extern char inflate_need_dict[];        /* "need dictionary" */
extern char inflate_bad_check[];        /* "incorrect data check" */

/* zcfree is empty, so the retail link folded it into AudioEndGame. */
void AudioEndGame(void);

int inflateReset(z_streamp z)
{
    uLong c;

    if (z == Z_NULL || z->state == Z_NULL)
        return Z_STREAM_ERROR;
    z->total_in = z->total_out = 0;
    z->msg = Z_NULL;
    z->state->mode = z->state->nowrap ? I_BLOCKS : I_METHOD;
    inflate_blocks_reset(z->state->blocks, z, &c);
    return Z_OK;
}

int inflateEnd(z_streamp z)
{
    uLong c;

    if (z == Z_NULL || z->state == Z_NULL || z->zfree == Z_NULL)
        return Z_STREAM_ERROR;
    if (z->state->blocks != Z_NULL)
        inflate_blocks_free(z->state->blocks, z, &c);
    z->zfree(z->opaque, z->state);
    z->state = Z_NULL;
    return Z_OK;
}

int inflateInit2_(z_streamp z, int w, const char *version, int stream_size)
{
    if (version == Z_NULL || version[0] != inflate_version[0] ||
        stream_size != sizeof(z_stream))
        return Z_VERSION_ERROR;
    if (z == Z_NULL)
        return Z_STREAM_ERROR;
    z->msg = Z_NULL;
    if (z->zalloc == Z_NULL) {
        z->zalloc = (alloc_func)zcalloc;
        z->opaque = (voidpf)0;
    }
    if (z->zfree == Z_NULL)
        z->zfree = (free_func)AudioEndGame;
    if ((z->state = (struct internal_state *)z->zalloc(z->opaque, 1, sizeof(struct internal_state))) == Z_NULL)
        return Z_MEM_ERROR;
    z->state->blocks = Z_NULL;
    z->state->nowrap = 0;
    if (w < 0) {
        w = -w;
        z->state->nowrap = 1;
    }
    if (w < 8 || w > 15) {
        inflateEnd(z);
        return Z_STREAM_ERROR;
    }
    z->state->wbits = (uInt)w;
    if ((z->state->blocks = inflate_blocks_new(z, z->state->nowrap ? Z_NULL : adler32, (uInt)1 << w)) == Z_NULL) {
        inflateEnd(z);
        return Z_MEM_ERROR;
    }
    inflateReset(z);
    return Z_OK;
}

int inflateInit_(z_streamp z, const char *version, int stream_size)
{
    return inflateInit2_(z, 15, version, stream_size);
}

/* Return r if no input is left, else take one byte. */
#define NEEDBYTE { if (z->avail_in == 0) return r; r = Z_OK; }
#define NEXTBYTE (z->avail_in--, z->total_in++, *z->next_in++)

int inflate(z_streamp z, int f)
{
    int r;
    uInt b;

    if (z == Z_NULL || z->state == Z_NULL || z->next_in == Z_NULL || f < 0)
        return Z_STREAM_ERROR;
    r = Z_BUF_ERROR;
    for (;;) {
        switch (z->state->mode) {
        case I_METHOD:
            NEEDBYTE
            z->state->sub.method = NEXTBYTE;
            if ((z->state->sub.method & 0xF) != Z_DEFLATED) {
                z->state->mode = I_BAD;
                z->msg = inflate_bad_method;
                z->state->sub.marker = 5;
                break;
            }
            if ((z->state->sub.method >> 4) + 8 > z->state->wbits) {
                z->state->mode = I_BAD;
                z->msg = inflate_bad_window;
                z->state->sub.marker = 5;
                break;
            }
            z->state->mode = I_FLAG;
        case I_FLAG:
            NEEDBYTE
            b = NEXTBYTE;
            if (((z->state->sub.method << 8) + b) % 31) {
                z->state->mode = I_BAD;
                z->msg = inflate_bad_header;
                z->state->sub.marker = 5;
                break;
            }
            if (!(b & PRESET_DICT)) {
                z->state->mode = I_BLOCKS;
                break;
            }
            z->state->mode = I_DICT4;
        case I_DICT4:
            NEEDBYTE
            z->state->sub.check.need = (uLong)NEXTBYTE << 24;
            z->state->mode = I_DICT3;
        case I_DICT3:
            NEEDBYTE
            z->state->sub.check.need += (uLong)NEXTBYTE << 16;
            z->state->mode = I_DICT2;
        case I_DICT2:
            NEEDBYTE
            z->state->sub.check.need += (uLong)NEXTBYTE << 8;
            z->state->mode = I_DICT1;
        case I_DICT1:
            NEEDBYTE
            z->state->sub.check.need += (uLong)NEXTBYTE;
            z->adler = z->state->sub.check.need;
            z->state->mode = I_DICT0;
            return Z_NEED_DICT;
        case I_DICT0:
            z->state->mode = I_BAD;
            z->msg = inflate_need_dict;
            z->state->sub.marker = 0;
            return Z_STREAM_ERROR;
        case I_BLOCKS:
            r = inflate_blocks(z->state->blocks, z, r);
            if (r == Z_DATA_ERROR) {
                z->state->mode = I_BAD;
                z->state->sub.marker = 0;
                break;
            }
            if (r != Z_STREAM_END)
                return r;
            r = Z_OK;
            inflate_blocks_reset(z->state->blocks, z, &z->state->sub.check.was);
            if (z->state->nowrap) {
                z->state->mode = I_DONE;
                break;
            }
            z->state->mode = I_CHECK4;
        case I_CHECK4:
            NEEDBYTE
            z->state->sub.check.need = (uLong)NEXTBYTE << 24;
            z->state->mode = I_CHECK3;
        case I_CHECK3:
            NEEDBYTE
            z->state->sub.check.need += (uLong)NEXTBYTE << 16;
            z->state->mode = I_CHECK2;
        case I_CHECK2:
            NEEDBYTE
            z->state->sub.check.need += (uLong)NEXTBYTE << 8;
            z->state->mode = I_CHECK1;
        case I_CHECK1:
            NEEDBYTE
            z->state->sub.check.need += (uLong)NEXTBYTE;
            if (z->state->sub.check.was != z->state->sub.check.need) {
                z->state->mode = I_BAD;
                z->msg = inflate_bad_check;
                z->state->sub.marker = 5;
                break;
            }
            z->state->mode = I_DONE;
        case I_DONE:
            return Z_STREAM_END;
        case I_BAD:
            return Z_DATA_ERROR;
        default:
            return Z_STREAM_ERROR;
        }
    }
}
