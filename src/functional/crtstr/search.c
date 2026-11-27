/* bsearch and qsort of the Xbox C runtime.
 *
 * Both follow the original's steps exactly, not just its contract: with
 * equal keys, which element bsearch returns and where qsort leaves equal
 * elements depend on the order of comparisons and swaps. A host qsort
 * (newlib's on the Switch) orders equal elements differently, and a game
 * that sorts objects by distance would then draw or update them in another
 * order.
 */
#include "xcrt.h"

/* Elements are addressed through char pointers; unsigned compares and
 * signed differences, as the original makes them. */

void *xcrt_bsearch(const void *key, const void *base, uint32_t num, uint32_t width, xcrt_cmp cmp)
{
    const char *lo = (const char *)base, *hi;
    /* The original computes hi = base - width for num 0 and finds
     * nothing; say so without the wrapped pointer. */
    if (num == 0)
        return NULL;
    hi = lo + (size_t)(num - 1) * width;
    while (lo <= hi) {
        uint32_t half = num / 2;
        if (half) {
            uint32_t odd = num & 1;
            const char *mid = lo + (size_t)(odd ? half : half - 1) * width;
            int r = cmp(key, mid);
            if (r == 0)
                return (void *)mid;
            if (r < 0) {
                hi = mid - width;
                num = odd ? half : half - 1;
            } else {
                lo = mid + width;
                num = half;
            }
        } else if (num) {
            return cmp(key, lo) ? NULL : (void *)lo;
        } else {
            break;
        }
    }
    return NULL;
}

static void swap(char *a, char *b, uint32_t width)
{
    if (a != b) {
        while (width--) {
            char t = *a;
            *a++ = *b;
            *b++ = t;
        }
    }
}

void xcrt_shortsort(char *lo, char *hi, uint32_t width, xcrt_cmp cmp)
{
    while (hi > lo) {
        char *max = lo, *p;
        for (p = lo + width; p <= hi; p += width)
            if (cmp(p, max) > 0)
                max = p;
        swap(max, hi, width);
        hi -= width;
    }
}

#define CUTOFF 8
#define STKSIZ 30       /* the original's: 8 * sizeof(void *) - 2 on 32-bit */

void xcrt_qsort(void *base, uint32_t num, uint32_t width, xcrt_cmp cmp)
{
    char *lo, *hi, *mid, *loguy, *higuy;
    char *lostk[STKSIZ], *histk[STKSIZ];
    int stkptr = 0;
    uint32_t size;

    if (num < 2 || width == 0)
        return;
    lo = (char *)base;
    hi = lo + (size_t)width * (num - 1);
recurse:
    size = (uint32_t)((size_t)(hi - lo) / width) + 1;
    if (size <= CUTOFF) {
        xcrt_shortsort(lo, hi, width, cmp);
    } else {
        /* Median of three into lo, mid, hi. */
        mid = lo + (size_t)(size / 2) * width;
        if (cmp(lo, mid) > 0)
            swap(lo, mid, width);
        if (cmp(lo, hi) > 0)
            swap(lo, hi, width);
        if (cmp(mid, hi) > 0)
            swap(mid, hi, width);

        loguy = lo;
        higuy = hi;
        for (;;) {
            if (mid > loguy) {
                do {
                    loguy += width;
                } while (loguy < mid && cmp(loguy, mid) <= 0);
            }
            if (mid <= loguy) {
                do {
                    loguy += width;
                } while (loguy <= hi && cmp(loguy, mid) <= 0);
            }
            do {
                higuy -= width;
            } while (higuy > mid && cmp(higuy, mid) > 0);
            if (higuy < loguy)
                break;
            swap(loguy, higuy, width);
            /* The partition element moved with the swap. */
            if (mid == higuy)
                mid = loguy;
        }

        /* Skip the elements equal to the partition element. */
        higuy += width;
        if (mid < higuy) {
            do {
                higuy -= width;
            } while (higuy > mid && cmp(higuy, mid) == 0);
        }
        if (mid >= higuy) {
            do {
                higuy -= width;
            } while (higuy > lo && cmp(higuy, mid) == 0);
        }

        /* Sort the smaller part next and stack the larger. */
        if (higuy - lo >= hi - loguy) {
            if (lo < higuy) {
                lostk[stkptr] = lo;
                histk[stkptr] = higuy;
                ++stkptr;
            }
            if (loguy < hi) {
                lo = loguy;
                goto recurse;
            }
        } else {
            if (loguy < hi) {
                lostk[stkptr] = loguy;
                histk[stkptr] = hi;
                ++stkptr;
            }
            if (lo < higuy) {
                hi = higuy;
                goto recurse;
            }
        }
    }
    --stkptr;
    if (stkptr >= 0) {
        lo = lostk[stkptr];
        hi = histk[stkptr];
        goto recurse;
    }
}
