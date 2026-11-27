/* code\iop\adstream.c, split into several units (adstream.c,
 * adstream.2.c, ...) around functions that can't be landed yet. */
#ifndef IOP_ADSTREAM_H
#define IOP_ADSTREAM_H

#include <string.h>
#include "iop/iop.h"

/* The original's file statics, declared extern and named in
 * symbols_manual.txt. cl knows a static whose address is never taken can't
 * be reached through a pointer, so it moves loads of them past stores
 * through ads; an extern gets no such guarantee. Assume-no-aliasing
 * (#pragma optimize "a") gives back the original's code for these units. */
#pragma optimize("a", on)

extern unsigned int bankNeedNotify;
extern unsigned char *gBuf;
extern int gBuf_z;
extern ADS gADS[1];
extern intptr_t gAddrSpuNext;
extern intptr_t gAddrSpuTop;
extern unsigned int sizeVoiceLoop;
extern unsigned int halfVoiceLoop;
extern unsigned int sShortenedSizeVoiceLoop;
extern unsigned int sShortenedHalfVoiceLoop;

#endif
