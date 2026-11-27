/* The int file handles of fakeps2/fakelib.c's sceOpen and friends, on
 * builds with 64-bit pointers (src/game/patches.txt). The original keeps
 * the FILE * itself in the int, which truncates above 4 GB; here the int
 * is an index into this table. Handles start at 1, so a 0 or negative
 * value is never a live one. */
#include <stdio.h>

#define GDL_FD_MAX 256

static FILE *files[GDL_FD_MAX];

int gdl_fd_put(FILE *fp)
{
    if (!fp)
        return 0;
    for (int i = 1; i < GDL_FD_MAX; i++) {
        if (!files[i]) {
            files[i] = fp;
            return i;
        }
    }
    fprintf(stderr, "gdl: fakelib: more than %d files open\n", GDL_FD_MAX - 1);
    fclose(fp);
    return 0;
}

FILE *gdl_fd_get(int fd)
{
    return fd > 0 && fd < GDL_FD_MAX ? files[fd] : NULL;
}

/* The FILE for fclose, freeing its slot. */
FILE *gdl_fd_take(int fd)
{
    FILE *fp = gdl_fd_get(fd);
    if (fp)
        files[fd] = NULL;
    return fp;
}
