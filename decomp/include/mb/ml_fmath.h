/* Declarations shared by the code\mb\ml_fmath.c units (lane mb-ml). */
#ifndef MB_ML_FMATH_H
#define MB_ML_FMATH_H

#include "mb/ml_lane.h"

double sin(double);
double cos(double);
double atan2(double, double);
double sqrt(double);
double fabs(double);
#pragma intrinsic(sin, cos, atan2, sqrt, fabs)

#define PI 3.141592654
#define TWOPI 6.283185308
#define HALFPI 1.570796327

int rand(void);
void srand(unsigned int seed);
float ffsin(float x);
float ffcos(float x);
void sceVu0CopyMatrix(float (*dst)[4], float (*src)[4]);
void sceVu0MulMatrix(float (*m0)[4], float (*m1)[4], float (*m2)[4]);
void OptMathCopyMatrix3By4(float (*dst)[4], float (*src)[4]);
void OptMathTransposeMatrix3By3(float (*dst)[4], float (*src)[4]);

extern float unitmat[4][4];
/* PDB globals sint, cost and latest_seed; .bss here is reordered against\n * the PDB, so they keep their asm labels (Random and RandInt store rand()'s\n * result at 0xB891AC, YawMat3 its sine and cosine at 0xB891B0/B4). */
extern unsigned int lbl_00B891AC;
extern float lbl_00B891B0;
extern float lbl_00B891B4;
#define latest_seed lbl_00B891AC
#define sint lbl_00B891B0
#define cost lbl_00B891B4

void CreateYPRMatrix(float (*mat)[4], const float *pyr);
float SlowNormalVector(float *v);
float fqdist(float x, float y);
float FixAngle(float a);


#endif
