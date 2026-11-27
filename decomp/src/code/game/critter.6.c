/* code\game\critter.c, 0x34480-0x34540 (CritterProcessSafeRocks). The
 * functions around it (GetVectorNormalXZ to CritterUpdateHealthMeter,
 * CritGetTgtPrintInfo to CritterUpdateChild) take register arguments; they
 * are C in critter_ai_whole.c and critter_37_whole.c. */
#include "game/critter.h"

extern int SafeRockSetup(int *itemidx, int max, int hide);
extern void SafeRockActivate(int idx);
extern int RandInt(int n);
extern float SPF;
extern int lbl_00BEAB00[16];    /* the safe rocks' item indices */
extern int lbl_00BEAB44;
extern float lbl_00BEAB80[16];  /* safe rock timers */
extern int lbl_00BEABC0;        /* safe rock count */
extern int lbl_00BEAD3C;

void CritterProcessSafeRocks(void)
{
    int i;

    if (lbl_00BEABC0 == 0) {
        lbl_00BEABC0 = SafeRockSetup(lbl_00BEAB00, 16, lbl_00BEAB44);
        for (i = 0; i < lbl_00BEABC0; i++)
            lbl_00BEAB80[i] = 0.0f;
        if (lbl_00BEABC0 <= 0)
            lbl_00BEABC0 = -1;
        else
            lbl_00BEAD3C = RandInt(lbl_00BEABC0);
    } else if (lbl_00BEABC0 > 0) {
        for (i = 0; i < lbl_00BEABC0; i++) {
            if (lbl_00BEAB80[i] > 0.0) {
                lbl_00BEAB80[i] -= SPF;
                if (lbl_00BEAB80[i] <= 0.0)
                    SafeRockActivate(lbl_00BEAB00[i]);
            }
        }
    }
}

/* _CritterGetTargetSub (0x348E0) is critter.6b.c. */
