/* The int file handles of fakeps2/fakelib.c's sceOpen and friends, on
 * builds with 64-bit pointers (src/game/patches.txt). The original keeps
 * the FILE * itself in the int, which truncates above 4 GB; here the int
 * is an index into this table. Handles start at 1, so a 0 or negative
 * value is never a live one. */
#include <stdio.h>
#include <string.h>

#define GDL_FD_MAX 256

static FILE *files[GDL_FD_MAX];
/* Files the sound side reads (buffile.c's stream, src/game/patches.txt):
 * their positions follow the mixer, not the game's frames, so rollback
 * leaves them alone. */
static unsigned char side[GDL_FD_MAX];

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
    if (fp) {
        files[fd] = NULL;
        side[fd] = 0;
    }
    return fp;
}

/* fakelib.c, when a file of the disc's can't be opened or read
 * (src/game/patches.txt): its drive was pulled, or the files aren't all
 * there. gdl_fopen has logged which. The hook (net_screen.c) starts the game
 * again at its start screen; it returns when the run has none, and the
 * game's own message box comes up. */
void (*gdl_disc_failed_hook)(void);

void gdl_disc_failed(void)
{
    static int said;

    if (said)
        return;
    said = 1;
    fprintf(stderr, "gdl: a file on the disc can't be opened or read; the game can't go on\n");
    fflush(stderr);
    if (gdl_disc_failed_hook)
        gdl_disc_failed_hook();
}

/* Rollback (netstate.c): each open game file's position, so a re-run frame
 * reads what the first run read (the game streams a file 32 KB a frame
 * through serve_io). Copied out (restore 0) or back (1); returns the bytes
 * it takes, or 0 when cap is too small. A file opened between the save and
 * the restore is closed again; one closed in between stays closed. The
 * sound side's files are skipped. */
int gdl_disc_fseek(FILE *fp, long off, int whence);
int gdl_disc_fclose(FILE *fp);

size_t gdl_fd_sim_state(void *buf, size_t cap, int restore)
{
    unsigned char *p = (unsigned char *)buf;
    long pos;
    size_t need = sizeof(long) * GDL_FD_MAX;

    if (cap < need)
        return 0;
    /* Slot 0 is never a handle: a fixed value, so two saves compare equal. */
    if (!restore) {
        pos = -1;
        memcpy(p, &pos, sizeof pos);
    }
    for (int i = 1; i < GDL_FD_MAX; i++) {
        if (side[i]) {
            if (!restore) {
                pos = -1;
                memcpy(p + sizeof(long) * i, &pos, sizeof pos);
            }
            continue;
        }
        if (restore) {
            memcpy(&pos, p + sizeof(long) * i, sizeof pos);
            if (files[i] && pos >= 0) {
                gdl_disc_fseek(files[i], pos, SEEK_SET);
            } else if (files[i]) {
                /* Opened since the save: the restored game never opened
                 * it, and its next open must get this slot again. */
                gdl_disc_fclose(files[i]);
                files[i] = NULL;
            }
        } else {
            pos = files[i] ? ftell(files[i]) : -1;
            memcpy(p + sizeof(long) * i, &pos, sizeof pos);
        }
    }
    return need;
}

/* The sound side's file fd, under a handle from the table's other end; the
 * new handle. It opens and closes as the mixer plays: among the game's
 * handles it would move them by one on one console and not on another, and
 * a live copy brings the host's handle. */
int gdl_fd_side(int fd)
{
    FILE *fp = gdl_fd_take(fd);
    for (int i = GDL_FD_MAX - 1; fp && i > 0; i--)
        if (!files[i]) {
            files[i] = fp;
            side[i] = 1;
            return i;
        }
    return fd;
}

/* The game's own open files, closed (ml_mem.c's gdl_io_reopen). */
void gdl_fd_close_game(void)
{
    for (int i = 1; i < GDL_FD_MAX; i++)
        if (files[i] && !side[i]) {
            gdl_disc_fclose(files[i]);
            files[i] = NULL;
        }
}
