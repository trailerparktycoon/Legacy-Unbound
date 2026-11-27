// code\g3dmain.cpp, g3dlight::Initialize to gcontrolpadmanager::
// ReadControlPadStates. g3dmain.cpp includes the renderer and pad headers,
// whose inline members the original emitted here: what the retail link
// kept of them is this run, then the pad manager's constructor and
// destructor (parked), InitializeDisplay and gcontrolpadmanager::Initialize
// (g3dmain.2.cpp), and main.
#include "shell3d/g3d.h"
#include "shell3d/gcontrolpads.h"

extern "C" void *memcpy(void *, const void *, unsigned int);
extern "C" int printf(const char *fmt, ...);
extern "C" double fabs(double);
#pragma intrinsic(memcpy, fabs)

// math.h's inline fabsf
static inline float fabsf(float x)
{
    return (float)fabs(x);
}

extern "C" char lbl_001164B0[]; // ReadControlPadStates' button print

void g3dlight::Initialize(const g3dlighttype &type, const vec4_s &diffuse, const vec4_s &specular,
                          const vec4_s &ambient, const vec4_s &position, const vec4_s &direction,
                          const float &range, const float &falloff, const float &constatten,
                          const float &linatten, const float &quadatten, const float &innerangle,
                          const float &outerangle)
{
    mType = type;
    mDiffuse = diffuse;
    mSpecular = specular;
    mAmbient = ambient;
    mPosition = position;
    mDirection = direction;
    mRange = range;
    mFalloff = falloff;
    mConstantAtten = constatten;
    mLinearAtten = linatten;
    mQuadraticAtten = quadatten;
    mSpotInnerAngle = innerangle;
    mSpotOuterAngle = outerangle;
}

// cl's `vector constructor iterator' (??_H), which the original emitted
// here for main's g3dlight array and the XAPI's USB code links to. It
// can't be spelled in C++, so it is written out: the constructor is a
// thiscall, which a fastcall pointer passes the same way (in ecx).
extern "C" void __stdcall g3dmain_vector_ctor_iterator(void *p, unsigned int size, int count,
                                                       void(__fastcall *ctor)(void *))
{
    while (--count >= 0) {
        ctor(p);
        p = (char *)p + size;
    }
}

void g3ddx8hal::SetLightState(int lightIndex, bool onoff, const g3dlight_t &light)
{
    D3DLIGHT8 dxlight;

    if (onoff) {
        switch (light.mType) {
        case G3D_LIGHTPOINT:
            dxlight.Type = 1;
            break;
        case G3D_LIGHTSPOT:
            dxlight.Type = 2;
            break;
        case G3D_LIGHTDIRECTIONAL:
            dxlight.Type = 3;
            break;
        }
        dxlight.Ambient = *(const D3DCOLORVALUE *)&light.mAmbient;
        dxlight.Diffuse = *(const D3DCOLORVALUE *)&light.mDiffuse;
        dxlight.Specular = *(const D3DCOLORVALUE *)&light.mSpecular;
        dxlight.Position = *(const D3DVECTOR *)&light.mPosition;
        dxlight.Direction = *(const D3DVECTOR *)&light.mDirection;
        dxlight.Range = light.mRange;
        dxlight.Falloff = light.mFalloff;
        dxlight.Attenuation0 = light.mConstantAtten;
        dxlight.Attenuation1 = light.mLinearAtten;
        dxlight.Attenuation2 = light.mQuadraticAtten;
        dxlight.Theta = light.mSpotInnerAngle;
        dxlight.Phi = light.mSpotOuterAngle;
        D3DDevice_SetLight(lightIndex, &dxlight);
    }
    D3DDevice_LightEnable(lightIndex, onoff ? 1 : 0);
}

void g3ddx8hal::InitializeVertexBuffers()
{
    int i;

    m_iFrameToggle = 0;
    m_iCurrentTopVertexOffset = 0;
    m_iCurrentBaseVertexOffset = 0;
    for (i = 0; i < 1; i++) {
        if (D3DDevice_CreateVertexBuffer(0x1FFB80, 8, 0x242, 1, &m_pVertexBuffers[i]) < 0)
            exit(-1);
    }
    D3DVertexBuffer *vb = m_pVertexBuffers[m_iFrameToggle];
    m_iCurrentVertexType = 1;
    m_iCurrentVertStride = 0x20;
    m_iCurrentHWVertexType = 0x242;
    m_iVertXYZOffset = 0;
    m_iVertRGBAOffset = 0xC;
    m_iVertUV0Offset = 0x10;
    m_iVertUV1Offset = 0x18;
    m_pCurrentVertexBuffer = vb;
    D3DDevice_SetStreamSource(0, vb, 0x20);
    D3DDevice_SetVertexShader(0x242);
}

void g3ddx8hal::DisableRenderState(const g3drenderstate &state)
{
    switch (state) {
    case G3D_ALPHABLENDING:
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
        break;
    case G3D_ALPHATEST:
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
        break;
    case G3D_ZBUFFERWRITES:
        D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
        D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x200); // D3DCMP_NEVER
        break;
    case G3D_ZBUFFERING:
        D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
        break;
    case G3D_FACECULLING:
        D3DDevice_SetRenderState(D3DRS_CULLMODE, 0); // D3DCULL_NONE
        break;
    case G3D_LIGHTING:
        D3DDevice_SetRenderState(D3DRS_LIGHTING, 0);
        break;
    }
}

