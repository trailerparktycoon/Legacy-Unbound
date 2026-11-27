/* code\mb\inffast.c: the inner decode loop, used while at least 258
 * output bytes and 10 input bytes are free. */
#include "mb/zlib.h"

/* This file's message literals, in .data; named so the C refers to the
 * original copies (names invented). */
extern char inffast_bad_dist[];         /* "invalid distance code" */
extern char inffast_bad_code[];         /* "invalid literal/length code" */

/* Pull bytes into the bit buffer until it holds at least j bits. */
#define FILL(j) { while (k < (j)) { n--; b |= ((uLong)*p++) << k; k += 8; } }
/* Drop j bits from the bit buffer. */
#define DROP(j) { b >>= (j); k -= (j); }
/* Give back the whole bytes still in the bit buffer, then store state. */
#define SAVE() { \
    s->bitb = b; n += (c = k >> 3); p -= c; k &= 7; \
    s->bitk = k; \
    z->avail_in = n; z->total_in += p - z->next_in; z->next_in = p; \
    s->write = q; }

int inflate_fast(uInt bl, uInt bd, inflate_huft *tl, inflate_huft *td,
                 inflate_blocks_statef *s, z_streamp z)
{
    inflate_huft *t;
    uInt e;
    uLong b;
    uInt k;
    Bytef *p;
    uInt n;
    Bytef *q;
    uInt m;
    uInt ml;
    uInt md;
    uInt c;
    uInt d;
    Bytef *r;

    p = z->next_in;
    n = z->avail_in;
    b = s->bitb;
    k = s->bitk;
    q = s->write;
    m = q < s->read ? (uInt)(s->read - q - 1) : (uInt)(s->end - q);

    ml = inflate_mask[bl];
    md = inflate_mask[bd];

    do {
        FILL(20)
        t = tl + ((uInt)b & ml);
        if ((e = t->word.what.Exop) == 0) {
            DROP(t->word.what.Bits)
            *q++ = (Byte)t->more.Base;
            m--;
            continue;
        }
        for (;;) {
            DROP(t->word.what.Bits)
            if (e & 16) {
                /* length, then its distance */
                e &= 15;
                c = t->more.Base + ((uInt)b & inflate_mask[e]);
                DROP(e)
                FILL(15)
                t = td + ((uInt)b & md);
                e = t->word.what.Exop;
                for (;;) {
                    DROP(t->word.what.Bits)
                    if (e & 16) {
                        e &= 15;
                        FILL(e)
                        d = t->more.Base + ((uInt)b & inflate_mask[e]);
                        DROP(e)
                        m -= c;
                        if ((uInt)(q - s->window) >= d) {
                            r = q - d;
                            *q++ = *r++;
                            c--;
                            *q++ = *r++;
                            c--;
                        } else {
                            /* the source wraps past the window's start */
                            e = d - (uInt)(q - s->window);
                            r = s->end - e;
                            if (c > e) {
                                c -= e;
                                do {
                                    *q++ = *r++;
                                } while (--e);
                                r = s->window;
                            }
                        }
                        do {
                            *q++ = *r++;
                        } while (--c);
                        break;
                    } else if ((e & 64) == 0) {
                        t = t->more.Next + ((uInt)b & inflate_mask[e]);
                        e = t->word.what.Exop;
                    } else {
                        z->msg = inffast_bad_dist;
                        SAVE()
                        return Z_DATA_ERROR;
                    }
                }
                break;
            }
            if ((e & 64) == 0) {
                t = t->more.Next + ((uInt)b & inflate_mask[e]);
                if ((e = t->word.what.Exop) == 0) {
                    DROP(t->word.what.Bits)
                    *q++ = (Byte)t->more.Base;
                    m--;
                    break;
                }
            } else if (e & 32) {
                SAVE()
                return Z_STREAM_END;
            } else {
                z->msg = inffast_bad_code;
                SAVE()
                return Z_DATA_ERROR;
            }
        }
    } while (m >= 258 && n >= 10);

    SAVE()
    return Z_OK;
}
