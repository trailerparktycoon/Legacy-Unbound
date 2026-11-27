/* code\mb\infblock.c: zlib 1.0.4's deflate block reader: block headers,
 * stored blocks and the dynamic tables, handing coded blocks to
 * infcodes.c. */
#include "mb/zlib.h"

int inflate_trees_bits(uIntf *c, uIntf *bb, inflate_huft **tb, z_streamp z);
int inflate_trees_dynamic(uInt nl, uInt nd, uIntf *c, uIntf *bl, uIntf *bd,
                          inflate_huft **tl, inflate_huft **td, z_streamp z);
int inflate_trees_fixed(uIntf *bl, uIntf *bd, inflate_huft **tl, inflate_huft **td);
int inflate_trees_free(inflate_huft *t, z_streamp z);

/* The order the code-length code lengths come in (.data). */
extern uInt border[19];

extern char lbl_0012C584[]; /* "invalid block type" */
extern char lbl_0012C598[]; /* "invalid stored block lengths" */
extern char lbl_0012C5B8[]; /* "too many length or distance symbols" */
extern char lbl_0012C5DC[]; /* "invalid bit length repeat" */

void inflate_blocks_reset(inflate_blocks_statef *s, z_streamp z, uLongf *c)
{
    if (s->checkfn != Z_NULL)
        *c = s->check;
    if (s->mode == BTREE || s->mode == DTREE)
        (*z->zfree)(z->opaque, s->sub.trees.blens);
    if (s->mode == CODES) {
        inflate_codes_free(s->sub.decode.codes, z);
        inflate_trees_free(s->sub.decode.td, z);
        inflate_trees_free(s->sub.decode.tl, z);
    }
    s->mode = TYPE;
    s->bitk = 0;
    s->bitb = 0;
    s->read = s->write = s->window;
    if (s->checkfn != Z_NULL)
        z->adler = s->check = (*s->checkfn)(0L, Z_NULL, 0);
}

inflate_blocks_statef *inflate_blocks_new(z_streamp z, check_func c, uInt w)
{
    inflate_blocks_statef *s;

    if ((s = (inflate_blocks_statef *)(*z->zalloc)(z->opaque, 1, sizeof(struct inflate_blocks_state))) == Z_NULL)
        return s;
    if ((s->window = (Bytef *)(*z->zalloc)(z->opaque, 1, w)) == Z_NULL) {
        (*z->zfree)(z->opaque, s);
        return Z_NULL;
    }
    s->end = s->window + w;
    s->checkfn = c;
    s->mode = TYPE;
    inflate_blocks_reset(s, z, &s->check);
    return s;
}

