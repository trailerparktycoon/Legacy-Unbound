/* code\iop\bank.c, PS2ADPCMTo16Bit12KHzPCM: decodes PS2 ADPCM blocks to
 * 16-bit PCM, averaging each four samples into one (48 to 12 kHz). */
#include "iop/bank.h"

extern const double sOldWeight[5];
extern const double sLastWeight[5];

void PS2ADPCMTo16Bit12KHzPCM(unsigned char *Input, unsigned char *Output, int TotalBytes, int *LoopStart)
{
    int StoredOut[3];
    int *In;
    int BytesRemaining;
    int ShiftScale;
    double OldSample;
    double LastSample;
    double Sample;
    unsigned char *Out;
    int word;
    int filter;
    int i;
    int out;
    int n;

    In = (int *)Input;
    Out = Output;
    BytesRemaining = TotalBytes;
    OldSample = 0.0;
    LastSample = 0.0;
    *LoopStart = -1;
    while (BytesRemaining > 0) {
        word = *In++;
        BytesRemaining -= 4;
        ShiftScale = word & 0xF;
        filter = (word >> 4) & 0xF;
        if ((word & 0x400) && *LoopStart == -1 && BytesRemaining > 0x10)
            *LoopStart = Out - Output;
        for (i = 4; i < 32; i++) {
            n = i & 7;
            if (n == 0) {
                word = *In++;
                BytesRemaining -= 4;
            }
            Sample = (short)((short)((word >> (n * 4)) << 12) >> ShiftScale)
                   - LastSample * sLastWeight[filter] - OldSample * sOldWeight[filter];
            out = (int)Sample;
            OldSample = LastSample;
            LastSample = Sample;
            n = i & 3;
            if (n < 3) {
                StoredOut[n] = out;
            } else {
                *(short *)Out = (StoredOut[0] + StoredOut[1] + StoredOut[2] + out) >> 2;
                Out += 2;
            }
        }
    }
}