void g3ddx8hal::EnableRenderState(const g3drenderstate &state)
{
    switch (state) {
    case G3D_ALPHABLENDING:
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
        break;
    case G3D_ALPHATEST:
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
        break;
    case G3D_ZBUFFERING:
        D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
        break;
    case G3D_ZBUFFERWRITES:
        D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
        D3DDevice_SetRenderState(D3DRS_ZFUNC, 0x203); // D3DCMP_LESSEQUAL
        break;
    case G3D_FACECULLING:
        D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x900); // D3DCULL_CW
        break;
    case G3D_LIGHTING:
        D3DDevice_SetRenderState(D3DRS_LIGHTING, 1);
        break;
    }
}

int g3d::AddLight(const g3dlight_t &light)
{
    int i = mFreeLightList;

    if (i >= 0) {
        mLightCache[i].mLightDesc = light;
        g_3dhal.SetLightState(i, true, light);
        mFreeLightList = mLightCache[i].mNext;
        mLightCache[i].mNext = mUsedLightList;
        mUsedLightList = i;
    }
    return i;
}

void g3d::EnableRenderState(const g3drenderstate &stateflag)
{
    if (!(mCurrentRenderStateFlags & (1 << stateflag))) {
        mCurrentRenderStateFlags |= 1 << stateflag;
        g_3dhal.EnableRenderState(stateflag);
    }
}

void g3d::DisableRenderState(const g3drenderstate &stateflag)
{
    unsigned int flag = mCurrentRenderStateFlags & (1 << stateflag);

    if (flag) {
        mCurrentRenderStateFlags &= ~flag;
        g_3dhal.DisableRenderState(stateflag);
    }
}

// An empty constructor (`mov eax, ecx`): the retail link folded every
// identical one (g3dlight's, the vectors' and matrices', the pads') into
// this copy, which the pad manager's constructor passes to ??_L.
gcontrolpad::gcontrolpad()
{
}

#ifndef _MSC_VER
// Other compilers fold nothing by name, so g3dlight's constructor and its
// empty destructor (folded into AudioEndGame's bare ret at 0x84B50) get
// their own bodies here; main's light array calls both.
g3dlight::g3dlight()
{
}

g3dlight::~g3dlight()
{
}

// gcontrolpad's destructor is inline and empty in the original
// (gcontrolpads.h line 29; shell3D.pdb emits it in g3dmain.obj, len 1), and
// the retail link folded it into the same ret at 0x84B50. The pad
// manager's constructor and destructor (g3dmain.3.cpp) pass it to the
// array iterators, so other compilers need a body.
gcontrolpad::~gcontrolpad()
{
}
#endif

// A stick axis in -1..1 with a 0.24 dead zone.
static __forceinline float ThumbAxis(short thumb)
{
    float f = (thumb + 0.5f) * 3.05180438e-05f;
    float sign = f >= 0.0f ? 1.0f : -1.0f;
    float mag = (fabsf(f) - 0.24f) * 1.31578946f;
    if (0.0f > mag)
        mag = 0.0f;
    return mag * sign;
}

void gcontrolpadmanager::ReadControlPadStates()
{
    gdl_ulong32 dwInsertions, dwRemovals; // XGetDeviceChanges writes 4 bytes
    unsigned long i, b;

    XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &dwInsertions, &dwRemovals);
    for (i = 0; i < 4; i++) {
        mGamePads[i].bRemoved = (dwRemovals & (1 << i)) ? 1 : 0;
        if (mGamePads[i].bRemoved) {
            XInputClose(mGamePads[i].hDevice);
            mGamePads[i].hDevice = 0;
            mGamePads[i].Feedback.Rumble.wLeftMotorSpeed = 0;
            mGamePads[i].Feedback.Rumble.wRightMotorSpeed = 0;
        }
        mGamePads[i].bInserted = (dwInsertions & (1 << i)) ? 1 : 0;
        if (mGamePads[i].bInserted) {
            mGamePads[i].hDevice = XInputOpen(XDEVICE_TYPE_GAMEPAD, i, 0, 0);
            mNumActiveControlPads++;
            XInputGetCapabilities(mGamePads[i].hDevice, mGamePads[i].caps);
        }
        if (mGamePads[i].hDevice) {
            XINPUT_STATE xiState;
            unsigned short wButtons;

            XInputGetState(mGamePads[i].hDevice, &xiState);
#ifdef _MSC_VER
            memcpy(&mGamePads[i], &xiState.Gamepad, sizeof(XINPUT_STATE));
#else
            /* The original copies sizeof(XINPUT_STATE), 0x16 bytes, from
             * Gamepad at offset 4: 4 bytes past xiState, into the padding
             * and the low half of fX1, which is set just below. Copy only
             * the Gamepad. */
            memcpy(&mGamePads[i], &xiState.Gamepad, sizeof(XINPUT_GAMEPAD));
#endif
            mGamePads[i].fX1 = ThumbAxis(mGamePads[i].sThumbLX);
            mGamePads[i].fY1 = ThumbAxis(mGamePads[i].sThumbLY);
            mGamePads[i].fX2 = ThumbAxis(mGamePads[i].sThumbRX);
            mGamePads[i].fY2 = ThumbAxis(mGamePads[i].sThumbRY);
            wButtons = mGamePads[i].wButtons;
            mGamePads[i].wPressedButtons = (mGamePads[i].wLastButtons ^ wButtons) & wButtons;
            mGamePads[i].wLastButtons = wButtons;
            for (b = 0; b < 8; b++) {
                int bPressed = mGamePads[i].bAnalogButtons[b] >= 0x20;
                if (bPressed)
                    mGamePads[i].bPressedAnalogButtons[b] = !mGamePads[i].bLastAnalogButtons[b];
                else
                    mGamePads[i].bPressedAnalogButtons[b] = 0;
                mGamePads[i].bLastAnalogButtons[b] = bPressed;
            }
            if (mGamePads[i].wLastButtons != mGamePads[i].wPressedButtons)
                printf(lbl_001164B0, mGamePads[i].wPressedButtons);
        }
    }
}
