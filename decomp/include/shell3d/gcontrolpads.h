// shell3d\gcontrolpads.h: the Xbox pad manager, with the PDB's layouts
// (t.txt gcontrolpadmanager, XBGAMEPAD) and the XInput entry points it uses.
#ifndef SHELL3D_GCONTROLPADS_H
#define SHELL3D_GCONTROLPADS_H

#include "shared/gdl_int.h"

// DWORD (gdl_ulong32) is 4 bytes on every build, as in the XDK.

struct XINPUT_RUMBLE {
    unsigned short wLeftMotorSpeed;
    unsigned short wRightMotorSpeed;
};

#pragma pack(push, 2) // XDK: the feedback block is 2-byte packed
struct XINPUT_FEEDBACK {
    gdl_ulong32 dwStatus;
    void *hEvent;
    unsigned char Reserved[0x3A];
    XINPUT_RUMBLE Rumble;
};
#pragma pack(pop)
typedef char XINPUT_FEEDBACK_size_check[sizeof(XINPUT_FEEDBACK) ==
                                        (sizeof(void *) == 4 ? 0x46 : 0x4A) ? 1 : -1];

struct XINPUT_GAMEPAD {
    unsigned short wButtons;
    unsigned char bAnalogButtons[8];
    short sThumbLX;
    short sThumbLY;
    short sThumbRX;
    short sThumbRY;
};

#pragma pack(push, 2) // 0x16 bytes: ReadControlPadStates copies that many
struct XINPUT_STATE {
    gdl_ulong32 dwPacketNumber;
    XINPUT_GAMEPAD Gamepad;
};
#pragma pack(pop)
typedef char XINPUT_STATE_size_check[sizeof(XINPUT_STATE) == 0x16 ? 1 : -1];

struct XBGAMEPAD : public XINPUT_GAMEPAD {
    float fX1;
    float fY1;
    float fX2;
    float fY2;
    unsigned short wLastButtons;
    int bLastAnalogButtons[8];
    unsigned short wPressedButtons;
    int bPressedAnalogButtons[8];
    XINPUT_RUMBLE Rumble;
    XINPUT_FEEDBACK Feedback;
    unsigned char caps[0x1A]; // XINPUT_CAPABILITIES
    void *hDevice;
    int bInserted;
    int bRemoved;
}; // 0xDC

struct XDEVICE_PREALLOC_TYPE;
struct XPP_DEVICE_TYPE;

extern "C" {
gdl_ulong32 __stdcall XInputSetState(void *hDevice, XINPUT_FEEDBACK *pFeedback);
void *__stdcall XInputOpen(XPP_DEVICE_TYPE *type, gdl_ulong32 port, gdl_ulong32 slot, void *params);
void __stdcall XInputClose(void *hDevice);
gdl_ulong32 __stdcall XInputGetCapabilities(void *hDevice, void *pCaps);
gdl_ulong32 __stdcall XInputGetState(void *hDevice, XINPUT_STATE *pState);
void __stdcall XInitDevices(gdl_ulong32 count, XDEVICE_PREALLOC_TYPE *types);
gdl_ulong32 __stdcall XGetDevices(XPP_DEVICE_TYPE *type);
int __stdcall XGetDeviceChanges(XPP_DEVICE_TYPE *type, gdl_ulong32 *pInsertions, gdl_ulong32 *pRemovals);
gdl_ulong32 __stdcall GetTickCount(void);
// XDEVICE_TYPE_GAMEPAD is the address of the XPP's gamepad type table. On
// the Xbox it is the XBE's own copy, at 0xBF2740. Elsewhere it is the XDK
// name, XDEVICE_TYPE_GAMEPAD_TABLE, which the platform's XGetDevices,
// XGetDeviceChanges and XInputOpen compare against: an asm-data stand-in
// at the Xbox address is a different object, and every pad read as absent.
#ifdef _MSC_VER
extern XPP_DEVICE_TYPE lbl_00BF2740;
#define XDEVICE_TYPE_GAMEPAD (&lbl_00BF2740)
#else
extern XPP_DEVICE_TYPE XDEVICE_TYPE_GAMEPAD_TABLE;
#define XDEVICE_TYPE_GAMEPAD (&XDEVICE_TYPE_GAMEPAD_TABLE)
#endif
}

// The pad classes have empty constructors and destructors; the retail link
// folded them into other empty functions.
class gcontrolpad {
public:
    gcontrolpad();
    ~gcontrolpad();
};

class gcontrolpadmanager {
public:
    int mNumActiveControlPads;
    gcontrolpad pControllers[4];
    XBGAMEPAD mGamePads[4];
    gdl_ulong32 m_dwNumInputDeviceTypes;
    XDEVICE_PREALLOC_TYPE *m_InputDeviceTypes;

    // GetActivePadCount, GetAnalogInput(float &, float &, int, int) and
    // ButtonIsPressed are inline in the original and written out at
    // their callers: as inline members cl would emit unused copies.
    gcontrolpadmanager();
    ~gcontrolpadmanager();
    void Initialize();
    void ReadControlPadStates();
    float GetAnalogInput(int padIndex, int axisID);
    void SetRumble(int padIndex, float BuzzIntensity, float RumbleIntensity);
};

extern "C" gcontrolpadmanager lbl_00132D18; // the pad manager

#endif
