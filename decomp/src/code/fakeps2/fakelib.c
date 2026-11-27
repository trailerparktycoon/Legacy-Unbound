/* code\fakeps2\fakelib.c, the whole file as far as the image has it. The
 * original inlines the small libvu0 calls (CopyVector, CopyMatrix,
 * ScaleVector, UnitMatrix, AddVector, InnerProduct) into the later ones.
 * The stubs /OPT:ICF folded into sceGsSyncV and sceGsSetDefDrawEnv are
 * left out (shared/fakelib.h); sceFsReset, sceDopen and sceVu0ClipScreen
 * are names on padding.
 *
 * The pad calls are mapped onto shell3d's gcontrolpads.cpp
 * (pad = port * 4 + slot). sceMtapPortClose is the same code as
 * sceMtapPortOpen, so ICF folded it; the next function is
 * sceMtapGetConnection. libvu0 is done on the x87; FTOI4, ITOF*, Inter*,
 * Rot*, TransMatrix and ViewScreenMatrix are not in the image. The file
 * calls go to the CRT's stdio and loop on EmergencyMessageBox on error. */
#include <stdio.h> /* the OptMath prototypes after the pad calls: declared
                      before them, scePadRead's registers come out swapped */

void EmergencyMessageBox(char *msg);
int G3DGetActivePadCount(void);
unsigned char G3DControlPadButtonPressed(int padID, int buttonID);
float G3DGetControlPadAnalog(int padID, int axisID);
void G3DGetControlPadAnalogStick(float *x, float *y, int padID, int stick);
void G3DSetRumble(int padID, float BuzzIntensity, float RumbleIntensity);
unsigned char G3DIsPadEnabled(int index);

/* .data and .rdata, asm for now */
extern int lbl_0012C1F8[16];  /* button bit for each button id */
extern int lbl_0012C238[12];  /* pressure-sensitive button ids */
extern char lbl_0012C2A0[];   /* the disc error message */
extern char lbl_0012C2EC[];   /* "rb" */
extern char *lbl_00114DB0[2]; /* sceOpen's modes, "rb" and "wb" */

int sceGsSyncV()
{
    return 1;
}

int sceGsSetDefDrawEnv()
{
    return 0;
}

int sceMtapPortOpen(int port)
{
    return port * 4 < G3DGetActivePadCount();
}

int sceMtapGetConnection(int port, int slot)
{
    return port * 4 + slot < G3DGetActivePadCount();
}

int scePadRead(int port, int slot, unsigned char *rdata)
{
    int pad = port * 4 + slot;
    int buttons = 0;
    float StickX;
    float StickY;
    float f; /* the stick Y terms keep their * -127.0f only via a local */
    int i;

    rdata[0] = 0;
    rdata[1] = 0x74;
    for (i = 0; i < 16; i++) {
        if (G3DControlPadButtonPressed(pad, i))
            buttons |= lbl_0012C1F8[i];
    }
    rdata[2] = ~buttons;
    rdata[3] = ~(buttons >> 8);
    G3DGetControlPadAnalogStick(&StickX, &StickY, pad, 0);
    rdata[4] = G3DGetControlPadAnalog(pad, 2) * 127.0f + 128.0f;
    f = G3DGetControlPadAnalog(pad, 3) * -127.0f;
    rdata[5] = f + 128.0f;
    rdata[6] = StickX * 127.0f + 128.0f;
    f = StickY * -127.0f;
    rdata[7] = f + 128.0f;
    for (i = 8; i < 20; i++)
        rdata[i] = G3DControlPadButtonPressed(pad, lbl_0012C238[i - 8]) ? 0xFF : 0;
    return 32;
}

int scePadInfoMode(int port, int slot, int term, int offs)
{
    return 7;
}

int scePadSetActDirect(int port, int slot, const unsigned char *data)
{
    G3DSetRumble(port * 4 + slot, data[0] != 0, data[1] * (1.0f / 255.0f));
    return 1;
}

int scePadGetState(int port, int slot)
{
    return G3DIsPadEnabled(port * 4 + slot) ? 6 : 0;
}

