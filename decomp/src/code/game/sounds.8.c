/* code\game\sounds.c, eighth unit: AudioRotator to AudioElevator
 * (0x847B0-0x84950); see sounds_3.c. */
#include "game/sounds.h"

extern int lbl_00BD4C18;
extern int lbl_00BD4CF0;            /* start of stage */
extern int snd1_00128AB8[14];       /* AudioRotator static local snd1 */
extern int snd2_00128AF0[14];       /* AudioRotator static local snd2 */
extern int elev_sound[6][2];

void AudioRotator(int n, float *pos)
{
    int s2 = snd2_00128AF0[lbl_00BD4C00];
    int s1 = snd1_00128AB8[lbl_00BD4C00];
    int t;

    int loop = 1;

    if (!lbl_00BD4CF0 && !lbl_00BD4C18 && n)
        loop = 0;
    if (loop) {
        if (!AudioSoundExists(s1))
            AudioLOOP(s1, pos, 224, 0x72);
        t = AudioPriExists(0x72);
        if (t)
            AudioTrackPan(t, AudioAng(pos));
    } else {
        AudioSoundKill(s1);
        if (n >= 2)
            AudioSFX(s2, pos, 224, 0);
    }
}

int AudioElevator(int n, float *pos, int id)
{
    int ret = 0;
    int s0, s1, t;
    int loop;

    if (n < 0) {
        t = AudioPriExists(0x73);
        if (t)
            AudioTrackKill(t);
        return 0;
    }
    if (id < 0 || (unsigned)id >= 6)
        return ret;
    s0 = elev_sound[id][0];
    s1 = elev_sound[id][1];
    if (s0 < 0 || s1 < 0)
        return ret;
    loop = 1;
    if (!lbl_00BD4CF0 && !lbl_00BD4C18 && n)
        loop = 0;
    if (loop) {
        if (AudioSoundExists(s0)) {
            ret = 1;
        } else {
            AudioLOOP(s0, pos, 224, 0x73);
            ret = 2;
        }
        t = AudioPriExists(0x73);
        if (t)
            AudioTrackPan(t, AudioAng(pos));
    } else if (AudioSoundExists(s0)) {
        AudioSoundKill(s0);
        if (n >= 2)
            AudioSFX(s1, pos, 224, 0x44);
    }
    return ret;
}
