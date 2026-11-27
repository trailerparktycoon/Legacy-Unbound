/* The three functions the decomp's shared/fakelib.h folds the PS2 SDK
 * calls onto (code\fakeps2\fakelib.c's stubs, which the retail link merged
 * with /OPT:ICF). The game calls each folded name through a cast to one of
 * these, so the Switch needs them with the bodies the header gives, sized
 * from the PDB: 6 bytes is return 1, 3 is return 0, 1 is an empty ret.
 *
 * They have no C in the decomp, so switch_stubs.py stubbed them, and a
 * stub returns 0 under GDL_STUBS=continue. init_psx2 loops until
 * sceSifRebootIop and sceSifSyncIop (both sceGsSyncV) return non-zero, so
 * the first Switch run hung there with a black screen. Defined here, they
 * count as defined for switch_stubs.py and get no stub.
 *
 * Prototypes as fakelib.h declares them (unprototyped int, so the casts
 * at the call sites pass any arguments, which these ignore). */

/* return 1; at 0x0008F030: sceGsSyncV and 16 folded names
 * (sceSifRebootIop, sceSifSyncIop, sceCdSync, scePadInit, ...). */
int sceGsSyncV()
{
    return 1;
}

/* return 0; at 0x0008F040: sceGsSetDefDrawEnv and 348 folded names. */
int sceGsSetDefDrawEnv()
{
    return 0;
}

/* empty at 0x00084B50: AudioEndGame and 150 folded names
 * (sceGsResetGraph, sceDmaSend, FlushCache, ...). */
void AudioEndGame(void)
{
}
