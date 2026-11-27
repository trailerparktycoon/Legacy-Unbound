/* code\iop\buffile.c, continued: FileBufSeek. Not matching
 * (nonmatching.txt): the original keeps 0 in edi for the compares, the
 * switch bases, the nBuf store and the early returns; ours uses
 * immediates, a compiler-version difference. */
#include "iop/iop.h"

int printf(const char *fmt, ...);

extern char lbl_001310C0[]; /* "DCSERROR: " */
extern char lbl_001310CC[]; /* "Invalid FileBuf\n" */
extern char lbl_001310E0[]; /* "DCSERROR: " */
extern char lbl_001310EC[]; /* "FileBufStart was never called!\n" */

int FileBufSeek(FileBuf *file, int pos, int seek)
{
    int ret = 0;
    int SeekLoc;
    int whence;

    if (file == NULL) {
        printf(lbl_001310C0);
        printf(lbl_001310CC);
    } else if (file->sizeBuf == 0) {
        printf(lbl_001310E0);
        printf(lbl_001310EC);
    } else {
        SeekLoc = pos;
        switch (seek) {
        case 0:
            SeekLoc = pos + file->iFile;
            break;
        case 1:
            SeekLoc = pos + (file->iFile + (file->zFile - file->nFile));
            seek = 0;
            break;
        case 2:
            SeekLoc = pos + (file->iFile + file->zFile);
            seek = 0;
            break;
        }
        switch (seek) {
        case 0: whence = 0; break;
        case 1: whence = 1; break;
        case 2: whence = 2; break;
        }
        SeekLoc = sceLseek(file->fd, SeekLoc, whence);
        file->nBuf = ret;
        file->posBuf = file->hBuf;
        file->nFile = file->zFile + file->iFile - SeekLoc;
        ret = 1;
    }
    return ret;
}
