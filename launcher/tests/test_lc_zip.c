/* lc_zip_unpack on one zip, for tools/scripts/test_lc_zip.py:
 *
 *     test_lc_zip ZIP TOP OUTDIR NAME...
 *
 * NAME... is the allow-list. Prints "unpacked: <names>" and exits 0, or
 * "refused: <why>" and exits 1. */
#include "lc_zip.h"

#include <stdio.h>

int main(int argc, char **argv)
{
    const char *allowed[64];
    int present[64];
    char err[512];
    int i, n = 0;

    if (argc < 5 || argc - 4 >= 64) {
        fprintf(stderr, "usage: test_lc_zip ZIP TOP OUTDIR NAME...\n");
        return 2;
    }
    for (i = 4; i < argc; i++)
        allowed[n++] = argv[i];
    allowed[n] = NULL;
    if (lc_zip_unpack(argv[1], argv[2], allowed, present, argv[3], err, (int)sizeof err) != 0) {
        printf("refused: %s\n", err);
        return 1;
    }
    printf("unpacked:");
    for (i = 0; i < n; i++)
        if (present[i])
            printf(" %s", allowed[i]);
    printf("\n");
    return 0;
}
