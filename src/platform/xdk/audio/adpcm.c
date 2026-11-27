/* Xbox ADPCM (format tag 0x0069): IMA ADPCM in fixed blocks.
 *
 * Written from the public IMA ADPCM algorithm (the IMA step and index
 * tables) and the block layout observed in the game's own streams
 * (docs/audio.md):
 *
 *   per channel: int16 first sample, uint8 step index (0..88), uint8 0,
 *   then 32 bytes of 4-bit codes, low nibble first.
 *
 * A block gives 64 samples: the header sample, then 63 decoded codes. The
 * 64th code is padding (always 0 on the disc; the next block's step index
 * equals the index after 63 codes, in every block checked), so it is not
 * decoded. Stereo blocks put the two 4-byte headers first and then
 * alternate 4 bytes of codes per channel, as IMA ADPCM WAV data does; the
 * game itself only plays mono ADPCM buffers.
 */
#include "audio_internal.h"

static const int16_t ima_step[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,
    25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,
    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,   253,   279,
    307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,   876,   963,
    1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,  3327,
    3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493,  10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

static const int8_t ima_index[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

void gdl_xbox_adpcm_decode(const uint8_t *block, int channels, int16_t *out)
{
    int c, k;

    if (channels < 1)
        channels = 1;
    for (c = 0; c < channels; c++) {
        const uint8_t *hdr = block + 4 * c;
        const uint8_t *codes = block + 4 * channels;
        int sample = (int16_t)(hdr[0] | (hdr[1] << 8));
        int index = hdr[2] > 88 ? 88 : hdr[2];

        out[c] = (int16_t)sample;
        for (k = 0; k < GDL_XBOX_ADPCM_SAMPLES - 1; k++) {
            /* 8 codes per 4-byte group, groups alternate between channels. */
            int byte = codes[(k / 8) * 4 * channels + c * 4 + (k % 8) / 2];
            int code = (k & 1) ? byte >> 4 : byte & 15;
            int step = ima_step[index];
            int diff = step >> 3;

            if (code & 1)
                diff += step >> 2;
            if (code & 2)
                diff += step >> 1;
            if (code & 4)
                diff += step;
            sample += (code & 8) ? -diff : diff;
            if (sample > 32767)
                sample = 32767;
            else if (sample < -32768)
                sample = -32768;
            index += ima_index[code & 7];
            if (index < 0)
                index = 0;
            else if (index > 88)
                index = 88;
            out[(k + 1) * channels + c] = (int16_t)sample;
        }
    }
}
