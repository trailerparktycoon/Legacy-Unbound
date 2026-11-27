/* code\mb\inftrees.c: zlib 1.0.4's Huffman decoding table builder. */
#include "mb/zlib.h"

#define BMAX 15         /* longest code */
#define N_MAX 288       /* most codes */
#define FIXEDH 530      /* entries the fixed tables take */

/* The deflate length and distance base and extra-bit tables (.data). */
extern uInt cplens[31];
extern uInt cplext[31];
extern uInt cpdist[30];
extern uInt cpdext[30];

/* The fixed tables, built once. */
extern int fixed_built;
extern inflate_huft fixed_mem[FIXEDH];
extern uInt fixed_bl;
extern uInt fixed_bd;
extern inflate_huft *fixed_tl;
extern inflate_huft *fixed_td;

extern char lbl_0012C8F8[]; /* "oversubscribed dynamic bit lengths tree" */
extern char lbl_0012C920[]; /* "incomplete dynamic bit lengths tree" */
extern char lbl_0012C944[]; /* "oversubscribed literal/length tree" */
extern char lbl_0012C968[]; /* "incomplete literal/length tree" */
extern char lbl_0012C988[]; /* "oversubscribed literal/length tree" (distances) */
extern char lbl_0012C9AC[]; /* "incomplete literal/length tree" (distances) */

int inflate_trees_free(inflate_huft *t, z_streamp z);

/* The allocator the fixed tables are built with: hands out fixed_mem from
 * the top down, *q counting the entries left. */
static voidpf falloc(voidpf q, uInt n, uInt s)
{
    *(int *)q -= n;
    return (voidpf)(fixed_mem + *(int *)q);
}

int inflate_trees_free(inflate_huft *t, z_streamp z)
{
    inflate_huft *p;
    inflate_huft *q;
    inflate_huft *r;

    /* the tables are linked through their t[-1] words, newest first:
     * reverse the list, then free from each block's start */
    p = Z_NULL;
    q = t;
    while (q != Z_NULL) {
        r = (q - 1)->more.Next;
        (q - 1)->more.Next = p;
        p = q;
        q = r;
    }
    while (p != Z_NULL) {
        q = (--p)->more.Next;
        (*z->zfree)(z->opaque, p);
        p = q;
    }
    return Z_OK;
}

/* Build the decoding tables for n code lengths b[]; codes from s on use
 * the base and extra-bit lists d[] and e[]. *m is the first table's bit
 * count on entry and its final value on return; the tables are linked
 * from *t. */
static int huft_build(uIntf *b, uInt n, uInt s, uIntf *d, uIntf *e,
                      inflate_huft **t, uIntf *m, z_streamp zs)
{
    uInt a;                 /* codes of length k left */
    uInt c[BMAX + 1];       /* bit length counts */
    uInt f;                 /* table entries a code repeats in */
    int g;                  /* longest code length */
    int h;                  /* table level */
    uInt i;                 /* the current code */
    uInt j;
    int k;                  /* the current code's length */
    int l;                  /* bits per table */
    uIntf *p;
    inflate_huft *q;        /* the current table */
    inflate_huft r;         /* entry being built */
    inflate_huft *u[BMAX];  /* table stack */
    uInt v[N_MAX];          /* values in bit-length order */
    int w;                  /* bits before this table */
    uInt x[BMAX + 1];       /* bit offsets, then code stack */
    uIntf *xp;
    int y;                  /* unused codes */
    uInt z;                 /* entries in the current table */

    /* count the codes of each length */
    p = c;
    *p++ = 0; *p++ = 0; *p++ = 0; *p++ = 0;
    *p++ = 0; *p++ = 0; *p++ = 0; *p++ = 0;
    *p++ = 0; *p++ = 0; *p++ = 0; *p++ = 0;
    *p++ = 0; *p++ = 0; *p++ = 0; *p++ = 0;
    p = b;
    i = n;
    do {
        c[*p++]++;
    } while (--i);
    if (c[0] == n) {
        /* every length zero: no tables */
        *t = (inflate_huft *)Z_NULL;
        *m = 0;
        return Z_OK;
    }

    /* the shortest and longest lengths bound the first table's bits */
    l = *m;
    for (j = 1; j <= BMAX; j++)
        if (c[j])
            break;
    k = j;
    if ((uInt)l < j)
        l = j;
    for (i = BMAX; i; i--)
        if (c[i])
            break;
    g = i;
    if ((uInt)l > i)
        l = i;
    *m = l;

    /* check the lengths don't oversubscribe the code space, and pad the
     * longest length's count out to fill it */
    for (y = 1 << j; j < i; j++, y <<= 1)
        if ((y -= c[j]) < 0)
            return Z_DATA_ERROR;
    if ((y -= c[i]) < 0)
        return Z_DATA_ERROR;
    c[i] += y;

    /* the starting offset of each length in v[] */
    x[1] = j = 0;
    p = c + 1;
    xp = x + 2;
    while (--i)
        *xp++ = (j += *p++);

    /* the values in order of length */
    p = b;
    i = 0;
    do {
        if ((j = *p++) != 0)
            v[x[j]++] = i;
    } while (++i < n);

    /* walk the codes in order, building the tables as they are needed */
    x[0] = i = 0;
    p = v;
    h = -1;
    w = -l;
    u[0] = (inflate_huft *)Z_NULL;
    q = (inflate_huft *)Z_NULL;
    z = 0;
    for (; k <= g; k++) {
        a = c[k];
        while (a--) {
            /* open tables until this code fits */
            while (k > w + l) {
                h++;
                w += l;

                /* the smallest table up to l bits that the codes fill */
                z = (z = g - w) > (uInt)l ? l : z;
                if ((f = 1 << (j = k - w)) > a + 1) {
                    f -= a + 1;
                    xp = c + k;
                    if (j < z)
                        while (++j < z) {
                            if ((f <<= 1) <= *++xp)
                                break;
                            f -= *xp;
                        }
                }
                z = 1 << j;

                /* allocate it, with a link word in front */
                if ((q = (inflate_huft *)(*zs->zalloc)(zs->opaque, z + 1, sizeof(inflate_huft))) == Z_NULL) {
                    if (h)
                        inflate_trees_free(u[0], zs);
                    return Z_MEM_ERROR;
                }
                *t = q + 1;
                *(t = &q->more.Next) = Z_NULL;
                u[h] = ++q;

                /* point the previous table's entry at it */
                if (h) {
                    x[h] = i;
                    r.word.what.Bits = (Byte)l;
                    r.word.what.Exop = (Byte)j;
                    r.more.Next = q;
                    j = i >> (w - l);
                    u[h - 1][j] = r;
                }
            }

            /* the entry for this code */
            r.word.what.Bits = (Byte)(k - w);
            if (p >= v + n) {
                r.word.what.Exop = 128 + 64;    /* invalid code */
            } else if (*p < s) {
                r.word.what.Exop = (Byte)(*p < 256 ? 0 : 32 + 64);
                r.more.Base = *p++;
            } else {
                r.word.what.Exop = (Byte)(e[*p - s] + 16 + 64);
                r.more.Base = d[*p++ - s];
            }

            /* fill every slot the code owns */
            f = 1 << (k - w);
            for (j = i >> w; j < z; j += f)
                q[j] = r;

            /* the next code, counting with the bits reversed */
            for (j = 1 << (k - 1); i & j; j >>= 1)
                i ^= j;
            i ^= j;

            /* close the tables this code finished */
            while ((i & ((1 << w) - 1)) != x[h]) {
                h--;
                w -= l;
            }
        }
    }

    /* an incomplete set is an error unless it is a single code */
    return y != 0 && g != 1 ? Z_BUF_ERROR : Z_OK;
}

