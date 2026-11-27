/* Uninitialised data of code/game/recorder.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

float VertOffsetbak = 0;
float SuperWposbak[0x3] = {0};
int SupervisorModebak = 0;
unsigned int cam_bak[0x63] = {0}; /* struct CAMERA */
unsigned int posbak[0x15] = {0}; /* float[0x3][0x7] */
float HorzOffsetbak = 0;
float pitchbak = 0;
int posbak_idx = 0;
float lenbak[0x7] = {0};
int cam1 = 0;
float yawbak = 0;
int cam2 = 0;
int camc = 0;
struct _iobuf *fp = 0; /* PDB type (FILE *) */
