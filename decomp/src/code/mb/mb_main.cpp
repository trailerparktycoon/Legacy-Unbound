// code\mb\mb_main.cpp: MBInit and MBEndFrame.
extern "C" {
#include "mb/mb_window.h"
#include "mb/mb_pbview.h"
#include "shared/gdl_int.h"
}

struct TIMERFYB {
    unsigned int frame;
    unsigned int count;
    unsigned int current;
    unsigned int last_frame;
};

extern "C" {
// Empty in the retail build (debug prints and profiler marks); the link
// folded them into AudioEndGame.
void AudioEndGame(...);

void pbInitGlobal(void);
void pbResetGlobal(void);
void MBSetBGColor(int r, int g, int b);
unsigned int pbGetTime(void);
void MBInitStats(void);
void init_sqrtinvtab(void);
void pbSetVirtualScreenSize(float virtual_width, float virtual_height);
void MBOX_ResetModels(void);
void MBTreeInit(void);
void MBInitWindows(void);
void MBInitLights(void);
void MBResetFontData(void);
void pbInitDORegs(void);
void pbPulseTime(void);
void MBClearText(void);
void pbResetSeqCnt(void);
void pbSetTime(unsigned int Time);
void reset_timer_funcFYB(int x);
void pbSetupFrame(void);
void pbGsSyncPath(int no_block, int timeout, char *from);
void pbWinSetup(void);
void MBPsysStartFrame(void);
void pbResetTextures(void);
void InitFrontFaceYaw(float *dv);
void pbTreeTraverse(void);
void MBResetBlits(void);
void SetViewportHeight(float PercentageOfFull);
gdl_long32 __stdcall D3DDevice_Clear(gdl_ulong32 Count, const void *pRects, gdl_ulong32 Flags,
                                     gdl_ulong32 Color, float Z, gdl_ulong32 Stencil);
gdl_long32 __stdcall D3DDevice_Swap(gdl_ulong32 Flags);

extern int MboxGlobal[6];
extern unsigned int pbFrameTime;
extern TIMERFYB TimersFYB[0x18];

// Unnamed data of this file (static locals, file statics and globals the
// PDB names but symbols.txt does not map yet).
extern int lbl_0012CBCC;            // MBInit's static firsttime (1)
extern int lbl_00B8A110;
extern char lbl_00BA7F60[];
extern unsigned int lbl_00147FE8;
extern unsigned int lbl_00148218;   // MBEndFrame's static LastFrame
extern int lbl_00148208;
extern unsigned int lbl_00147FF0[0x80];
extern volatile int lbl_0014820C;
extern int lbl_0012CB68;            // mb_frame_timeout
extern int lbl_00148210;            // mb_slow_frame
extern char lbl_0012CB6C[];         // "C:\proj\gauntlet\Code\MB\MB_MAIN.CPP:__LINE__"
extern char lbl_0012CB9C[];         // the same text again (strings not pooled)
extern window *lbl_00B891C4;        // the current window
}

#define firsttime lbl_0012CBCC
#define LastFrame lbl_00148218
#define mb_frame_timeout lbl_0012CB68
#define mb_slow_frame lbl_00148210

extern "C" void MBInit(void)
{
    lbl_00B8A110 = 0;
    if (firsttime) {
        pbInitGlobal();
        AudioEndGame(0x145, lbl_00BA7F60, 0);
        MBSetBGColor(0, 0, 0);
        firsttime = 0;
    } else {
        pbResetGlobal();
    }
    MboxGlobal[0] = 0;
    lbl_00147FE8 = pbGetTime();
    MBInitStats();
    init_sqrtinvtab();
    pbSetVirtualScreenSize(512.0f, 384.0f);
    MBOX_ResetModels();
    MBTreeInit();
    MBInitWindows();
    MBInitLights();
    MBResetFontData();
    pbInitDORegs();
}

extern "C" void MBEndFrame(void)
{
    PBGLOBAL *g = pbg;

    D3DDevice_Clear(0, 0, 0xf3, 0, 1.0f, 0);
    while (pbFrameTime - LastFrame < 0x22)
        pbPulseTime();
    LastFrame = pbFrameTime;
    if (((MBV_FRAME *)g->frame_p)->mode == 1) {
        MBClearText();
        return;
    }
    AudioEndGame();
    lbl_00148208 = (lbl_00148208 + 1) & 0x7f;
    lbl_00147FF0[lbl_00148208] = pbGetTime();
    while (lbl_0014820C)
        ;
    pbResetSeqCnt();
    if (mb_frame_timeout && (int)TimersFYB[3].frame > mb_frame_timeout)
        mb_slow_frame++;
    pbSetTime(0);
    reset_timer_funcFYB(5);
    reset_timer_funcFYB(4);
    reset_timer_funcFYB(3);
    ((MBV_FRAME *)g->frame_p)->frame_cnt++;
    pbSetupFrame();
    AudioEndGame(0);
    pbGsSyncPath(0, 0, lbl_0012CB6C);
    pbWinSetup();
    pbGsSyncPath(0, 0, lbl_0012CB9C);
    pbGetTime();
    MBPsysStartFrame();
    reset_timer_funcFYB(0);
    reset_timer_funcFYB(1);
    reset_timer_funcFYB(2);
    reset_timer_funcFYB(8);
    reset_timer_funcFYB(0xa);
    reset_timer_funcFYB(0xd);
    reset_timer_funcFYB(0xe);
    reset_timer_funcFYB(0xb);
    reset_timer_funcFYB(0xc);
    reset_timer_funcFYB(0xf);
    reset_timer_funcFYB(0x10);
    reset_timer_funcFYB(0x11);
    reset_timer_funcFYB(0x12);
    reset_timer_funcFYB(6);
    reset_timer_funcFYB(9);
    reset_timer_funcFYB(0x13);
    reset_timer_funcFYB(7);
    reset_timer_funcFYB(0x14);
    reset_timer_funcFYB(0x15);
    pbResetTextures();
    InitFrontFaceYaw(lbl_00B891C4->worldcammat[2]);
    pbTreeTraverse();
    MBClearText();
    MBResetBlits();
    pbGetTime();
    SetViewportHeight(1.0f);
    D3DDevice_Swap(0);
}
