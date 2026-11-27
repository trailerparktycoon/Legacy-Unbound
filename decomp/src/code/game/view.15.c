/* code\game\view.c, AudioMenu (0x8BBC0-0x8C651): the audio viewer. Pad 1
 * picks the mode, part/bank and sound and plays it; pad 2 sets volume, pan,
 * master volume, track and priority. MenuModD is the PDB static of the
 * fourth unit, repeated here so cl passes its register arguments; objfix
 * drops this copy. */

#include "game/audio.h"
#include "game/view.h"

int sprintf(char *buf, const char *fmt, ...);
float Random(float max);
int RandInt(int max);
unsigned short DoAudioView(void);
void InitAudioView(void);
void DispAudioMenu(void);
void AudSetMasterVol(int vol);
void AudioUnloadAll(void);
int AudioLoadBankDesc(struct s_audpart *part, char *bname, int play);
int AudioSetMode(struct s_audmode *mode);
void AudioTrackKill(int trackmask);
void audio_stop_all(void);

extern s_auddata *AudioData;
extern float Time;
extern unsigned int view_edges[4];
extern int AudViewModeIdx;
extern int AudViewPartIdx;
extern int AudViewSoundIdx;
extern int AudViewBankIdx;
extern int AudViewSubMenu;
extern int AudViewSubMenu2;
extern int AudViewVolume;
extern int AudViewPan;
extern int AudViewMasterVol;
extern int AudViewTrack;
extern int AudViewPriority;
extern int AudViewTrackMask;
extern int AudViewTestMode;
extern unsigned short ack_001381DC;
extern float waittime_001381E8;
extern int audQueMod;
extern int lbl_0012BBC8;
extern char *TrackDesc[];
extern char lbl_0012BFFC[];
extern char lbl_0012C008[];
extern char lbl_0012C044[];
extern char lbl_0012C050[];
extern char lbl_0012C05C[];
extern char lbl_0012C06C[];
extern char lbl_0012C07C[];
extern char lbl_0012C088[];
extern char lbl_0012C094[];

static int MenuModD(int val, int idx, int step, int min, int dir, int max)
{
    int up, down;

    if (inputdelay)
        return val;
    if (lbl_0012BBC8 && (view_levels[idx] & 0x100000))
        step *= 5;
    switch (dir) {
    case 1:
        down = 0x30;
        up = 0xc0;
        break;
    case 2:
        down = 0x8000000;
        up = 0x2000000;
        break;
    case 3:
        down = 0x4000000;
        up = 0x1000000;
        break;
    case 4:
        down = 0x400000;
        up = 0x800000;
        break;
    default:
        down = 3;
        up = 0xc;
        break;
    }
    if (up & view_levels[idx]) {
        val += step;
        inputdelay = nextdelay;
        if (val >= max)
            val = min;
    }
    if (down & view_levels[idx]) {
        val -= step;
        inputdelay = nextdelay;
        if (val < min)
            val = max - 1;
    }
    return val;
}

/* Sets the next auto-play time from a sound's length (capped at ten
 * seconds; ten when it has none). */
#define SET_WAIT(snd)                                         \
    len = &(snd)->length;                                     \
    if (*len > 0.0)                                           \
        waittime_001381E8 = Time + (*len > 10.0 ? 10.0 : *len); \
    else                                                      \
        waittime_001381E8 = Time + 10.0f

