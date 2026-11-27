/* Uninitialised data of code/mb/pb_objregs.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "mb/pb_modules.h"
#include "mb/pb_objregs.h"

unsigned __int64 sAlpha[0x1] = {0}; /* union DBLWORD */
float sChromeT[0x4] = {0};
unsigned int BlitId = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int BlitTex = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int LastId[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned __int64 sObjTex1[0x1] = {0}; /* union DBLWORD */
unsigned int BlitModel = 0; /* a global; type not in the PDB, size from the next symbol */
sGFXEnvironment_t sNextEnv = {0}; /* a global; type from mb/pb_objregs.h (pb_objregs_whole.cpp's), size from the next symbol */
unsigned int sLightMapAlpha = 0;
sGFXEnvironment_t sEnv = {0}; /* a global; type from mb/pb_objregs.h (pb_objregs_whole.cpp's), size from the next symbol */
float sZMod = 0;
unsigned __int64 rdb[PB_RDB_QWORDS] = {0}; /* struct OBJECTINFOw */
float sTest = 0;
float sChromeS[0x4] = {0};
float sColor[0x4] = {0};
sGFXEnvironment_t sNextLMEnv = {0}; /* a global; type from mb/pb_objregs.h (pb_objregs_whole.cpp's), size from the next symbol */
sGFXEnvironment_t sLMEnv = {0}; /* a global; type from mb/pb_objregs.h (pb_objregs_whole.cpp's), size from the next symbol */
unsigned int LastTex = 0; /* a global; type not in the PDB, size from the next symbol */
float sZMod1 = 0;
unsigned int LastModel = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned __int64 sObjTex0[0x1] = {0}; /* union DBLWORD */
unsigned int sLightMapTest = 0;
unsigned int sPrim = 0;
unsigned __int64 sLightMapTex0[0x1] = {0}; /* union DBLWORD */
sVertInfo sVertBuffer[0xc8] = {0}; /* PDB type (mb/pb_objregs.h) */
unsigned int ValidObj = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_0015090C = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00150910 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00150914 = 0; /* a global; type not in the PDB, size from the next symbol */
int ac_prmodecont = 0;
int spidxobj = 0;
char sLightMapOn = 0;
char sDoChrome = 0;
struct PBPOSLIGHTVU *sPointLights = 0; /* PDB type */
int sNumPointLights = 0;
float sAmbientAdd = 0;
int sCtrl = 0;
unsigned int pb_show_light_lines = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int pb_show_norm_lines = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned short LowChunk = 0;
unsigned short LowVert = 0;
float k2PI_00150944 = 0;
PBPOSLIGHTVU lbl_00150948[PB_NPOSLIGHTS] = {0}; /* PDB struct PBPOSLIGHTVU[0xC] (mb/pb_modules.h) */
int lbl_00150AC8 = 0;
unsigned int ColorMat_00150AD0[0x10] = {0}; /* float[0x4][0x4] */
unsigned int LightDir_00150B10[0x10] = {0}; /* float[0x4][0x4] */
unsigned int Local2Cam_00150B50[0x10] = {0}; /* float[0x4][0x4] */