int inflate_blocks(inflate_blocks_statef *s, z_streamp z, int r)
{
    uInt t;
    uLong b;
    uInt k;
    Bytef *p;
    uInt n;
    Bytef *q;
    uInt m;

    ZU_LOAD
    while (1) {
        switch (s->mode) {
        case TYPE:
            ZU_GETBITS(3)
            t = (uInt)b & 7;
            s->last = t & 1;
            switch (t >> 1) {
            case 0:     /* stored: skip to the byte boundary */
                ZU_DROPBITS(3)
                t = k & 7;
                ZU_DROPBITS(t)
                s->mode = LENS;
                break;
            case 1:     /* fixed codes */
                {
                    uInt bl, bd;
                    inflate_huft *tl, *td;

                    inflate_trees_fixed(&bl, &bd, &tl, &td);
                    s->sub.decode.codes = inflate_codes_new(bl, bd, tl, td, z);
                    if (s->sub.decode.codes == Z_NULL) {
                        r = Z_MEM_ERROR;
                        ZU_LEAVE
                    }
                    s->sub.decode.tl = Z_NULL;
                    s->sub.decode.td = Z_NULL;
                }
                ZU_DROPBITS(3)
                s->mode = CODES;
                break;
            case 2:     /* dynamic codes */
                ZU_DROPBITS(3)
                s->mode = TABLE;
                break;
            case 3:
                ZU_DROPBITS(3)
                s->mode = BAD;
                z->msg = lbl_0012C584;
                r = Z_DATA_ERROR;
                ZU_LEAVE
            }
            break;
        case LENS:
            ZU_GETBITS(32)
            if ((((~b) >> 16) & 0xffff) != (b & 0xffff)) {
                s->mode = BAD;
                z->msg = lbl_0012C598;
                r = Z_DATA_ERROR;
                ZU_LEAVE
            }
            s->sub.left = (uInt)b & 0xffff;
            b = k = 0;
            s->mode = s->sub.left ? STORED : (s->last ? DRY : TYPE);
            break;
        case STORED:
            if (n == 0)
                ZU_LEAVE
            ZU_ROOMOUT
            t = s->sub.left;
            if (t > n)
                t = n;
            if (t > m)
                t = m;
            memcpy(q, p, t);
            p += t;
            n -= t;
            q += t;
            m -= t;
            if ((s->sub.left -= t) != 0)
                break;
            s->mode = s->last ? DRY : TYPE;
            break;
        case TABLE:
            ZU_GETBITS(14)
            s->sub.trees.table = t = (uInt)b & 0x3fff;
            if ((t & 0x1f) > 29 || ((t >> 5) & 0x1f) > 29) {
                s->mode = BAD;
                z->msg = lbl_0012C5B8;
                r = Z_DATA_ERROR;
                ZU_LEAVE
            }
            t = 258 + (t & 0x1f) + ((t >> 5) & 0x1f);
            if (t < 19)
                t = 19;
            if ((s->sub.trees.blens = (uIntf *)(*z->zalloc)(z->opaque, t, sizeof(uInt))) == Z_NULL) {
                r = Z_MEM_ERROR;
                ZU_LEAVE
            }
            ZU_DROPBITS(14)
            s->sub.trees.index = 0;
            s->mode = BTREE;
        case BTREE:
            while (s->sub.trees.index < 4 + (s->sub.trees.table >> 10)) {
                ZU_GETBITS(3)
                s->sub.trees.blens[border[s->sub.trees.index++]] = (uInt)b & 7;
                ZU_DROPBITS(3)
            }
            while (s->sub.trees.index < 19)
                s->sub.trees.blens[border[s->sub.trees.index++]] = 0;
            s->sub.trees.bb = 7;
            t = inflate_trees_bits(s->sub.trees.blens, &s->sub.trees.bb, &s->sub.trees.tb, z);
            if (t != Z_OK) {
                r = t;
                if (r == Z_DATA_ERROR)
                    s->mode = BAD;
                ZU_LEAVE
            }
            s->sub.trees.index = 0;
            s->mode = DTREE;
        case DTREE:
            while (t = s->sub.trees.table,
                   s->sub.trees.index < 258 + (t & 0x1f) + ((t >> 5) & 0x1f)) {
                inflate_huft *h;
                uInt i, j, c;

                t = s->sub.trees.bb;
                ZU_GETBITS(t)
                h = s->sub.trees.tb + ((uInt)b & inflate_mask[t]);
                t = h->word.what.Bits;
                c = h->more.Base;
                if (c < 16) {
                    ZU_DROPBITS(t)
                    s->sub.trees.blens[s->sub.trees.index++] = c;
                } else {
                    /* 16: repeat the last length, 17 and 18: zeros */
                    i = c == 18 ? 7 : c - 14;
                    j = c == 18 ? 11 : 3;
                    ZU_GETBITS(t + i)
                    ZU_DROPBITS(t)
                    j += (uInt)b & inflate_mask[i];
                    ZU_DROPBITS(i)
                    i = s->sub.trees.index;
                    t = s->sub.trees.table;
                    if (i + j > 258 + (t & 0x1f) + ((t >> 5) & 0x1f) ||
                        (c == 16 && i < 1)) {
                        s->mode = BAD;
                        z->msg = lbl_0012C5DC;
                        r = Z_DATA_ERROR;
                        ZU_LEAVE
                    }
                    c = c == 16 ? s->sub.trees.blens[i - 1] : 0;
                    do {
                        s->sub.trees.blens[i++] = c;
                    } while (--j);
                    s->sub.trees.index = i;
                }
            }
            inflate_trees_free(s->sub.trees.tb, z);
            s->sub.trees.tb = Z_NULL;
            {
                uInt bl, bd;
                inflate_huft *tl, *td;
                inflate_codes_statef *c;

                bl = 9;
                bd = 6;
                t = s->sub.trees.table;
                t = inflate_trees_dynamic(257 + (t & 0x1f), 1 + ((t >> 5) & 0x1f),
                                          s->sub.trees.blens, &bl, &bd, &tl, &td, z);
                if (t != Z_OK) {
                    if (t == (uInt)Z_DATA_ERROR)
                        s->mode = BAD;
                    r = t;
                    ZU_LEAVE
                }
                if ((c = inflate_codes_new(bl, bd, tl, td, z)) == Z_NULL) {
                    inflate_trees_free(td, z);
                    inflate_trees_free(tl, z);
                    r = Z_MEM_ERROR;
                    ZU_LEAVE
                }
                (*z->zfree)(z->opaque, s->sub.trees.blens);
                s->sub.decode.codes = c;
                s->sub.decode.tl = tl;
                s->sub.decode.td = td;
            }
            s->mode = CODES;
        case CODES:
            ZU_SAVE
            if ((r = inflate_codes(s, z, r)) != Z_STREAM_END)
                return inflate_flush(s, z, r);
            r = Z_OK;
            inflate_codes_free(s->sub.decode.codes, z);
            inflate_trees_free(s->sub.decode.td, z);
            inflate_trees_free(s->sub.decode.tl, z);
            ZU_LOAD
            if (!s->last) {
                s->mode = TYPE;
                break;
            }
            if (k > 7) {
                /* give back the byte inflate_codes read ahead */
                k -= 8;
                n++;
                p--;
            }
            s->mode = DRY;
        case DRY:
            ZU_FLUSH
            if (s->read != s->write)
                ZU_LEAVE
            s->mode = DONE;
        case DONE:
            r = Z_STREAM_END;
            ZU_LEAVE
        case BAD:
            r = Z_DATA_ERROR;
            ZU_LEAVE
        default:
            r = Z_STREAM_ERROR;
            ZU_LEAVE
        }
    }
}

int inflate_blocks_free(inflate_blocks_statef *s, z_streamp z, uLongf *c)
{
    inflate_blocks_reset(s, z, c);
    (*z->zfree)(z->opaque, s->window);
    (*z->zfree)(z->opaque, s);
    return Z_OK;
}
