/* code\iop\buffile.c: buffered file reads for the audio streams.
 * This unit covers _fbOpen to FileBufGet; buffile.4.c has FileBufSeek and
 * buffile.2.c goes on from FileBufClose. */
#include "iop/iop.h"

int printf(const char *fmt, ...);
void *memcpy(void *dst, const void *src, unsigned int n);

/* The file's .bss (PDB .data 0x6F9D8, at +0x116218). */
FileBuf gFileBuf[1] = {0}; /* external: asm data words point into it */
int giCdInfo = 0;          /* unreferenced */

/* Each error print is two calls, a prefix and the message. The strings are
 * not pooled, so each print has its own copy of the prefix. */
extern char lbl_00130FD0[]; /* "DCSERROR: " */
extern char lbl_00130FDC[]; /* "OPEN FILE %s\n" */
extern char lbl_00130FEC[]; /* "DCSERROR: " */
extern char lbl_00130FF8[]; /* "No more FILEBUF handles\n" */
extern char lbl_00131014[]; /* "DCSERROR: " */
extern char lbl_00131020[]; /* "Invalid FileBuf\n" */
extern char lbl_00131034[]; /* "DCSERROR: " */
extern char lbl_00131040[]; /* "FileBufStart was never called!\n" */
extern char lbl_00131060[]; /* "DCSERROR: " */
extern char lbl_0013106C[]; /* "FileBuf read %d wanted %d (nfile %d)\n" */
extern char lbl_00131094[]; /* "DCSERROR: " */
extern char lbl_001310A0[]; /* "FileBuf underrun by %d bytes\n" */

int _fbOpen(FileBuf *file, FILEBUF_OPEN *fo)
{
    int ret = -1;

    file->fd = sceOpen(fo->pathname, 1);
    if (file->fd < 0) {
        printf(lbl_00130FD0);
        printf(lbl_00130FDC, fo->pathname);
    } else {
        file->iFile = fo->start;
        file->zFile = fo->length;
        ret = 1;
    }
    return ret;
}

FileBuf *FileBufOpen(FILEBUF_OPEN *fo)
{
    int i;
    FileBuf *file;

    if (fo->pathname == NULL)
        return gFileBuf;
    for (i = 0; i < 1; i++) {
        if (gFileBuf[i].posBuf == NULL) {
            file = &gFileBuf[i];
            break;
        }
    }
    if (i >= 1) {
        printf(lbl_00130FEC);
        printf(lbl_00130FF8);
        return NULL;
    }
    file->fd = sceOpen(fo->pathname, 1);
    if (file->fd < 0) {
        printf(lbl_00130FD0);
        printf(lbl_00130FDC, fo->pathname);
        return NULL;
    }
    file->iFile = fo->start;
    file->zFile = fo->length;
    return file;
}

int FileBufGet(FileBuf *file, unsigned char *const dst0, int size)
{
    unsigned char *dst = dst0;
    int n, got;

    if (file == NULL || file->fd < 0 || file->posBuf == NULL) {
        printf(lbl_00131014);
        printf(lbl_00131020);
    } else if (file->sizeBuf == 0) {
        printf(lbl_00131034);
        printf(lbl_00131040);
    } else {
        while (size > file->nBuf) {
            if (file->nFile <= 0)
                break;
            if (file->nBuf > 0) {
                memcpy(dst, file->posBuf, file->nBuf);
                dst += file->nBuf;
                size -= file->nBuf;
                file->nBuf = 0;
            }
            file->posBuf = file->hBuf;
            n = file->nFile < file->sizeBuf ? file->nFile : file->sizeBuf;
            got = sceRead(file->fd, file->posBuf, (n + 15) & ~15);
            if (got != ((n + 15) & ~15) && (n != file->nFile || ((got + 15) & ~15) != ((n + 15) & ~15))) {
                printf(lbl_00131060);
                printf(lbl_0013106C, got, n, file->nFile);
            }
            if (got < 0)
                break;
            if (file->nBuf < 0)
                file->posBuf -= file->nBuf;
            file->nFile -= got;
            file->nBuf += got;
            if (file->nFile < 0) {
                file->nBuf += file->nFile;
                file->nFile = 0;
            }
            if (got == 0)
                break;
        }
        if (size > file->nBuf) {
            printf(lbl_00131094);
            printf(lbl_001310A0, size - file->nBuf);
            size = file->nBuf;
        }
        if (size > 0) {
            memcpy(dst, file->posBuf, size);
            dst += size;
            file->posBuf += size;
            file->nBuf -= size;
        }
    }
    return dst - dst0;
}
