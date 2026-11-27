/* code\game\message.c, ninth part: 0x5A2B0-0x5ACC0 (EmergencyMessageBox,
 * EmergencyDialogBox, XBOX_GetUserDialogResponse, ControllerMessageBox).
 * message.h's XBOX_GetUserDialogResponse prototype is the zero-argument
 * one GetUserDialogResponse calls through, so this unit declares its own. */
#include "shared/player.h"
#include "mb/pb_global.h"
#include "mb/pb_modules.h"

struct blitinst;
struct Font;

extern int paused;
extern int MBKeepTempBlits;
extern unsigned char EmergencyMessageFlag[1];
extern unsigned char EmergencyMessageTempFlag[1];
extern int messagebox_state;
extern int game_mode;
extern int controller_lost;
extern int controls_poll_mtap;
extern unsigned __int64 AuxLevels;
extern struct Font *lbl_00BA7E60[0x23];
#define fonts lbl_00BA7E60
extern char lbl_00BA6980[0x15][0x20];
#define model_name lbl_00BA6980
extern char lbl_00BEC0A0[];
extern char lbl_00BEC4C0[];
#define drawtextstr lbl_00BEC0A0
#define ds_mstr lbl_00BEC4C0
extern int lbl_00BAE834;     /* a texture index (bosscam.3.c, sfx.c) */
extern int lbl_00134218;

/* The functions' static locals (asm .data and .bss for now). */
extern char *lbl_00120E34;   /* EmergencyMessageBox's scrollimg */
extern int lbl_00136308;     /* its font */
extern float lbl_001362E4;   /* its scale */
extern char *lbl_00120E4C;   /* EmergencyDialogBox's scrollimg */
extern int lbl_00136304;     /* its font */
extern float lbl_001362E8;   /* its scale */
extern char *lbl_0012059C;   /* ControllerMessageBox's scrollimg */

/* message.c text. */
extern char lbl_00120E38[];
extern char lbl_00120E50[];
extern char lbl_00120E58[];

void AudioEndGame(void);
void vibrators_off(void);
void DoHelp(void);
void MBHideMarkedMessages(void);
void MBLockMessages(int level);
void MBUnlockMessages(int level);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
struct blitinst *MBNewTempQuad(void);
struct blitinst *MBNewTempBlit(int texidx, int x, int y, int w, int h);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);
void MBBlitOrder(struct blitinst *blit, struct blitinst *after);
struct blitinst *MBRemoveBlit(struct blitinst *blit);
void MBEndFrame(void);
int FixMLineText(char *instr, char *outstr, char **strp);
int TextMLines(char *instr);
int FontHeight(int font, float scale);
int FontStringWidth(char *s, int font, float scale);
struct FontMessage *DrawTextSub(int x, int y, int font, int color, float scale,
                                float spscale, char *str);
int StringTextWidth(int msg, int idx, float scale);
int StringTextHeight(int msg, int idx, int dy, float scale);
int DrawStringTextMLines(int x, int y, int dy, int font, int color, int msg, ...);
float SetDrawStringScale(float scale);
float RestoreDrawStringScale(void);
int any(unsigned int mask);
void DefunctThreads(unsigned int Flags);
void ReadControls(void);
void ControlsUpdate(void);
void PlayerControls(void);
void EnablePlayerControls(void);
void ClearAllPlayerControls(int mode);
void WritePlayerInfo(int which);
int SumnerActive(void);
void ClockOncePerFrame(void);
void AudioQueUpdate(void);
void ScreenSaver(void);
void BGMusicUpdate(void);
int CheckSoftReset(void);
struct blitinst *StartFireScroll(char *desc, int type, int x, int y, int w, int h, float z,
                                 int mirror);
int ServeFireScroll(void);
char *strcpy(char *dst, const char *src);
int strcmp(const char *a, const char *b);