#include <math.h>
#include <string.h>
#include "fakeps2/vu0.h"
#include "shared/rdata.h"

void OptMathCopyMatrix3By3(float (*mOut)[4], float (*mIn)[4]);
void OptMathTransposeMatrix3By3(float (*mOut)[4], float (*mIn)[4]);
void OptMathOuterProductXYZ(float *vOut, float *vIn1, float *vIn2);
void OptMathNormalizeXYZ(float *vOut, float *vIn);

int sceLseek(int fd, int offset, int whence)
{
    int origin = SEEK_END;

    if (whence == 0)
        origin = SEEK_SET;
    else if (whence == 1)
        origin = whence;
    if (fseek((FILE *)fd, offset, origin) != 0) {
        for (;;)
            EmergencyMessageBox(lbl_0012C2A0);
    }
    return ftell((FILE *)fd);
}

unsigned char sceFileExists(char *name)
{
    FILE *fp = fopen(name, lbl_0012C2EC);

    if (fp == NULL)
        return 0;
    if (fclose(fp) != 0) {
        for (;;)
            EmergencyMessageBox(lbl_0012C2A0);
    }
    return 1;
}

int sceIoctl(int fd, int req, void *p)
{
    *(int *)p = 0;
    return 0;
}

void sceVu0CopyVector(float *vOut, float *vIn)
{
    ((int *)vOut)[0] = ((int *)vIn)[0];
    ((int *)vOut)[1] = ((int *)vIn)[1];
    ((int *)vOut)[2] = ((int *)vIn)[2];
    ((int *)vOut)[3] = ((int *)vIn)[3];
}

void sceVu0CopyVectorXYZ(float *vOut, float *vIn)
{
    vOut[0] = vIn[0];
    vOut[1] = vIn[1];
    vOut[2] = vIn[2];
}

void sceVu0FTOI0Vector(int *vOut, float *vIn)
{
    vOut[0] = (int)vIn[0];
    vOut[1] = (int)vIn[1];
    vOut[2] = (int)vIn[2];
    vOut[3] = (int)vIn[3];
}

void sceVu0ScaleVector(float *vOut, float *vIn, float s)
{
    vOut[0] = s * vIn[0];
    vOut[1] = s * vIn[1];
    vOut[2] = s * vIn[2];
    vOut[3] = s * vIn[3];
}

void sceVu0ScaleVectorXYZ(float *vOut, float *vIn, float s)
{
    vOut[0] = s * vIn[0];
    vOut[1] = s * vIn[1];
    vOut[2] = s * vIn[2];
}

void sceVu0AddVector(float *vOut, float *vIn1, float *vIn2)
{
    vOut[0] = vIn1[0] + vIn2[0];
    vOut[1] = vIn1[1] + vIn2[1];
    vOut[2] = vIn1[2] + vIn2[2];
    vOut[3] = vIn1[3] + vIn2[3];
}

void sceVu0SubVector(float *vOut, float *vIn1, float *vIn2)
{
    vOut[0] = vIn1[0] - vIn2[0];
    vOut[1] = vIn1[1] - vIn2[1];
    vOut[2] = vIn1[2] - vIn2[2];
    vOut[3] = vIn1[3] - vIn2[3];
}

void sceVu0MulVector(float *vOut, float *vIn1, float *vIn2)
{
    vOut[0] = vIn1[0] * vIn2[0];
    vOut[1] = vIn1[1] * vIn2[1];
    vOut[2] = vIn1[2] * vIn2[2];
    vOut[3] = vIn1[3] * vIn2[3];
}

void sceVu0MulVectorXYZ(float *vOut, float *vIn1, float *vIn2)
{
    vOut[0] = vIn1[0] * vIn2[0];
    vOut[1] = vIn1[1] * vIn2[1];
    vOut[2] = vIn1[2] * vIn2[2];
}

void sceVu0DivVector(float *vOut, float *vIn, float q)
{
    float r = _real_3f800000 / q;

    vOut[0] = r * vIn[0];
    vOut[1] = r * vIn[1];
    vOut[2] = r * vIn[2];
    vOut[3] = r * vIn[3];
}

