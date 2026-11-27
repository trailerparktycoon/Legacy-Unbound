/* code\game\lights.c and the MB light calls it makes. */
#ifndef GAME_LIGHTS_H
#define GAME_LIGHTS_H

/* lights.c globals (communal, so they stay in the asm .bss for now). */
extern float GlobalInten;
extern float DLodBias;
extern float LodBias;
extern float Ambient;
extern float CurLodBias;

/* lights.c file statics, named so a unit can reach them until the data
 * units exist. */
extern float AmbientSpecialValue;
extern float AmbientSpecialTime;
extern float AmbientSpecialCurValue;

void SetAmbientSpecial(float dtime, float value);
void DoLighting(int init);
void InitLighting(int inworld);

void MBInitLights(void);
void MBAddLight(float *dir, float inten, float *color);
void MBSetAmbient(float inten, float *color);
void MBPosLightDeleteAll(void);
void MBLightmapMod(float scale, float ambient_add);
void MBNoShadeMod(float scale, float ambient_add);

/* clock.c: the game clock in seconds. */
extern float Time;

#endif