void EmergencyMessageBox(char *String)
{
    PBGLOBAL *pbg_p = pbg;
    PBMODELINFO *info;
    int max;
    int oldpaused;
    int fontheight;
    struct blitinst *scrollblit;
    struct blitinst *BackDrop;
    int last_saveblit_state;
    char *mstrp[0x10];
    struct blitinst *blit;
    int i, mw, w, h, x, y;

    oldpaused = paused;
    scrollblit = 0;
    last_saveblit_state = MBKeepTempBlits;
    EmergencyMessageTempFlag[0] = 1;
    EmergencyMessageFlag[0] = 1;
    AudioEndGame();
    vibrators_off();
    messagebox_state++;
    paused = 1;
    DoHelp();
    MBHideMarkedMessages();
    MBLockMessages(messagebox_state - 1);
    MBKeepTempBlits = 0;
    if (pbg && pbg_p->model_p && (info = &pbg_p->model_p->info[0]) != 0 && !info->unready
        && !strcmp(model_name[0], lbl_00120E38))
        scrollblit = MBOX_NewBlit(lbl_00120E34, 0, 0);
    else
        BackDrop = MBNewTempQuad();
    if (fonts[6]) {
        lbl_00136308 = 6;
        lbl_001362E4 = 0.5f;
    } else {
        lbl_00136308 = 0;
        lbl_001362E4 = 1.3f;
    }
    max = FixMLineText(String, ds_mstr, mstrp);
    mw = 0;
    for (i = 0; i < max; i++) {
        int sw = FontStringWidth(mstrp[i], lbl_00136308, lbl_001362E4);
        if (sw > mw)
            mw = sw;
    }
    w = mw + 0x60;
    fontheight = FontHeight(lbl_00136308, lbl_001362E4);
    h = TextMLines(String) * (fontheight + 4) + 0x3C;
    if (w < 0x100)
        w = 0x100;
    else if (w > 0x200)
        w = 0x200;
    x = 0x100 - w / 2;
    y = 0xA0 - h / 2;
    if (scrollblit) {
        MBBlitSetSize(scrollblit, w, h);
        MBBlitSetPos(scrollblit, x, y, 0.9f);
    } else {
        MBBlitSetSize(BackDrop, w, h);
        MBBlitSetPos(BackDrop, x, y, 0.9f);
        MBBlitSetColor(BackDrop, -1);
    }
    y += 0x20;
    strcpy(drawtextstr, String);
    for (i = 0; i < max; i++) {
        DrawTextSub(-0x100, y, lbl_00136308, 0x160C03, lbl_001362E4, 0.9f, mstrp[i]);
        y += fontheight;
    }
    blit = MBNewTempBlit(lbl_00BAE834, 0, 0, 0x280, 0x1E0);
    MBBlitSetSize(blit, 0x280, 0x1E0);
    MBBlitSetPos(blit, 0, 0, 1.0f);
    MBBlitSetColor(blit, 0xFF000000);
    MBEndFrame();
    if (scrollblit)
        MBRemoveBlit(scrollblit);
    MBUnlockMessages(messagebox_state - 1);
    messagebox_state--;
    paused = oldpaused;
    MBKeepTempBlits = last_saveblit_state;
}

void EmergencyDialogBox(char *pMsg, char **pChoices, int nChoices, int iCurChoice)
{
    PBGLOBAL *pbg_p = pbg;
    PBMODELINFO *info;
    int max;
    int oldpaused;
    struct blitinst *scrollblit;
    struct blitinst *BackDrop;
    char *mstrp[0x10];
    int i, w, h, x, y, fontheight;

    oldpaused = paused;
    scrollblit = 0;
    EmergencyMessageTempFlag[0] = 1;
    EmergencyMessageFlag[0] = 1;
    vibrators_off();
    messagebox_state++;
    paused = 1;
    DoHelp();
    MBHideMarkedMessages();
    MBLockMessages(messagebox_state - 1);
    if (pbg && pbg_p->model_p && (info = &pbg_p->model_p->info[0]) != 0 && !info->unready
        && !strcmp(model_name[0], lbl_00120E50))
        scrollblit = MBOX_NewBlit(lbl_00120E4C, 0, 0);
    else
        BackDrop = MBNewTempQuad();
    if (fonts[6]) {
        lbl_00136304 = 6;
        lbl_001362E8 = 0.5f;
    } else {
        lbl_00136304 = 0;
        lbl_001362E8 = 1.3f;
    }
    max = FixMLineText(pMsg, ds_mstr, mstrp);
    w = 0;
    for (i = 0; i < max; i++) {
        int sw = FontStringWidth(mstrp[i], lbl_00136304, lbl_001362E8);
        if (sw > w)
            w = sw;
    }
    w += 0x60;
    fontheight = FontHeight(lbl_00136304, lbl_001362E8) + 3;
    h = (TextMLines(pMsg) + nChoices) * (fontheight + 6) + 0x3C;
    if (w < 0x100)
        w = 0x100;
    else if (w > 0x200)
        w = 0x200;
    x = 0x100 - w / 2;
    y = 0xA0 - h / 2;
    if (scrollblit) {
        MBBlitSetSize(scrollblit, w, h);
        MBBlitSetPos(scrollblit, x, y, 1.0f);
    } else {
        MBBlitSetSize(BackDrop, w, h);
        MBBlitSetPos(BackDrop, x, y, 1.0f);
        MBBlitSetColor(BackDrop, -1);
    }
    y += 0x20;
    strcpy(drawtextstr, pMsg);
    for (i = 0; i < max; i++) {
        DrawTextSub(-0x100, y, lbl_00136304, 0x160C03, lbl_001362E8, 1.0f, mstrp[i]);
        y += fontheight;
    }
    y += 3;
    for (i = 0; i < nChoices; i++) {
        if (i == iCurChoice) {
            DrawTextSub(-0x82, y, lbl_00136304, 0xFF00, lbl_001362E8, 1.0f, lbl_00120E58);
            DrawTextSub(-0x100, y, lbl_00136304, 0xFFFFFF, lbl_001362E8, 1.0f, pChoices[i]);
        } else {
            DrawTextSub(-0x100, y, lbl_00136304, 0x160C03, lbl_001362E8, 1.0f, pChoices[i]);
        }
        y += fontheight;
    }
    MBEndFrame();
    if (scrollblit)
        MBRemoveBlit(scrollblit);
    MBUnlockMessages(messagebox_state - 1);
    messagebox_state--;
    paused = oldpaused;
}