void sceVu0DivVectorXYZ(float *vOut, float *vIn, float q)
{
    float r = _real_3f800000 / q;

    vOut[0] = r * vIn[0];
    vOut[1] = r * vIn[1];
    vOut[2] = r * vIn[2];
}

float sceVu0InnerProduct(float *vIn1, float *vIn2)
{
    return vIn1[0] * vIn2[0] + vIn1[1] * vIn2[1] + vIn1[2] * vIn2[2];
}

void sceVu0OuterProduct(float *vOut, float *vIn1, float *vIn2)
{
    sceVu0FVECTOR v;

    v[0] = vIn1[1] * vIn2[2] - vIn1[2] * vIn2[1];
    v[1] = vIn1[2] * vIn2[0] - vIn1[0] * vIn2[2];
    v[2] = vIn1[0] * vIn2[1] - vIn1[1] * vIn2[0];
    v[3] = 0.0f;
    memcpy(vOut, v, sizeof(v));
}

void sceVu0Normalize(float *vOut, float *vIn)
{
    float l = vIn[0] * vIn[0] + vIn[1] * vIn[1] + vIn[2] * vIn[2];

    if (l >= _real_283424dc) {
        l = _real_3f800000 / (float)sqrt(l);
        vOut[0] = l * vIn[0];
        vOut[1] = l * vIn[1];
        vOut[2] = l * vIn[2];
    } else {
        vOut[0] = vOut[1] = vOut[2] = 0.0f;
    }
    vOut[3] = vIn[3];
}

void sceVu0UnitMatrix(float (*m)[4])
{
    memset(m, 0, sizeof(sceVu0FMATRIX));
    m[0][0] = m[1][1] = m[2][2] = m[3][3] = 1.0f;
}

void sceVu0CopyMatrix(float (*mOut)[4], float (*mIn)[4])
{
    memcpy(mOut, mIn, sizeof(sceVu0FMATRIX));
}

void sceVu0TransposeMatrix(float (*mOut)[4], float (*mIn)[4])
{
    int i, j;
    float t;

    for (i = 0; i < 4; i++) {
        mOut[i][i] = mIn[i][i];
        for (j = i + 1; j < 4; j++) {
            t = mIn[i][j];
            mOut[i][j] = mIn[j][i];
            mOut[j][i] = t;
        }
    }
}

void sceVu0ApplyMatrix(float *vOut, float (*m)[4], float *vIn)
{
    sceVu0FVECTOR v;

#ifdef _MSC_VER
    sceVu0CopyVector(v, vIn);
#else
    /* Only x, y and z are used (w is taken as 1), and callers pass float[3]
     * (get_screen_text_pos' attnpos): the 4-word copy read past it. */
    v[0] = vIn[0];
    v[1] = vIn[1];
    v[2] = vIn[2];
#endif
    vOut[0] = v[0] * m[0][0] + v[1] * m[1][0] + v[2] * m[2][0] + m[3][0];
    vOut[1] = v[0] * m[0][1] + v[1] * m[1][1] + v[2] * m[2][1] + m[3][1];
    vOut[2] = v[0] * m[0][2] + v[1] * m[1][2] + v[2] * m[2][2] + m[3][2];
    vOut[3] = v[0] * m[0][3] + v[1] * m[1][3] + v[2] * m[2][3] + m[3][3];
}

void sceVu0MulMatrix(float (*m0)[4], float (*m1)[4], float (*m2)[4])
{
    sceVu0FMATRIX t;
    int i, j;

    sceVu0CopyMatrix(t, m2);
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++)
            m0[i][j] = m1[0][j] * t[i][0] + m1[1][j] * t[i][1] + m1[2][j] * t[i][2] + m1[3][j] * t[i][3];
}

