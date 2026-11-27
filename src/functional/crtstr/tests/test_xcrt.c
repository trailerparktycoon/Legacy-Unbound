/* Known answers for the functional C runtime routines on any host (no
 * game files): the cases where the Xbox runtime differs from a typical
 * host C library. difftest.c checks everything against the originals on
 * the boot path. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../xcrt.h"

static int failed;
#define CHECK(c) do { if (!(c)) { printf("test_xcrt: FAIL %s (line %d)\n", #c, __LINE__); failed++; } } while (0)

static int cmp_int(const void *a, const void *b)
{
    int x = *(const int *)a, y = *(const int *)b;
    return x < y ? -1 : x > y;
}

int main(void)
{
    char buf[16];
    static const xcrt_wchar w1[] = {'a', 0x8001, 0}, w2[] = {'a', 0x0001, 0};
    int pairs[24][2], k;

    xcrt_locale_c();

    /* Orders, not differences. */
    CHECK(xcrt_strncmp("abc", "abz", 3) == -1);
    CHECK(xcrt_strncmp("abz", "abc", 3) == 1);
    CHECK(xcrt_strncmp("ab\xff", "ab\x01", 3) == 1);        /* unsigned bytes */
    CHECK(xcrt_strncmp("abc", "abd", 2) == 0);
    CHECK(xcrt_stricmp("HELLO", "hellp") == -1);            /* C locale: a sign */
    CHECK(xcrt_stricmp("Hello", "hELLO") == 0);
    CHECK(xcrt_wcscmp(w1, w2) == 1);
    CHECK(xcrt_toupper('q') == 'Q' && xcrt_toupper('Q') == 'Q' && xcrt_tolower('Q') == 'q');

    /* NUL is a character for strchr and strrchr. */
    strcpy(buf, "a.b.c");
    CHECK(xcrt_strchr(buf, 0) == buf + 5 && xcrt_strrchr(buf, 0) == buf + 5);
    CHECK(xcrt_strrchr(buf, '.') == buf + 3 && xcrt_strchr(buf, 0x100 + '.') == buf + 1);
    CHECK(xcrt_strstr(buf, "") == buf && xcrt_strstr(buf, "c") == buf + 4);

    /* strncpy pads, strncat terminates. */
    memset(buf, 'x', sizeof buf);
    xcrt_strncpy(buf, "ab", 5);
    CHECK(memcmp(buf, "ab\0\0\0x", 6) == 0);
    strcpy(buf, "ab");
    xcrt_strncat(buf, "cdef", 2);
    CHECK(strcmp(buf, "abcd") == 0);

    /* x87 integer indefinite, not saturation. */
    CHECK(xcrt_ftol2(-2.75) == -2 && xcrt_ftol2(2.75) == 2);
    CHECK(xcrt_ftol2(1e30) == INT64_MIN && xcrt_ftol2(-1e30) == INT64_MIN);
    CHECK(xcrt_ftol2(NAN) == INT64_MIN && xcrt_ftol2(INFINITY) == INT64_MIN);
    CHECK((int32_t)xcrt_ftol2(4294967296.0 + 5.0) == 5);   /* (int) keeps the low half */
    CHECK(xcrt_aulldiv(0xFFFFFFFFFFFFFFFFull, 0x100000001ull) == 0xFFFFFFFFull);

    /* qsort's order of equal keys is the original algorithm's: keys
     * 0..3 repeated, payload the original index. */
    for (k = 0; k < 24; k++) {
        pairs[k][0] = (k * 7) % 4;
        pairs[k][1] = k;
    }
    xcrt_qsort(pairs, 24, sizeof pairs[0], cmp_int);
    for (k = 1; k < 24; k++)
        CHECK(pairs[k - 1][0] <= pairs[k][0]);
    {
        /* Recorded from the original on the boot path (difftest.c's comparator). */
        static const int payload[24] = {0, 20, 16, 12, 4, 8, 15, 7, 19, 23, 3, 11,
                                        10, 22, 14, 18, 2, 6, 5, 1, 21, 13, 9, 17};
        int same = 1;
        for (k = 0; k < 24; k++)
            same &= pairs[k][1] == payload[k];
        CHECK(same);
        if (!same) {
            printf("test_xcrt: payload order");
            for (k = 0; k < 24; k++)
                printf(" %d", pairs[k][1]);
            printf("\n");
        }
    }
    {
        int arr[6] = {1, 3, 3, 3, 5, 7}, key = 3;
        CHECK(xcrt_bsearch(&key, arr, 6, sizeof arr[0], cmp_int) == &arr[2]);
        key = 4;
        CHECK(xcrt_bsearch(&key, arr, 6, sizeof arr[0], cmp_int) == NULL);
        CHECK(xcrt_bsearch(&key, arr, 0, sizeof arr[0], cmp_int) == NULL);
    }

    printf("test_xcrt: %s\n", failed ? "FAIL" : "PASS");
    return failed != 0;
}
