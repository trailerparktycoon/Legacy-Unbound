/* code\mb\infutil.c: copy decoded bytes from the sliding window out to
 * the caller's buffer. */
#include "mb/zlib.h"

int inflate_flush(inflate_blocks_statef *s, z_streamp z, int r)
{
    uInt n;
    Bytef *p;
    Bytef *q;

    p = z->next_out;
    q = s->read;

    /* first the bytes up to the write pointer or the window's end */
    n = (uInt)((q <= s->write ? s->write : s->end) - q);
    if (n > z->avail_out)
        n = z->avail_out;
    if (n != 0 && r == Z_BUF_ERROR)
        r = Z_OK;
    z->avail_out -= n;
    z->total_out += n;
    if (s->checkfn != Z_NULL)
        z->adler = s->check = (*s->checkfn)(s->check, q, n);
    memcpy(p, q, n);
    p += n;
    q += n;

    /* then, if the window wrapped, the bytes from its start */
    if (q == s->end) {
        q = s->window;
        if (s->write == s->end)
            s->write = s->window;
        n = (uInt)(s->write - q);
        if (n > z->avail_out)
            n = z->avail_out;
        if (n != 0 && r == Z_BUF_ERROR)
            r = Z_OK;
        z->avail_out -= n;
        z->total_out += n;
        if (s->checkfn != Z_NULL)
            z->adler = s->check = (*s->checkfn)(s->check, q, n);
        memcpy(p, q, n);
        p += n;
        q += n;
    }

    z->next_out = p;
    s->read = q;
    return r;
}
