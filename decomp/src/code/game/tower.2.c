/* code\game\tower.c, SumnerHintsActivate (0x85850-0x858C0). Non-matching:
 * the original loads Time after the `SumnerHintTime == 0.0` fcomp, ours
 * before the load of SumnerHintTime; every other instruction is the same. */
extern int SumnerAnimNow;
extern float SumnerHintTime;
extern float Time;
extern int lbl_00BAC468;                /* Sumner's animation */

void HintMenu(int pidx);

/* The first call starts Sumner's hint animation; once it has played, the
 * hint menu opens. */
int SumnerHintsActivate(int pidx)
{
    float t = Time;

    if (SumnerHintTime == 0.0) {
        SumnerHintTime = t + 2.0;
        lbl_00BAC468 = 3;
        SumnerAnimNow = 1;
        return 0;
    }
    if (t < SumnerHintTime)
        return 0;
    HintMenu(pidx);
    SumnerHintTime = 0;
    return 1;
}
