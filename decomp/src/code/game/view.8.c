/* code\game\view.c, AudSetMasterVol (0x8B6C0-0x8B6E7): sets the audio
 * viewer's master volume. A PDB static taking its argument in eax, global
 * here as the asm AudioMenu calls it. */

#include "shared/gdl_static.h"

void AudioEndGame(void);

extern int AudViewMasterVol;
extern int lbl_00BEDA94; /* AudioLoading */
extern int audQueMod;

/* Applies a new master volume unless a bank is loading. */
GDL_STATIC void AudSetMasterVol(int vol)
{
    if (vol != AudViewMasterVol && !lbl_00BEDA94) {
        AudViewMasterVol = vol;
        AudioEndGame(); /* the volume call, empty in the retail build */
        audQueMod = 0;
    }
}

/* Stands in for the asm caller: cl only passes the register arguments to
 * statics it sees called. objfix drops this copy, as AudioMenu lies
 * outside the unit. inline_depth keeps it from swallowing the static.
 * 64-bit builds declare the real one (the port's stub until it is C). */
#ifdef _MSC_VER
#pragma inline_depth(0)
void AudioMenu(int vol)
{
    AudSetMasterVol(vol);
}
#else
int AudioMenu(void);
#endif