void sceVu0InversMatrix(float (*mOut)[4], float (*mIn)[4])
{
    sceVu0FMATRIX t;
    float x, y, z;

    OptMathCopyMatrix3By3(t, mIn);
    OptMathTransposeMatrix3By3(mOut, mIn);
    mOut[0][3] = mOut[1][3] = mOut[2][3] = 0.0f;
    mOut[3][3] = 1.0f;
    x = -sceVu0InnerProduct(t[0], t[3]);
    y = -sceVu0InnerProduct(t[1], t[3]);
    z = -sceVu0InnerProduct(t[2], t[3]);
    mOut[3][0] = x;
    mOut[3][1] = y;
    mOut[3][2] = z;
}

void sceVu0CameraMatrix(float (*m)[4], float *p, float *zd, float *yd)
{
    sceVu0FVECTOR xd;
    sceVu0FMATRIX m0;

    sceVu0UnitMatrix(m0);
    OptMathOuterProductXYZ(xd, yd, zd);
    OptMathNormalizeXYZ(m0[0], xd);
    OptMathNormalizeXYZ(m0[2], zd);
    OptMathOuterProductXYZ(m0[1], m0[2], m0[0]);
    sceVu0AddVector(m0[3], m0[3], p);
    sceVu0InversMatrix(m, m0);
}

void sceVu0NormalLightMatrix(float (*m)[4], float *l0, float *l1, float *l2)
{
    sceVu0FVECTOR v;
    sceVu0FMATRIX t;

    sceVu0ScaleVector(v, l0, -1.0f);
    sceVu0Normalize(t[0], v);
    sceVu0ScaleVector(v, l1, -1.0f);
    sceVu0Normalize(t[1], v);
    sceVu0ScaleVector(v, l2, -1.0f);
    sceVu0Normalize(t[2], v);
    t[3][0] = t[3][1] = t[3][2] = 0.0f;
    t[3][3] = 1.0f;
    sceVu0TransposeMatrix(m, t);
}

void sceVu0LightColorMatrix(float (*m)[4], float *c0, float *c1, float *c2, float *a)
{
    memcpy(m[0], c0, sizeof(sceVu0FVECTOR));
    memcpy(m[1], c1, sizeof(sceVu0FVECTOR));
    memcpy(m[2], c2, sizeof(sceVu0FVECTOR));
    memcpy(m[3], a, sizeof(sceVu0FVECTOR));
}

void sceVu0ClampVector(float *vOut, float *vIn, float min, float max)
{
    memcpy(vOut, vIn, sizeof(sceVu0FVECTOR));
    if (vOut[0] < min)
        vOut[0] = min;
    if (vOut[1] < min)
        vOut[1] = min;
    if (vOut[2] < min)
        vOut[2] = min;
    if (vOut[0] > max)
        vOut[0] = max;
    if (vOut[1] > max)
        vOut[1] = max;
    if (vOut[2] > max)
        vOut[2] = max;
}

/* variadic as in the PS2 library (a mode may follow), which also keeps
 * sceFileSize from inlining it */
int sceOpen(const char *name, int flags, ...)
{
    int i = 1;
    FILE *fp;

    if (flags & i)
        i = 0;
    fp = fopen(name, lbl_00114DB0[i]);
    if (fp == NULL) {
        for (;;)
            EmergencyMessageBox(lbl_0012C2A0);
    }
    return (int)fp;
}

int sceClose(int fd)
{
    if (fclose((FILE *)fd) == 0)
        return 0;
for (;;)
            EmergencyMessageBox(lbl_0012C2A0);
}

int sceRead(int fd, void *buf, int nbyte)
{
    int n = fread(buf, 1, nbyte, (FILE *)fd);

    if (nbyte != n && !feof((FILE *)fd)) {
        for (;;)
            EmergencyMessageBox(lbl_0012C2A0);
    }
    return n;
}

int sceFileSize(char *name)
{
    int fd = sceOpen(name, 1);
    int size;

    if (fd < 0)
        return 0;
    if (fseek((FILE *)fd, 0, SEEK_END) != 0) {
        for (;;)
            EmergencyMessageBox(lbl_0012C2A0);
    }
    size = ftell((FILE *)fd);
    if (fclose((FILE *)fd) == 0)
        return size;
    for (;;)
        EmergencyMessageBox(lbl_0012C2A0);
}
