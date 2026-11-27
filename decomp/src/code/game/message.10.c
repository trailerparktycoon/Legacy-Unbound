/* code\game\message.c, tenth part: 0x5AD90-0x5B1C0 (ScrollMessageBox). */
#include "game/message.h"
#include "shared/player.h"
#include "shared/playercontrol.h"

extern int paused;
extern int messagebox_state;
extern int MBKeepTempBlits;
extern int button_x_tex;
extern int stringtext_y;
extern int controller_lost;
extern float done_scale;
extern char *lbl_0012057C; /* the "done" prompt */
extern char *lbl_0012058C; /* the scroll's blit description */

int ScrollTextNum(int sidx, int msg);
int ScrollTextWidth(int sidx, int msg, int idx, float scale);
int ScrollTextHeight(int sidx, int msg, int idx, int dy, float scale);
struct FontMessage *DrawScrollText(int sidx, int x, int y, int dy, int font, int color,
                                   int msg, int idx);
void DrawGlowText(int x, int y, float scale, char *text);
void EnablePlayerControls(void);
void WritePlayerInfo(int which);
void DoHelp(void);
void MBHideMarkedMessages(void);
void MBLockMessages(int level);
void MBUnlockMessages(int level);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
struct blitinst *MBNewBlit(void *node, int texidx, int x, int y, int width, int height);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitSetHide(struct blitinst *blit, int hide);
void MBBlitOrder(struct blitinst *a, struct blitinst *b);
struct blitinst *StartFireScroll(char *desc, int mode, int x, int y, int w, int h, float z,
                                 int mirror);
void DefunctThreads(unsigned int Flags);
void ClockOncePerFrame(void);
int AudioQueUpdate(void);
void AudioPoll(int dtime);
int AudioSoundKill(int idx);
void PlayerControls(void);
void ControllerMessageBox(void);
void ScreenSaver(void);
void BGMusicUpdate(void);
void MBEndFrame(void);
int CheckSoftReset(void);
void AudioEndGame(void);

int ScrollMessageBox(int mask, int msg, int idx, int sound)
{
    int oldpaused = paused;
    int last;
    int i;
    int minw;
    struct blitinst *blit;
    struct blitinst *xblit;
    struct blitinst *scroll;
    int w;
    int h;
    int x;
    int y;
    int color;
    int ty;
    int delay;
    int stopped;
    int sy;
    int edges;
    int n;

    if (idx < 0) {
        idx = 0;
        last = ScrollTextNum(0, msg) - 1;
    } else {
        last = idx;
    }
    EnablePlayerControls();
    for (i = 0; i < 4; i++)
        WritePlayerInfo(i);
    messagebox_state++;
    paused = 1;
    DoHelp();
    MBHideMarkedMessages();
    MBLockMessages(messagebox_state - 1);
    MBKeepTempBlits = 1;
    minw = FontStringWidth(lbl_0012057C, 6, done_scale) + 0x20;
    blit = MBOX_NewBlit(lbl_0012058C, 0, 0);
    xblit = MBNewBlit(0, button_x_tex, 0xBE, 8, 0x14, 0x14);
    for (; idx <= last; idx++) {
        w = ScrollTextWidth(0, msg, idx, 1.0f) + 0x60;
        h = ScrollTextHeight(0, msg, idx, 4, 1.0f) + 0x60;
        if (w < minw)
            w = minw;
        else if (w > 0x200)
            w = 0x200;
        x = 0x100 - w / 2;
        y = 0xA0 - h / 2;
        ty = y + 0x20;
        color = 0x160C03;
        delay = 15;
        MBBlitSetSize(blit, w, h);
        MBBlitSetPos(blit, x, y, -1.0f);
        for (;;) {
            DefunctThreads(-5);
            stopped = !AudioQueUpdate();
            AudioPoll(1);
            if (sound < 0)
                stopped = 1;
            ClockOncePerFrame();
            AudioQueUpdate();
            PlayerControls();
            if (controller_lost)
                ControllerMessageBox();
            ScreenSaver();
            BGMusicUpdate();
            DrawScrollText(0, -0x100, ty, 4, -1, color, msg, idx);
            sy = stringtext_y;
            MBBlitSetHide(xblit, 0);
            sy += 8;
            MBBlitSetPos(xblit, 0xBE, sy, -1.0f);
            DrawGlowText(-0x100, sy, done_scale, lbl_0012057C);
            MBEndFrame();
            if (delay <= 0) {
                edges = 0;
                n = 0;
                if ((mask & 1) && players[0].state) {
                    edges |= PlayerControl[0].edges;
                    n++;
                }
                if ((mask & 2) && players[1].state) {
                    edges |= PlayerControl[1].edges;
                    n++;
                }
                if ((mask & 4) && players[2].state) {
                    edges |= PlayerControl[2].edges;
                    n++;
                }
                if ((mask & 8) && players[3].state) {
                    edges |= PlayerControl[3].edges;
                    n++;
                }
                if ((edges & 0x2000000) || !n) {
                    if (sound >= 0 && !stopped)
                        AudioSoundKill(sound);
                    break;
                }
            } else {
                delay -= vb_elapsed_ctl;
            }
            if (CheckSoftReset())
                break;
        }
        if (!(AuxLevels & 8))
            ClearAllPlayerControls(2);
    }
    MBRemoveBlit(xblit);
    scroll = StartFireScroll(lbl_0012058C, -1, x, y, w, h, 0, 0);
    MBBlitOrder(scroll, blit);
    idx--;
    DefunctThreads(-1);
    ClockOncePerFrame();
    AudioQueUpdate();
    DrawScrollText(0, -0x100, ty, 4, -1, color, msg, idx);
    while (ServeFireScroll()) {
        MBEndFrame();
        DefunctThreads(-1);
        ClockOncePerFrame();
        AudioQueUpdate();
        DrawScrollText(0, -0x100, ty, 4, -1, color, msg, idx);
    }
    MBRemoveBlit(blit);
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
