// shell3d\gcontrolpads.cpp, the whole file (G3DIsPadEnabled to G3DSetRumble): the Xbox pad
// manager and the C entry points fakelib.c's scePad* calls use.
// The manager object and SetRumble's static locals are asm .bss.
#include "shell3d/gcontrolpads.h"

extern "C" float lbl_00159658;            // SetRumble's OldBuzzIntensity
extern "C" float lbl_00159654;            // SetRumble's OldRumbleIntensity

extern "C" bool G3DIsPadEnabled(int padID)
{
    return lbl_00132D18.mGamePads[padID].hDevice != 0;
}

float gcontrolpadmanager::GetAnalogInput(int padIndex, int axisID)
{
    switch (axisID) {
    case 0:
        return mGamePads[padIndex].fX1;
    case 1:
        return mGamePads[padIndex].fY1;
    case 2:
        return mGamePads[padIndex].fX2;
    case 3:
        return mGamePads[padIndex].fY2;
    }
    return 0.0f;
}

void gcontrolpadmanager::SetRumble(int padIndex, float BuzzIntensity, float RumbleIntensity)
{
    if (mGamePads[padIndex].Feedback.dwStatus == 0x3E5)
        return;
    if (lbl_00159658 != BuzzIntensity || lbl_00159654 != RumbleIntensity) {
        mGamePads[padIndex].Feedback.Rumble.wRightMotorSpeed = (unsigned short)(BuzzIntensity * 65535.0f);
        mGamePads[padIndex].Feedback.Rumble.wLeftMotorSpeed = (unsigned short)(RumbleIntensity * 65535.0f);
        lbl_00159658 = BuzzIntensity;
        lbl_00159654 = RumbleIntensity;
        if (mGamePads[padIndex].hDevice)
            XInputSetState(mGamePads[padIndex].hDevice, &mGamePads[padIndex].Feedback);
    }
}

extern "C" int G3DGetActivePadCount()
{
    return lbl_00132D18.mNumActiveControlPads;
}

extern "C" void G3DReadControlPadStates()
{
    lbl_00132D18.ReadControlPadStates();
}

extern "C" char G3DControlPadButtonPressed(int padID, int buttonID)
{
    if (buttonID > 7)
        return (lbl_00132D18.mGamePads[padID].wButtons & (1 << (buttonID - 8))) != 0;
    return lbl_00132D18.mGamePads[padID].bAnalogButtons[buttonID] >= 0x20;
}

extern "C" float G3DGetControlPadAnalog(int padID, int axisID)
{
    return lbl_00132D18.GetAnalogInput(padID, axisID);
}

extern "C" void G3DGetControlPadAnalogStick(float *x, float *y, int padID, int stickID)
{
    switch (stickID) {
    case 0:
        *x = lbl_00132D18.mGamePads[padID].fX1;
        *y = lbl_00132D18.mGamePads[padID].fY1;
        break;
    case 1:
        *x = lbl_00132D18.mGamePads[padID].fX2;
        *y = lbl_00132D18.mGamePads[padID].fY2;
        break;
    }
}

extern "C" void G3DSetRumble(int padID, float BuzzIntensity, float RumbleIntensity)
{
    lbl_00132D18.SetRumble(padID, BuzzIntensity, RumbleIntensity);
}
