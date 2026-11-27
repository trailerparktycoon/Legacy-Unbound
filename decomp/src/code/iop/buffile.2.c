/* code\iop\buffile.c, continued: FileBufClose to FileBufReopen.
 * FileBufReady is not in the image; FileBufStart is buffile.5.c. */
#include "iop/iop.h"

int FileBufClose(FileBuf *file)
{
    int ret = 0;

    if (file != NULL) {
        if (file->fd >= 0)
            sceClose(file->fd);
        file->fd = -1;
        file->posBuf = 0;
        file->nBuf = 0;
        file->nFile = 0;
        file->zFile = 0;
        file->sizeBuf = 0;
        ret = 1;
    }
    return ret;
}

void FileBufAsync(FileBuf *file, int async)
{
    if (file != NULL)
        file->async = !async;
}

int FileBufReopen(FileBuf *file, FILEBUF_OPEN *fo)
{
    FileBufClose(file);
    return _fbOpen(file, fo);
}

/* FileBufStart (0xAFF60) is buffile.5.c. */
