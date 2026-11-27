/* code\mb\mb_model.c, BGLoadObjects: a file static in the original, the
 * read callback MBOX_BGLoadModelDone passes to StartFileRead. Alone in its
 * unit nothing here takes its address, and cl drops an unused static, so
 * it is defined global: mb_model.4b.c, whose own copy cc.py drops, links
 * to this one. The code is the same either way. */

#include "mb/mb_model.h"

void BGLoadObjects(struct fileinfo *finfo)
{
    if (finfo->done != 1)
        finfo->destbuf += finfo->destbufsize;
}
