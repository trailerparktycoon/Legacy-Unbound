/* code\mb\infcodes.c: zlib 1.0.4's literal/length and distance decoder
 * for one deflate block. */
#include "mb/zlib.h"

extern char lbl_0012C5F8[]; /* "invalid literal/length code" */
extern char lbl_0012C614[]; /* "invalid distance code" */

inflate_codes_statef *inflate_codes_new(uInt bl, uInt bd, inflate_huft *tl,
                                        inflate_huft *td, z_streamp z)
{
    inflate_codes_statef *c;

    c = (inflate_codes_statef *)(*z->zalloc)(z->opaque, 1, sizeof(struct inflate_codes_state));
    if (c != Z_NULL) {
        c->mode = C_START;
        c->lbits = (Byte)bl;
        c->dbits = (Byte)bd;
        c->ltree = tl;
        c->dtree = td;
    }
    return c;
}

int inflate_codes(inflate_blocks_statef *s, z_streamp z, int r)
{
    uInt j;                 /* bits wanted */
    inflate_huft *t;        /* table entry */
    uInt e;                 /* its extra bits or operation */
    uLong b;                /* bit buffer */
    uInt k;                 /* bits in it */
    Bytef *p;               /* input */
    uInt n;                 /* input bytes left */
    Bytef *q;               /* window output */
    uInt m;                 /* room left before read or end */
    Bytef *f;               /* where a copy comes from */
    inflate_codes_statef *c = s->sub.decode.codes;

    ZU_LOAD
    while (1) {
        switch (c->mode) {
        case C_START:
            if (m >= 258 && n >= 10) {
                ZU_SAVE
                r = inflate_fast(c->lbits, c->dbits, c->ltree, c->dtree, s, z);
                ZU_LOAD
                if (r != Z_OK) {
                    c->mode = r == Z_STREAM_END ? C_WASH : C_BADCODE;
                    break;
                }
            }
            c->sub.code.need = c->lbits;
            c->sub.code.tree = c->ltree;
            c->mode = C_LEN;
        case C_LEN:
            j = c->sub.code.need;
            ZU_GETBITS(j)
            t = c->sub.code.tree + ((uInt)b & inflate_mask[j]);
            ZU_DROPBITS(t->word.what.Bits)
            e = (uInt)t->word.what.Exop;
            if (e == 0) {
                c->sub.lit = t->more.Base;
                c->mode = C_LIT;
                break;
            }
            if (e & 16) {
                c->sub.copy.get = e & 15;
                c->len = t->more.Base;
                c->mode = C_LENEXT;
                break;
            }
            if ((e & 64) == 0) {
                c->sub.code.need = e;
                c->sub.code.tree = t->more.Next;
                break;
            }
            if (e & 32) {
                c->mode = C_WASH;
                break;
            }
            c->mode = C_BADCODE;
            z->msg = lbl_0012C5F8;
            r = Z_DATA_ERROR;
            ZU_LEAVE
        case C_LENEXT:
            j = c->sub.copy.get;
            ZU_GETBITS(j)
            c->len += (uInt)b & inflate_mask[j];
            ZU_DROPBITS(j)
            c->sub.code.need = c->dbits;
            c->sub.code.tree = c->dtree;
            c->mode = C_DIST;
        case C_DIST:
            j = c->sub.code.need;
            ZU_GETBITS(j)
            t = c->sub.code.tree + ((uInt)b & inflate_mask[j]);
            ZU_DROPBITS(t->word.what.Bits)
            e = (uInt)t->word.what.Exop;
            if (e & 16) {
                c->sub.copy.get = e & 15;
                c->sub.copy.dist = t->more.Base;
                c->mode = C_DISTEXT;
                break;
            }
            if ((e & 64) == 0) {
                c->sub.code.need = e;
                c->sub.code.tree = t->more.Next;
                break;
            }
            c->mode = C_BADCODE;
            z->msg = lbl_0012C614;
            r = Z_DATA_ERROR;
            ZU_LEAVE
        case C_DISTEXT:
            j = c->sub.copy.get;
            ZU_GETBITS(j)
            c->sub.copy.dist += (uInt)b & inflate_mask[j];
            ZU_DROPBITS(j)
            c->mode = C_COPY;
        case C_COPY:
            f = (uInt)(q - s->window) < c->sub.copy.dist
                ? s->end - (c->sub.copy.dist - (q - s->window))
                : q - c->sub.copy.dist;
            while (c->len) {
                ZU_ROOMOUT
                ZU_PUT(*f++)
                if (f == s->end)
                    f = s->window;
                c->len--;
            }
            c->mode = C_START;
            break;
        case C_LIT:
            ZU_ROOMOUT
            ZU_PUT(c->sub.lit)
            c->mode = C_START;
            break;
        case C_WASH:
            ZU_FLUSH
            if (s->read != s->write)
                ZU_LEAVE
            c->mode = C_END;
        case C_END:
            r = Z_STREAM_END;
            ZU_LEAVE
        case C_BADCODE:
            r = Z_DATA_ERROR;
            ZU_LEAVE
        default:
            r = Z_STREAM_ERROR;
            ZU_LEAVE
        }
    }
}

void inflate_codes_free(inflate_codes_statef *c, z_streamp z)
{
    (*z->zfree)(z->opaque, c);
}
