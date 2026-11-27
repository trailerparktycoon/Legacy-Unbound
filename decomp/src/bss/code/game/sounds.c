/* Uninitialised data of code/game/sounds.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int monhurt2[0x8] = {0};
int monbite[0x8] = {0};
float ricochet_time = 0;
int snd_pcolor2s[0x4] = {0};
unsigned int snd_pname2s[0x40] = {0}; /* int[0x10][0x4] */
int snd_pcolor1s[0x4] = {0};
int monkill2[0x8] = {0};
unsigned int snd_pname2[0x40] = {0}; /* int[0x10][0x4] */
int monhurt1[0x8] = {0};
int monkill2L3[0x8] = {0};
unsigned int elev_sound[0xc] = {0}; /* int[0x2][0x6] */
int monkill1L3[0x8] = {0};
int monkill1[0x8] = {0};
int snd_pcolor1[0x4] = {0};
int monbiteL3[0x8] = {0};
int monhurt1L3D1[0x8] = {0};
int monhurt2L3D0[0x8] = {0};
int enemy_idx[0x2D] = {0};
unsigned int snd_pname1[0x40] = {0}; /* int[0x10][0x4] */
unsigned int snd_pname1s[0x40] = {0}; /* int[0x10][0x4] */
int monhurt1L3D0[0x8] = {0};
int monhurt2L3D1[0x8] = {0};
int snd_pcolor2[0x4] = {0};
char tbuf[0x40] = {0};
int audio_select_state = 0;
unsigned int BGMusicCurVol = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int BGMusicLowerTime = 0; /* a global; type not in the PDB, size from the next symbol */
int movie_stream = 0;
int idx_00137B68 = 0;
int missed_idx_00137B6C = 0;
int missed_idx_00137B70 = 0;
