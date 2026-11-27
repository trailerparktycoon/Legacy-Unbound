/* code\fakeps2: the libvu0 calls the PS2 code makes, done on the CPU. */
#ifndef FAKEPS2_VU0_H
#define FAKEPS2_VU0_H

typedef float sceVu0FVECTOR[4];
typedef float sceVu0FMATRIX[4][4];

void sceVu0ApplyMatrix(float *vOut, float (*m)[4], float *vIn);
float sceVu0InnerProduct(float *vIn1, float *vIn2);
void OptMathApplyMatrix3By4(float *vOut, float (*m)[4], float *vIn);

#endif
