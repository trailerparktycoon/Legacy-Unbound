/* code\game\sounds.c, ninth unit: AudioLegendItem and AudioTransport
 * (0x85100-0x85200); see sounds_3.c. AudioGainedLevel before it calls the
 * register-argument static AudioWithName and AudioExplodeWall after it
 * PlayWorldSound. The sound tables are static locals (PDB) in .data. */
#include "game/sounds.h"

extern int lbl_00128F58[11];        /* AudioLegendItem snd1, by world - 1 */
extern int lbl_00128F84[11];        /* snd2 */
extern int lbl_00128FB0[11];        /* snd3 */
extern int lbl_00128FDC[11];        /* snd4 */
extern int lbl_00129008[14];        /* AudioTransport snd, by world */

void AudioLegendItem(int id, float *pos)
{
    int wld = lbl_00BD4C00 - 1;

    switch (id) {
    case 0:
        AudioSFX(0x64, pos, 224, 10);
        break;
    case 1:
        AudioSFX(lbl_00128F58[wld], pos, 224, 10);
        break;
    case 2:
        AudioSFX(lbl_00128F84[wld], pos, 224, 10);
        break;
    case 3:
        AudioSoundKill(lbl_00128F84[wld]);
        AudioSFX(lbl_00128FB0[wld], pos, 224, 10);
        break;
    case 4:
        AudioSFX(lbl_00128FDC[wld], pos, 224, 10);
        break;
    }
}

void AudioTransport(float *pos)
{
    int snd = lbl_00129008[lbl_00BD4C00];

    if (snd >= 0)
        AudioSFX3(snd, pos, 127, 68);
}
