/* code\game\sfx.c, thirteenth part: 0x7C020-0x7C050 (_StartLevelUpFX).
 * _StartShieldFX before it is parked (the scale local takes the dead type
 * argument slot, as in _StartMagicFX). */
extern unsigned int LevelUpEffects[];

int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);

int StartLevelUpFX(float *pos, int idx)
{
    return StartFXSub(LevelUpEffects[idx], pos, 0, 0, 0x880800);
}