int inflate_trees_bits(uIntf *c, uIntf *bb, inflate_huft **tb, z_streamp z)
{
    int r;

    r = huft_build(c, 19, 19, (uIntf *)Z_NULL, (uIntf *)Z_NULL, tb, bb, z);
    if (r == Z_DATA_ERROR) {
        z->msg = lbl_0012C8F8;
    } else if (r == Z_BUF_ERROR) {
        inflate_trees_free(*tb, z);
        z->msg = lbl_0012C920;
        r = Z_DATA_ERROR;
    }
    return r;
}

int inflate_trees_dynamic(uInt nl, uInt nd, uIntf *c, uIntf *bl, uIntf *bd,
                          inflate_huft **tl, inflate_huft **td, z_streamp z)
{
    int r;

    r = huft_build(c, nl, 257, cplens, cplext, tl, bl, z);
    if (r != Z_OK) {
        if (r == Z_DATA_ERROR) {
            z->msg = lbl_0012C944;
        } else if (r == Z_BUF_ERROR) {
            inflate_trees_free(*tl, z);
            z->msg = lbl_0012C968;
            r = Z_DATA_ERROR;
        }
        return r;
    }

    r = huft_build(c + nl, nd, 0, cpdist, cpdext, td, bd, z);
    if (r != Z_OK) {
        if (r == Z_DATA_ERROR) {
            z->msg = lbl_0012C988;
        } else if (r == Z_BUF_ERROR) {
            inflate_trees_free(*td, z);
            z->msg = lbl_0012C9AC;
            r = Z_DATA_ERROR;
        }
        inflate_trees_free(*tl, z);
        return r;
    }
    return Z_OK;
}

int inflate_trees_fixed(uIntf *bl, uIntf *bd, inflate_huft **tl, inflate_huft **td)
{
    if (!fixed_built) {
        int k;
        uInt c[288];
        z_stream z;
        int f = FIXEDH;

        z.zalloc = falloc;
        z.zfree = Z_NULL;
        z.opaque = (voidpf)&f;

        /* the fixed literal/length code */
        for (k = 0; k < 144; k++)
            c[k] = 8;
        for (; k < 256; k++)
            c[k] = 9;
        for (; k < 280; k++)
            c[k] = 7;
        for (; k < 288; k++)
            c[k] = 8;
        fixed_bl = 7;
        huft_build(c, 288, 257, cplens, cplext, &fixed_tl, &fixed_bl, &z);

        /* the fixed distance code */
        for (k = 0; k < 30; k++)
            c[k] = 5;
        fixed_bd = 5;
        huft_build(c, 30, 0, cpdist, cpdext, &fixed_td, &fixed_bd, &z);
        fixed_built = 1;
    }
    *bl = fixed_bl;
    *bd = fixed_bd;
    *tl = fixed_tl;
    *td = fixed_td;
    return Z_OK;
}