int AudioMenu(void)
{
    struct s_audmode *mode;
    struct s_audpart *part;
    struct s_audbank *bank;
    struct s_audsound *list;
    struct s_audsound *snd;
    char buf[0x40];
    float *len;
    int sub;

    if (MenuPrev != MenuActive) {
        InitAudioView();
        waittime_001381E8 = 0;
        ack_001381DC = 0;
    }
    xyechofc(0xff00, -1, 1, lbl_0012BFFC);
    xyechofc(0xff0000, 2, 4, lbl_0012C008);
    DispAudioMenu();
    mode = &AudioData->modes[AudViewModeIdx];
    part = &mode->parts[AudViewPartIdx];
    bank = &AudioData->banks[part->bankidx[AudViewBankIdx]];
    list = &AudioData->sounds[bank->first];

    if (AudViewTestMode && Time >= waittime_001381E8) {
        if (AudViewTestMode >= 2 && AudViewTestMode <= 4)
            AudViewSoundIdx++;
        else if (AudViewTestMode > 4)
            AudViewSoundIdx += RandInt(AudViewTestMode) + 1;
        if (AudViewSoundIdx >= bank->nsounds) {
            do {
                AudViewSoundIdx -= bank->nsounds;
                if (AudViewBankIdx < part->numbanks - 1) {
                    AudViewBankIdx++;
                } else {
                    AudViewPartIdx = (AudViewPartIdx + 1) % mode->numparts;
                    AudViewBankIdx = 0;
                }
                part = &mode->parts[AudViewPartIdx];
                bank = &AudioData->banks[part->bankidx[AudViewBankIdx]];
            } while (AudViewSoundIdx >= bank->nsounds);
        }
        list = &AudioData->sounds[bank->first];
        if (list[AudViewSoundIdx].length > 0.0) {
            if (part->curbank != AudViewBankIdx) {
                AudioUnloadAll();
                ack_001381DC = AudioLoadBankDesc(part, bank->name, 0);
            }
            ack_001381DC = DoAudioView();
            AudViewTrackMask = ack_001381DC >> 8;
            if (AudViewTestMode <= 2) {
                snd = &list[AudViewSoundIdx];
                waittime_001381E8 = Time + (snd->length > 10.0 ? 10.0 : snd->length);
            } else if (AudViewTestMode == 4) {
                waittime_001381E8 = Time + 0.1;
            } else {
                waittime_001381E8 = Random(2.0f) + Time + 1.0;
            }
        }
    }

    sprintf(buf, lbl_0012C044, AudViewVolume);
    xyechofc(AudViewSubMenu2 ? 0xffffff : 0xff00, 2, 0x25, buf);
    sprintf(buf, lbl_0012C050, AudViewPan);
    xyechofc(AudViewSubMenu2 != 1 ? 0xffffff : 0xff00, 0x10, 0x25, buf);
    sprintf(buf, lbl_0012C05C, AudViewMasterVol);
    xyechofc(AudViewSubMenu2 == 2 ? 0xff00 : 0xffffff, 0x1a, 0x25, buf);
    sprintf(buf, lbl_0012C06C, AudViewTestMode);
    xyechofc(0xff0000, 0x2d, 0x25, buf);
    sprintf(buf, lbl_0012C07C, TrackDesc[AudViewTrack + 1]);
    xyechofc(AudViewSubMenu2 == 3 ? 0xff00 : 0xffffff, 2, 0x26, buf);
    sprintf(buf, lbl_0012C088, AudViewPriority);
    xyechofc(AudViewSubMenu2 == 4 ? 0xff00 : 0xffffff, 0x10, 0x26, buf);

    AudViewSubMenu = MenuModD(AudViewSubMenu, 0, 1, 0, 0, 3);
    switch (AudViewSubMenu) {
    case 0:
        sub = MenuModD(AudViewModeIdx, 0, 1, 0, 1, AudioData->nmodes);
        if (sub != AudViewModeIdx) {
            AudViewModeIdx = sub;
            AudViewSoundIdx = 0;
            AudViewBankIdx = 0;
            AudViewPartIdx = 0;
            ack_001381DC = AudioSetMode(AudioData->modes[sub].name);
        }
        break;
    case 1:
        if (!inputdelay) {
            if (view_levels[0] & 0xc0) {
                inputdelay = nextdelay;
                if (AudViewBankIdx < part->numbanks - 1) {
                    sub = AudViewBankIdx + 1;
                    bank = &AudioData->banks[part->bankidx[sub]];
                } else {
                    AudViewPartIdx = (AudViewPartIdx + 1) % mode->numparts;
                    part = &mode->parts[AudViewPartIdx];
                    sub = 0;
                    bank = &AudioData->banks[part->bankidx[0]];
                }
            } else if (view_levels[0] & 0x30) {
                inputdelay = nextdelay;
                if (AudViewBankIdx > 0) {
                    sub = AudViewBankIdx - 1;
                    bank = &AudioData->banks[part->bankidx[sub]];
                } else {
                    AudViewPartIdx--;
                    if (AudViewPartIdx < 0)
                        AudViewPartIdx = mode->numparts - 1;
                    part = &mode->parts[AudViewPartIdx];
                    sub = part->numbanks - 1;
                    bank = &AudioData->banks[part->bankidx[sub]];
                }
            } else {
                break;
            }
            AudViewBankIdx = sub;
            AudViewSoundIdx = 0;
            if (part->curbank != sub) {
                AudioUnloadAll();
                ack_001381DC = AudioLoadBankDesc(part, bank->name, 0);
            }
        }
        break;
    case 2:
        sub = MenuModD(AudViewSoundIdx, 0, 1, 0, 1, part->maxsounds);
        if (sub != AudViewSoundIdx) {
            AudViewSoundIdx = sub;
            if (view_levels[0] & 0x2000000) {
                ack_001381DC = DoAudioView();
                AudViewTrackMask = ack_001381DC >> 8;
                snd = &list[AudViewSoundIdx];
                SET_WAIT(snd);
            }
        }
        break;
    }

    if ((view_edges[0] & 0x2000000) || ((view_levels[0] & 0x2000000) && Time >= waittime_001381E8)) {
        ack_001381DC = DoAudioView();
        AudViewTrackMask = ack_001381DC >> 8;
        snd = &list[AudViewSoundIdx];
        SET_WAIT(snd);
    }
    if (view_edges[0] & 0x4000000) {
        AudioTrackKill(AudViewTrack < 0 ? AudViewTrackMask : 1 << AudViewTrack);
        audQueMod = 0;
        waittime_001381E8 = 0;
    }
    if (view_edges[0] & 0x1000000) {
        audio_stop_all();
        AudViewTestMode = 0;
    }

    AudViewSubMenu2 = MenuModD(AudViewSubMenu2, 1, 1, 0, 0, 5);
    switch (AudViewSubMenu2) {
    case 0:
        AudViewVolume = MenuModD(AudViewVolume, 1, 1, 0, 1, 0xff);
        break;
    case 1:
        AudViewPan = MenuModD(AudViewPan, 1, 1, 0, 1, 0xff);
        break;
    case 2:
        AudSetMasterVol(MenuModD(AudViewMasterVol, 1, 1, 0, 1, 0xff));
        break;
    case 3:
        AudViewTrack = MenuModD(AudViewTrack, 1, 1, -1, 1, 5);
        break;
    case 4:
        AudViewPriority = MenuModD(AudViewPriority, 1, 1, 0, 1, 0x7f);
        break;
    }
    if (view_edges[1] & 0x4000000) {
        switch (AudViewSubMenu2) {
        case 0:
            AudViewVolume = 0x7f;
            break;
        case 1:
            AudViewPan = 0x7f;
            break;
        case 2:
            AudSetMasterVol(0x7f);
            break;
        case 3:
            AudViewTrack = -1;
            break;
        case 4:
            AudViewPriority = 0;
            break;
        }
    }
    if ((view_edges[1] & 0x2000000) || ((view_levels[1] & 0x2000000) && Time >= waittime_001381E8)) {
        ack_001381DC = DoAudioView();
        AudViewTrackMask = ack_001381DC >> 8;
        snd = &list[AudViewSoundIdx];
        SET_WAIT(snd);
    }
    if (view_edges[1] & 0x1000000) {
        switch (AudViewTestMode) {
        case 0:
            AudViewTestMode = 1;
            break;
        case 1:
            AudViewTestMode = 2;
            break;
        case 2:
            AudViewTestMode = 3;
            break;
        case 3:
            AudViewTestMode = 4;
            break;
        case 4:
            AudViewTestMode = 0x10;
            break;
        case 0x10:
            AudViewTestMode = 0x40;
            break;
        default:
            AudViewTestMode = 0;
            break;
        }
        waittime_001381E8 = 0;
    }
    sprintf(buf, lbl_0012C094, ack_001381DC);
    xyechofc(0xff0000, 2, 0x27, buf);
    if (view_levels[0] & 0x8000000) {
        audio_stop_all();
        return 1;
    }
    return 0;
}
