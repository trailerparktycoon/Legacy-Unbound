/* code\iop\buffile.c, continued: FileBufStart. Loading iFile through the
 * local before the second sceLseek puts it in eax and fd in edx, as in the
 * original; the nFile store comes after posBuf and nBuf. */
#include "iop/iop.h"

int FileBufStart(FileBuf *file)
{
    int ret = 0;
    int n;

    if (file->sizeBuf == 0) {
        if (file->zFile <= 0) {
            file->zFile = sceLseek(file->fd, 0, 2) - file->iFile;
            if (file->zFile <= 0) {
                sceClose(file->fd);
                file->fd = -1;
                return -1;
            }
        }
        file->sizeBuf = 0x20000;
        n = file->iFile;
        n = sceLseek(file->fd, n, 0);
        file->posBuf = file->hBuf;
        file->nBuf = 0;
        file->nFile = file->iFile - n + file->zFile;
        ret = 1;
    }
    return ret;
}