int XBOX_GetUserDialogResponse(char *pMsg, char **pChoices, int nChoices)
{
    int choice = 0;
    int timer = 0x1E;

    do {
        EmergencyDialogBox(pMsg, pChoices, nChoices, choice);
        if (any(0xC0) || any(0x80000000)) {
            if (++choice >= nChoices)
                choice = 0;
        } else if (any(0x30) || any(0x40000000)) {
            if (--choice < 0)
                choice = nChoices - 1;
        }
        if (--timer <= 0) {
            timer = 0x1E;
            DefunctThreads(-1);
        }
        ReadControls();
        ControlsUpdate();
    } while (!any(0x2000000));
    return choice;
}

int ControllerMessageBox(void)
{
    int oldpaused;
    struct blitinst *scrollblit;
    struct blitinst *fire;
    int pidx;
    int oldpidx;
    int x, y, h, w;
    int i;

    oldpaused = paused;
    oldpidx = 0;
    if (game_mode == 0x400E || game_mode == 0x400F)
        return 0;
    if ((game_mode & 0x8000) && game_mode != 0x8009)
        return 0;
    if (lbl_00134218)
        return 0;
    if (SumnerActive())
        return 0;
    EnablePlayerControls();
    for (i = 0; i < 4; i++)
        WritePlayerInfo(i);
    messagebox_state++;
    paused = 1;
    DoHelp();
    MBLockMessages(messagebox_state - 1);
    MBKeepTempBlits = 1;
    scrollblit = MBOX_NewBlit(lbl_0012059C, 0, 0);
    SetDrawStringScale(1.0f);
    controls_poll_mtap = 1;
    if (controller_lost) {
        do {
            DefunctThreads(-1);
            PlayerControls();
            for (pidx = 0; pidx < 4; pidx++)
                if (controller_lost & (1 << pidx))
                    break;
            if (pidx >= 4)
                pidx = oldpidx;
            else
                oldpidx = pidx;
            w = StringTextWidth(0xBA, -1, 1.0f) + 0x60;
            h = StringTextHeight(0xBA, -1, 4, 1.0f) + 0x40;
            if (w < 0)
                w = 0;
            else if (w > 0x200)
                w = 0x200;
            x = 0x100 - w / 2;
            y = 0xA0 - h / 2;
            MBBlitSetSize(scrollblit, w, h);
            MBBlitSetPos(scrollblit, x, y, -1.0f);
            ClockOncePerFrame();
            AudioQueUpdate();
            PlayerControls();
            ScreenSaver();
            BGMusicUpdate();
            DrawStringTextMLines(-0x100, y + 0x20, 4, 6, 0x160C03, 0xBA, pidx + 1);
            MBEndFrame();
            if (CheckSoftReset())
                break;
        } while (controller_lost);
    }
    controls_poll_mtap = 0;
    if (!(AuxLevels & 8))
        ClearAllPlayerControls(2);
    fire = StartFireScroll(lbl_0012059C, -1, x, y, w, h, 0.0f, 0);
    MBBlitOrder(fire, scrollblit);
    DefunctThreads(-1);
    ClockOncePerFrame();
    AudioQueUpdate();
    while (ServeFireScroll()) {
        MBEndFrame();
        DefunctThreads(-1);
        ClockOncePerFrame();
        AudioQueUpdate();
    }
    MBRemoveBlit(scrollblit);
    RestoreDrawStringScale();
    MBUnlockMessages(messagebox_state - 1);
    messagebox_state--;
    MBKeepTempBlits = 0;
    paused = oldpaused;
    for (i = 0; i < 4; i++)
        players[i].disp_flag = 0;
    ClearAllPlayerControls(4);
    AudioEndGame();
    return 0;
}
