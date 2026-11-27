/* code\game\audio.c, the whole object as far as it is written. Not a unit
 * itself: each audio unit (audio.c, audio_3.c to audio_7.c) includes it, cc.py
 * drops the functions outside the unit's range, and statics.txt exports the
 * statics the asm and the other units still call (update_chinfo takes
 * register arguments, so it builds as the original did only with
 * AudioTrackSet in the same translation unit). */
#include "shared/gdl_static.h"
#include "game/audio.h"
#include "game/camera.h"
#include "shared/fakelib.h"

struct DcsResp {
    unsigned long handle;
    volatile int status;
    volatile unsigned int response;
    void *complete;
    void *user;
    void *user2;
};

struct temptrackdata {
    int idx;                 /* 0x00 */
    int pri;                 /* 0x04 */
    int vol;                 /* 0x08 */
    float *pos;              /* 0x0C */
    int pan;                 /* 0x10 */
    int tid;                 /* 0x14 */
    struct DcsResp dcsresp;  /* 0x18 */
};

struct audiotrackdata {
    int idx;                 /* 0x00 */
    int pri;                 /* 0x04 */
    float endtime;           /* 0x08 */
    float *pos;              /* 0x0C */
    int tid;                 /* 0x10 */
};

struct dcsloaddata {
    int pidx;                /* 0x00 */
    int bidx;                /* 0x04 */
    int attempt;             /* 0x08 */
    struct DcsResp dcsresp;  /* 0x0C */
};

int strncmp(const char *a, const char *b, unsigned int n);
int sprintf(char *buf, const char *fmt, ...);
void FatalErrorf(char *fmt, ...);
void FatalErrorC(char *fmt, int code);
int FileMap(char *dir, char *name, char *osfile, int len, int *iFile, int *zFile);
void *AllocFile(char *name, char *dir);
void wait_vb(int n);
void DefunctThreads(int n);
float NormalVector(float *v);
float DistanceToClosestPlayer(float *pos);
int aud_stream_stop(void);
void aud_stream_volume(int vol);
int aud_stream_set_file(char *osfile, int iFile, int zFile);
void aud_stream_rewind(void);
int aud_stream_play(int volume, int loop, int mode, struct DcsResp *resp);
int aud_load_bank(char *osfile, int iFile, int zFile, struct DcsResp *resp, int play);
void aud_bank_info(int handle, unsigned short *first, unsigned short *num);
void aud_init(int n);
void aud_mput(unsigned int *buf, int n);
void set_stream_playing(int on);
void set_stream_looping(int on);
int stream_playing(void);
int AudioFindPart(char *pname);
int AudioFindBank(struct s_audpart *part, char *bname);
int AudioStillLoading(int n);

extern int NO_AUDIO;
extern int NO_STREAM;
extern s_auddata *AudioData;
extern s_audmode *CurMode;
extern int mono_flag;
extern volatile int AudioLoading;
extern int WDOG;
extern int AudioLoadTimeout;
extern int AudioLoadError;
extern volatile unsigned int vb_counter;
extern int audQueMod;
extern struct DcsResp streamresp;
extern struct temptrackdata tempTrackData[32];
extern struct audiotrackdata audioTrackData[12];
extern struct dcsloaddata DcsLoadData[4];

extern int volSFX;
extern int volMusic;
extern unsigned __int64 AuxLevels;
extern int AudioBusy;
extern int AudioErr;
extern struct CH_INFO ch_info[12];
extern int audQuePos[2];
extern float audQueEndtime[2];
extern int audQueLine;
extern unsigned short tid_00133A08; /* AudioTempTrackSet's static tid */
int aud_poll(float dtime);
void aud_set_output_mode(int stereo);
void aud_unload_bank(void);

extern char lbl_00118784[]; /* sound-not-found warning */
extern char lbl_001187A0[]; /* music volume below 0 */
extern char lbl_001187D0[]; /* music volume above 255 */
extern char lbl_00118804[]; /* sfx volume below 0 */
extern char lbl_00118834[]; /* sfx volume above 255 */
extern char lbl_0011886C[]; /* aud_poll failure */

extern int lbl_00BED980;     /* stream part */
extern char lbl_00BEDB40[];  /* stream file name */
/* Camera 0's fields, which the original reaches by their own addresses:
 * through the slots, so other builds, where they aren't separate objects and
 * struct CAMERA is bigger, reach the same fields. */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];   /* the camera slots */
#define lbl_00BEB70C (lbl_00BEB5E0[0].attn)   /* the listener */
#define lbl_00BEB714 (lbl_00BEB70C[2])   /* listener z */
#define lbl_00BEB5E4 (lbl_00BEB5E0[0].mat[0])   /* listener right vector */

extern char lbl_001188BC[];
extern char lbl_001188E4[];
extern char lbl_00118900[];
extern char lbl_0011891C[];
extern char lbl_00118924[];
extern char lbl_00118940[];
extern char lbl_00118964[];
extern char lbl_00118980[];
extern char lbl_00118998[];
extern char lbl_001189A0[];
extern char lbl_001189A8[];
extern char lbl_001189C0[];
extern char lbl_001189DC[];
extern char lbl_001189F4[];
extern char lbl_00118A04[];
extern char lbl_00118A0C[];
extern char lbl_00118A2C[];

int AudioLoadBank(int pidx, int bidx, int play, int attempt);
void AudioStreamStop(void);
unsigned short AudioTrackKill(int trackmask);

int AudioEnabled(void)
{
    return !NO_AUDIO;
}

/* audio.2.c, non-matching: the original aligns the shared epilogue after the
 * endframe = -1 store (3 bytes of padding); the code is otherwise the same. */
static void update_chinfo(int channel, int idx, int vol, int pan, int pri)
{
    struct CH_INFO *ch;
    if (channel >= 0) {
        ch = &ch_info[channel];
        ch->index = AudioData->banks[idx >> 16].first + (idx & 0xFFF);
        ch->lastidx = ch->index;
        ch->num = idx;
        ch->frame = vb_counter;
        ch->vol = vol;
        ch->pan = pan;
        ch->pri = pri;
        if (AudioData->sounds[ch->index].length > 0.0f)
            ch->endframe = AudioData->sounds[ch->index].length * 60.0f + ch->frame;
        else
            ch->endframe = -1;
    }
}

int AudioFindPart(char *pname)
{
    int i;
    for (i = 0; i < CurMode->numparts; i++)
        if (!strncmp(CurMode->parts[i].name, pname, 16))
            break;
    if (i == CurMode->numparts) {
        NO_AUDIO = 1;
        return -1;
    }
    return i;
}

int AudioFindSound(char *name, int len, int warn)
{
    int i, j;
    s_audbank *bank;
    s_audsound *snd;
    if (!*name)
        return -1;
    if (len <= 0)
        len = 15;
    for (i = 0; i < AudioData->nbanks; i++) {
        bank = &AudioData->banks[i];
        for (j = 0; j < bank->nsounds; j++) {
            snd = &AudioData->sounds[bank->first + j];
            if (!strncmp(snd->name, name, len))
                return snd->id;
        }
    }
    if (warn && !(AuxLevels & 0x10))
        ((void (*)())AudioEndGame)(lbl_00118784, name);
    return -1;
}

float AudioSoundLength(int snd)
{
    return AudioData->sounds[AudioData->banks[snd >> 16].first + (snd & 0xfff)]
        .length;
}

int AudioSetVolMusic(int music_vol)
{
    volMusic = music_vol;
    if (music_vol < 0) {
        ((void (*)())AudioEndGame)(lbl_001187A0, music_vol);
        volMusic = 0;
    } else if (music_vol > 255) {
        ((void (*)())AudioEndGame)(lbl_001187D0, 255, music_vol);
        volMusic = 255;
    }
    return 1;
}

int AudioSetVolSfx(int sfx_vol)
{
    volSFX = sfx_vol;
    if (sfx_vol < 0) {
        ((void (*)())AudioEndGame)(lbl_00118804, sfx_vol);
        volSFX = 0;
    } else if (sfx_vol > 255) {
        ((void (*)())AudioEndGame)(lbl_00118834, 255, sfx_vol);
        volSFX = 255;
    }
    return 1;
}

int AudioSetStereo(int stereo)
{
    if (!NO_AUDIO) {
        mono_flag = !stereo;
        aud_set_output_mode(stereo);
    }
    return 1;
}

void AudioPoll(int dtime)
{
    if (!NO_AUDIO) {
        AudioBusy = aud_poll((float)dtime);
        if (AudioBusy == -2) {
            AudioErr |= 1;
            FatalErrorf(lbl_0011886C);
        }
    }
}

int AudioStillLoading(int dtime)
{
    if (NO_AUDIO)
        return 0;
    WDOG = 0;
    aud_poll((float)dtime);
    if (AudioLoading)
        AudioLoadTimeout += dtime;
    else
        AudioLoadTimeout = 0;
    return AudioLoading;
}

void AudioUnloadAll(void)
{
    int i;
    if (NO_AUDIO)
        return;
    for (i = 0; i < CurMode->numparts; i++) {
        CurMode->parts[i].curbank = -1;
        CurMode->parts[i].handle = -1;
    }
    for (i = 0; i < AudioData->nbanks; i++) {
        AudioData->banks[i].loaded = 0;
        AudioData->banks[i].playing = 0;
    }
    aud_unload_bank();
}

GDL_STATIC void AudioLoadComplete(struct DcsResp *dcsresp)
{
    unsigned short num;
    unsigned short first;
    struct dcsloaddata *ld = dcsresp->user;
    struct s_audpart *part = &CurMode->parts[ld->pidx];
    s_audbank *bank = &AudioData->banks[part->bankidx[ld->bidx]];

    if (dcsresp->status) {
        ((void (*)())AudioEndGame)(lbl_001188BC, bank->name, ld->attempt, dcsresp->status);
        AudioLoadError++;
        bank->loaded = -2;
        AudioLoading--;
        AudioLoadTimeout = 0;
        if (ld->attempt < 5) {
            AudioLoadBank(ld->pidx, ld->bidx, 2, ld->attempt + 1);
        } else {
            NO_AUDIO = 1;
            NO_STREAM = 1;
            return;
        }
    } else {
        part->curbank = ld->bidx;
        bank->loaded = dcsresp->response;
        aud_bank_info(bank->loaded, &first, &num);
        bank->playing = first;
        part->handle = first;
        AudioLoading--;
        AudioLoadTimeout = 0;
    }
    ld->pidx = -1;
}

void AudioStreamStop(void)
{
    unsigned int start = vb_counter;
    int ret;
    if (NO_AUDIO)
        return;
    if (NO_STREAM) {
        set_stream_playing(0);
        return;
    }
    ret = aud_stream_stop();
    if (ret == -2)
        return;
    if (ret < 0) {
        set_stream_playing(0);
        ((void (*)())AudioEndGame)(lbl_001188E4, ret);
    }
    while (stream_playing()) {
        DefunctThreads(-1);
        if ((vb_counter - start) * 2 > 900) {
            ((void (*)())AudioEndGame)(lbl_00118900);
            set_stream_playing(0);
        }
        WDOG = 0;
    }
}

GDL_STATIC void PlayStreamComplete(struct DcsResp *dcsresp)
{
    lbl_00BED980++;
    set_stream_playing(0);
    set_stream_looping(0);
}

GDL_STATIC void PlayStreamDone(struct DcsResp *dcsresp)
{
    set_stream_playing(0);
    set_stream_looping(1);
}

/* Parked (docs/matching.md): no unit covers it, so the asm copy links. */
int AudioStreamPlay(unsigned short volume, int loop, int mode)
{
    int zFile;
    int iFile;
    char osfile[0x100];
    int ret = -1;
    int r;

    if (NO_AUDIO || NO_STREAM)
        return 0;
    if (!FileMap(lbl_0011891C, lbl_00BEDB40, osfile, 0x100, &iFile, &zFile)) {
        ((void (*)())AudioEndGame)(lbl_00118924, lbl_00BEDB40);
        goto done;
    }
    r = aud_stream_set_file(osfile, iFile, zFile);
    if (r == -4) {
        ((void (*)())AudioEndGame)(lbl_00118940, lbl_00BEDB40);
        goto done;
    }
    if (r < 0) {
        ((void (*)())AudioEndGame)(lbl_00118964, lbl_00BEDB40);
        goto done;
    }
    aud_stream_rewind();
    if (loop)
        streamresp.complete = PlayStreamDone;
    else
        streamresp.complete = PlayStreamComplete;
    if (loop < 2)
        loop = 0;
    if (aud_stream_play(volume, loop != 0, mode, &streamresp) < -1) {
        ((void (*)())AudioEndGame)(lbl_00118980, lbl_00BEDB40);
        goto done;
    }
    set_stream_playing(1);
    ret = 1;
done:
    set_stream_looping(0);
    return ret;
}
void AudioStreamSetVolume(int vol)
{
    if (!NO_AUDIO && !NO_STREAM)
        aud_stream_volume(vol);
}

/* audio.5.c, non-matching: the original keeps play in ebx and tries in ebp
 * (ours swaps them) and doesn't align the retry loop; the code is otherwise
 * the same. The original calls AudioStillLoading here (AudioReplaceBank
 * inlines it). */
#pragma inline_depth(0)
int AudioLoadBank(int pidx, int bidx, int play, int attempt)
{
    char tbuf[0x40];
    int zFile;
    int loadval;
    int iFile;
    int res;
    int old;
    char osfile[0x100];
    int i, slot, tries, r;
    struct s_audpart *part;
    s_audbank *bank;

    if (NO_AUDIO)
        return 0;
    if (!NO_STREAM)
        AudioStreamStop();
    slot = -1;
    for (i = 0; i < 4; i++) {
        if (DcsLoadData[i].pidx < 0) {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return 0;
    res = 1;
    if (bidx < 0)
        bidx = 0;
    part = &CurMode->parts[pidx];
    bank = &AudioData->banks[part->bankidx[bidx]];
    if (bank->playing > 0 && bank->playing != 0xFFFF) {
        part->curbank = bidx;
        part->handle = bank->playing;
        return res;
    }
    bank->loaded = -1;
    bank->playing = 0;
    old = audQueMod;
    audQueMod = 1;
    sprintf(tbuf, lbl_00118998, bank);
    if (!FileMap(lbl_001189A0, tbuf, osfile, 0x100, &iFile, &zFile)) {
        ((void (*)())AudioEndGame)(lbl_001189A8, tbuf);
    } else {
        DcsLoadData[slot].attempt = attempt;
        DcsLoadData[slot].bidx = bidx;
        DcsLoadData[slot].pidx = pidx;
        DcsLoadData[slot].dcsresp.user = &DcsLoadData[slot];
        AudioLoading++;
        loadval = AudioLoading;
        DcsLoadData[slot].dcsresp.complete = AudioLoadComplete;
        tries = 0;
        r = aud_load_bank(osfile, iFile, zFile, &DcsLoadData[slot].dcsresp, play);
        while (r < 0) {
            ((void (*)())AudioEndGame)(lbl_001189C0, r);
            tries++;
            if (tries > 10000)
                FatalErrorC(lbl_001189DC, 0x8000);
            r = aud_load_bank(osfile, iFile, zFile, &DcsLoadData[slot].dcsresp, play);
        }
        if (play < 2) {
            while (loadval == AudioStillLoading(1)) {
                WDOG = 0;
                wait_vb(1);
            }
            if (bank->loaded < 0)
                res = 0;
        }
    }
    audQueMod = old;
    return res;
}
#pragma inline_depth()
#pragma auto_inline(on)

int AudioLoadBankDesc(char *pname, char *bname, int play)
{
    int p, b;
    struct s_audpart *part;
    if (NO_AUDIO)
        return 1;
    p = AudioFindPart(pname);
    part = &CurMode->parts[p];
    b = AudioFindBank(part, bname);
    return AudioLoadBank(p, b, play, 0);
}

void LoadAudioData(void)
{
#if GDL_PTR32
    AudioData = AllocFile(lbl_00118A04, lbl_001189F4);
    *(uintptr_t *)&AudioData->modes += (uintptr_t)AudioData;
    *(uintptr_t *)&AudioData->banks += (uintptr_t)AudioData;
    *(uintptr_t *)&AudioData->sounds += (uintptr_t)AudioData;
#else
    /* The file's offsets don't fit its pointer fields: read them into a
     * table of host pointers into the loaded file (audio.h). */
    static s_auddata data;
    s_auddata_file *f = (s_auddata_file *)AllocFile(lbl_00118A04, lbl_001189F4);

    data.nmodes = f->nmodes;
    data.nbanks = f->nbanks;
    data.unk08 = f->unk08;
    data.modes = (struct s_audmode *)((char *)f + f->modes);
    data.banks = (struct s_audbank *)((char *)f + f->banks);
    data.sounds = (struct s_audsound *)((char *)f + f->sounds);
    AudioData = &data;
#endif
}

/* Parked (docs/matching.md); audio.6.c builds it as a non-matching unit
 * (the register choice differs). */
int AudioSetMode(char *s)
{
    int tries, ret, j, i;
    CurMode = 0;
    for (tries = 0; tries < 2; tries++) {
        for (i = 0; i < AudioData->nmodes; i++) {
            if (!strncmp(AudioData->modes[i].name, s, 16)) {
                CurMode = &AudioData->modes[i];
                break;
            }
        }
        if (!CurMode)
            FatalErrorf(lbl_00118A0C, s);
        ret = 0;
        for (j = 0; j < CurMode->numparts; j++) {
            if (!(ret = AudioLoadBank(j, 0, 0, 0)))
                break;
        }
        if (ret)
            return ret;
        ((void (*)())AudioEndGame)(lbl_00118A2C);
        aud_init(0);
    }
    return ret;
}

/* Parked (docs/matching.md); audio.10.c builds it as a non-matching unit
 * (fcom for fld st(0)/fcomp, and the return blocks are laid out apart). */
int AudioAng(float *pos)
{
    float cosTheta;
    float v[3];
    float len;
    int pan;

    if (mono_flag || !pos)
        return 0x7F;
    v[0] = pos[0] - lbl_00BEB70C[0];
    v[1] = 0;
    v[2] = pos[2] - lbl_00BEB714;
    len = NormalVector(v);
    cosTheta = lbl_00BEB5E4[2] * v[2] + lbl_00BEB5E4[1] * v[1] + lbl_00BEB5E4[0] * v[0];
    len *= 0.05f;
    pan = (cosTheta * (len > 1.0 ? 1.0 : len) + 1.0) * 127.5;
    if (lbl_00BEB5E4[2] * v[0] > lbl_00BEB5E4[0] * v[2])
        pan = -pan;
    if (pan < -256)
        return -256;
    if (pan > 255)
        return 255;
    return pan;
}

float AudioVolMul(float *pos)
{
    double v;
    if (!pos)
        return 1.0f;
    v = 1.4 - DistanceToClosestPlayer(pos) * 0.02;
    return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}

unsigned short AudioTrackKill(int trackmask)
{
    unsigned int buf[2];
    int oldmod = audQueMod;
    unsigned int i;
    if (!AudioLoading && (trackmask & 0x1FFF)) {
        buf[1] = trackmask << 16;
        buf[0] = 0x55AE;
        audQueMod = 1;
        if (!NO_AUDIO)
            aud_mput(buf, 2);
        for (i = 0; i < 12; i++)
            if (trackmask & (1 << i))
                audioTrackData[i].pri = 0;
        if (oldmod == 0)
            audQueMod = 0;
        return 0;
    }
    return 0;
}

#define BANKOF(idx) ((short)((idx) >> 16))

void AudioClearTracks(int bidx)
{
    int i;
    int mask = 0;
    for (i = 0; i < 12; i++)
        if (BANKOF(audioTrackData[i].idx) == bidx)
            mask |= 1 << i;
    if (mask)
        AudioTrackKill(mask);
    for (i = 0; i < 32; i++)
        if (BANKOF(tempTrackData[i].idx) == bidx)
            tempTrackData[i].tid = 0;
}

int AudioSoundKill(int idx)
{
    int i;
    int mask = 0;
    for (i = 0; i < 12; i++)
        if (audioTrackData[i].idx == idx && audioTrackData[i].pri)
            mask |= 1 << i;
    if (mask)
        AudioTrackKill(mask);
    for (i = 0; i < 32; i++)
        if (tempTrackData[i].idx == idx && tempTrackData[i].pri)
            tempTrackData[i].tid = 0;
    return mask;
}

int AudioPriKill(int pri)
{
    int i;
    int mask = 0;
    for (i = 0; i < 12; i++)
        if (audioTrackData[i].pri == pri)
            mask |= 1 << i;
    if (mask)
        AudioTrackKill(mask);
    for (i = 0; i < 32; i++)
        if (tempTrackData[i].pri == pri)
            tempTrackData[i].tid = 0;
    return mask;
}

int AudioFindSoundTracks(int idx)
{
    int i;
    int mask = 0;
    for (i = 0; i < 12; i++)
        if (audioTrackData[i].idx == idx && audioTrackData[i].pri)
            mask |= 1 << i;
    return mask;
}

int AudioSoundExists(int idx)
{
    int i;
    for (i = 0; i < 12; i++)
        if (audioTrackData[i].idx == idx && audioTrackData[i].pri)
            return audioTrackData[i].tid;
    for (i = 0; i < 32; i++)
        if (tempTrackData[i].idx == idx && tempTrackData[i].pri)
            return tempTrackData[i].tid;
    return 0;
}

int AudioSoundPlaying(int idx)
{
    int i;
    for (i = 0; i < 12; i++)
        if (audioTrackData[i].idx == idx && vb_counter < audioTrackData[i].endtime)
            return 1;
    return 0;
}

int AudioPriExists(int pri)
{
    int i;
    int mask = 0;
    for (i = 0; i < 12; i++)
        if (audioTrackData[i].pri == pri)
            mask |= 1 << i;
    return mask;
}

int AudioFindTID(int tid)
{
    int i;
    int mask = 0;
    for (i = 0; i < 12; i++)
        if (audioTrackData[i].tid == tid && audioTrackData[i].pri)
            mask |= 1 << i;
    return mask;
}

static unsigned short AudioTrackVolSub(int trackmask, int vol)
{
    unsigned int buf[2];
    int oldmod = audQueMod;
    if (vol < 0)
        vol = 0;
    else if (vol > 255)
        vol = 255;
    if (!AudioLoading && (trackmask & 0x1FFF)) {
        buf[0] = 0x55AB;
        buf[1] = (vol & 0xFF) | (trackmask << 16);
        audQueMod = 1;
        if (!NO_AUDIO)
            aud_mput(buf, 2);
        if (oldmod == 0)
            audQueMod = 0;
        return 0;
    }
    return 0;
}

unsigned short AudioTrackVol(int trackmask, int vol)
{
    return AudioTrackVolSub(trackmask, volSFX * vol >> 8);
}

unsigned short AudioTrackMusicVol(int trackmask, int vol)
{
    return AudioTrackVolSub(trackmask, volMusic * vol >> 8);
}

unsigned short AudioTrackPan(int trackmask, int pan)
{
    unsigned int buf[2];
    int oldmod = audQueMod;
    if (mono_flag)
        pan = 0x7F;
    if (!AudioLoading && (trackmask & 0x1FFF)) {
        buf[0] = 0x55AC;
        buf[1] = (trackmask << 16) | (pan & 0xFFFF);
        audQueMod = 1;
        if (!NO_AUDIO)
            aud_mput(buf, 2);
        if (oldmod == 0)
            audQueMod = 0;
        return 0;
    }
    return 0;
}

GDL_STATIC void AudioTrackSet(struct DcsResp *dcsresp)
{
    int i;
    unsigned short mask = dcsresp->response >> 16;
    struct temptrackdata *tt = dcsresp->user;
    int idx = tt->idx;
    int snd = AudioData->banks[idx >> 16].first + (idx & 0xFFF);
    int bit;

    AudioData->sounds[snd].lastplay = vb_counter;
    for (i = 0; i < 12; i++) {
        bit = 1 << i;
        if (mask & bit) {
            audioTrackData[i].idx = idx;
            audioTrackData[i].pri = tt->pri;
            /* a plain read: the original loads the length before vb_counter */
            audioTrackData[i].endtime = AudioData->sounds[snd].length * 60.0f + *(unsigned int *)&vb_counter;
            audioTrackData[i].pos = tt->pos;
            audioTrackData[i].pri = tt->pri;
            audioTrackData[i].tid = tt->tid;
            update_chinfo(i, idx, tt->vol, tt->pan, tt->pri);
            if (!tt->tid || !tt->pri)
                AudioTrackKill(bit);
        }
    }
    tt->pri = 0;
    tt->tid = 0;
}

int EmptyTempTrack(void)
{
    int i;
    for (i = 0; i < 32; i++)
        if (!tempTrackData[i].pri)
            return i;
    return -1;
}

void AudioTempTrackSet(int ttrackidx, int idx, int vol, float *pos, int pan, int pri)
{
    if (pos)
        pan = AudioAng(pos);
    if (++tid_00133A08 > 0x3FFF)
        tid_00133A08 = 1;
    tempTrackData[ttrackidx].idx = idx;
    tempTrackData[ttrackidx].dcsresp.user = &tempTrackData[ttrackidx];
    tempTrackData[ttrackidx].vol = vol;
    tempTrackData[ttrackidx].pos = pos;
    tempTrackData[ttrackidx].pan = pan;
    tempTrackData[ttrackidx].dcsresp.complete = AudioTrackSet;
    tempTrackData[ttrackidx].pri = pri;
    tempTrackData[ttrackidx].tid = tid_00133A08;
}

/* Only audio_6b.c compiles the body,
 * so the other units do not inline it. */
/* AudioFindBank (0x18550) is parked (docs/matching.md); audio_1b.c builds
 * this body as a non-matching unit. */
#ifdef AUDIO_FIND_BANK_BODY
int AudioFindBank(struct s_audpart *part, char *bname)
{
    int i;

    for (i = 0; i < part->numbanks; i++) {
        s_audbank *bank = &AudioData->banks[part->bankidx[i]];
        if (!strncmp(bank->name, bname, 16))
            break;
    }
    if (i == part->numbanks) {
        NO_AUDIO = 1;
        return -1;
    }
    return i;
}
#endif

#ifdef AUDIO_TRACK_INIT_BODY
void AudioTrackInit(void)
{
    int i;
    for (i = 0; i < 12; i++)
        audioTrackData[i].pri = 0;
    for (i = 0; i < 32; i++)
        tempTrackData[i].pri = 0;
    for (i = 0; i < 4; i++)
        DcsLoadData[i].pidx = -1;
    {
        struct CH_INFO *ch = ch_info;
        for (i = 12; i != 0; i--, ch++) {
            ch->index = -1;
            ch->lastidx = -1;
            ch->num = 0;
            ch->frame = 0;
            ch->vol = 0;
            ch->pan = 0x7F;
            ch->pri = 0;
            ch->endframe = -1;
        }
    }
}
#endif

/* cl drops a call to AudioQueEmpty that is followed by a store to
 * audQueMod when it can see the body (it does in audio_init and
 * audio_stop_all, which get it inline); AudioReset keeps the call, so its unit
 * defines AUDIO_QUE_EXTERN. */
#ifdef AUDIO_QUE_EXTERN
void AudioQueEmpty(void);
#else
void AudioQueEmpty(void)
{
    int oldmod = audQueMod;
    audQueMod = 1;
    audQuePos[0] = 0;
    audQuePos[1] = 0;
    audQueEndtime[0] = 0;
    audQueEndtime[1] = 0;
    audQueLine = 0;
    if (!oldmod)
        audQueMod = 0;
}
#endif

#define QUE_EMPTY() do { int oldmod = audQueMod; audQueMod = 1; audQuePos[0] = 0; audQuePos[1] = 0; \
    audQueEndtime[0] = 0; audQueEndtime[1] = 0; audQueLine = 0; if (!oldmod) audQueMod = 0; } while (0)
extern struct audque audioQue[2][16];
void *memcpy(void *dst, const void *src, unsigned int n);
#ifndef _MSC_VER
void *memmove(void *dst, const void *src, unsigned int n);
#endif
extern int AudioTimeout;
extern int game_mode;
extern int attract_audio_flag;
extern int AudioResets;
extern int AudioPlayTimeout;
extern int AudioPlayError;
extern int AudioBlockNum;
extern int lbl_0013624C;
extern int lbl_00BED374;
extern float Time;
extern char lbl_00118868[];
extern char lbl_0011887C[];
extern char lbl_00118890[];
extern char lbl_00118A50[];
extern char lbl_00118A78[];
void aud_reset(void);
void aud_remove_bank(int handle);
void aud_stop_all_sounds(void);
int aud_mput_cb(unsigned int *buf, int n, struct DcsResp *resp);
void AudioTrackInit(void);
void AudioClearTracks(int bidx);

float AudioAnyQueAdd4(int que, int idx, int vol, int pan, int pri, float len, float maxdt)
{
    int old = audQueMod;
    float t;
    int i;
    int pos;
    int snd;
    if ((game_mode & 0x8000) && !attract_audio_flag)
        return 0;
    pos = audQuePos[que];
    if (pos >= 16)
        return 0;
    if (pos > 0) {
        t = audQueEndtime[que];
        if (t == 0.0)
            t = (float)vb_counter + audioQue[que][0].len;
        for (i = 1; i < pos; i++)
            t += audioQue[que][i].len;
        if (maxdt >= 0.0 && t - (float)vb_counter > maxdt * 60.0f)
            return 0;
    } else {
        t = (float)vb_counter;
    }
    if (idx >= 0) {
        snd = AudioData->banks[idx >> 16].first + (idx & 0xFFF);
        if (len <= 0.0)
            len = AudioData->sounds[snd].length * 60.0f;
        AudioData->sounds[snd].lastplay = t;
    }
    audioQue[que][pos].idx = idx;
    audioQue[que][pos].vol = vol;
    audioQue[que][pos].pan = pan;
    audioQue[que][pos].pri = pri;
    audioQue[que][pos].len = len;
    audQueMod = 1;
    audQuePos[que]++;
    if (!old)
        audQueMod = 0;
    return len;
}

float AudioQueAdd4(int idx, int vol, int pan, int pri, float len, float maxdt)
{
    return AudioAnyQueAdd4(0, idx, vol, pan, pri, len, maxdt);
}

void audio_init(void)
{
    audQueMod = 1;
    if (AuxLevels & 0x20) {
        NO_AUDIO = 1;
        NO_STREAM = 1;
        lbl_0013624C = 1;
    } else if (!NO_AUDIO) {
        aud_init(0);
    }
    AudioLoading = 0;
    AudioTrackInit();
    QUE_EMPTY();
    AudioSetMode(lbl_00118868);
    AudioErr = 0;
    AudioLoadError = 0;
    AudioTimeout = 0;
    AudioBusy = 0;
    AudioBlockNum = 0;
    if (!NO_AUDIO) {
        set_stream_playing(0);
        set_stream_looping(0);
        streamresp.status = 0;
        aud_set_output_mode(mono_flag == 0);
    }
    audQueMod = 0;
}

void AudioReset(int force)
{
    int timeout = 0;
    int i;
    if (NO_AUDIO)
        return;
    if (!force) {
        if (!AudioErr && !AudioTimeout && !AudioLoadError)
            return;
        AudioResets++;
    }
    AudioErr = 0;
    AudioTimeout = 0;
    AudioPlayTimeout = 0;
    AudioLoadError = 0;
    AudioPlayError = 0;
    audQueMod = 1;
    aud_reset();
    AudioUnloadAll();
    while (aud_poll(0) != 1) {
        timeout++;
        if (timeout > 400000000.0) {
            AudioTimeout++;
            ((void (*)())AudioEndGame)(lbl_0011887C);
            return;
        }
    }
    AudioLoading = 0;
    AudioTrackInit();
    AudioQueEmpty();
    AudioBlockNum = 0;
    audQueMod = 0;
    set_stream_playing(0);
    set_stream_looping(0);
    streamresp.status = 0;
    lbl_00BED374 = -1;
    for (i = 0; i < CurMode->numparts; i++) {
        if (!AudioLoadBank(i, CurMode->parts[i].curbank, 0, 0))
            AudioLoadError++;
    }
}

void AudioUnloadPart(char *pname)
{
    int bidx;
    int pidx;
    int i;
    struct s_audpart *part;
    struct s_audpart *p;
    s_audbank *bank;
    if (NO_AUDIO)
        return;
    pidx = AudioFindPart(pname);
    part = &CurMode->parts[pidx];
    if (part->curbank >= 0) {
        bidx = part->bankidx[part->curbank];
        bank = &AudioData->banks[bidx];
        if (bank->playing > 0 && bank->playing != 0xFFFF) {
            for (i = CurMode->numparts - 1; i >= 0; i--) {
                p = &CurMode->parts[i];
                if (i != pidx && bidx == p->bankidx[p->curbank]) {
                    ((void (*)())AudioEndGame)(lbl_00118890);
                    break;
                }
            }
            if (i < 0) {
                AudioClearTracks(bidx);
                aud_remove_bank(bank->loaded);
                bank->loaded = 0;
                bank->playing = 0;
            }
        }
        part = &CurMode->parts[pidx];
        part->curbank = -1;
        part->handle = -1;
    }
}

int AudioReplaceBank(char *pname, char *bname, int play)
{
    int pidx;
    int bidx;
    struct s_audpart *part;
    if (NO_AUDIO)
        return 1;
    pidx = AudioFindPart(pname);
    part = &CurMode->parts[pidx];
    bidx = AudioFindBank(part, bname);
    if (part->curbank == bidx)
        return 2;
    while (AudioStillLoading(1)) {
        WDOG = 0;
        wait_vb(1);
    }
    if (part->curbank == bidx)
        return 2;
    AudioUnloadPart(pname);
    return AudioLoadBank(pidx, bidx, play, 0);
}

unsigned short AudioTrack4(int track, int idx, int vol, float *pos, int pan, int pri)
{
    unsigned int ack;
    unsigned int buf[4];
    int old = audQueMod;
    int i;
    unsigned int base;
    unsigned int snd;
    unsigned int chan;
    ack = 0;
    if (!AudioLoading && AudioBusy >= 0) {
        base = AudioData->banks[idx >> 16].playing;
        if (base != 0) {
            if (base == 0xFFFF)
                return 0;
            snd = (idx & 0xFFF) + base;
            chan = track >= 0 ? (track & 0x1FFF) | 0x8000 : pri;
            vol = (volSFX * vol) >> 8;
            audQueMod = 1;
            if (mono_flag)
                pan = 0x7F;
            buf[0] = snd;
            buf[1] = (vol << 16) | (pan & 0xFFFF);
            buf[2] = chan;
            i = EmptyTempTrack();
            if (i >= 0 && !NO_AUDIO) {
                AudioTempTrackSet(i, idx, vol, pos, pan, pri);
                ack = tempTrackData[i].tid;
                if (aud_mput_cb(buf, 3, &tempTrackData[i].dcsresp) <= 0) {
                    AudioErr |= 2;
                    tempTrackData[i].pri = 0;
                    tempTrackData[i].tid = 0;
                }
            }
            if (!old)
                audQueMod = 0;
        } else {
            ((void (*)())AudioEndGame)(lbl_00118A50, AudioData->banks[idx >> 16].name,
                &AudioData->sounds[AudioData->banks[idx >> 16].first + (idx & 0xFFF)]);
            AudioData->banks[idx >> 16].playing = 0xFFFF;
            return 0;
        }
    } else if (track < 0 && pos == 0) {
        AudioAnyQueAdd4(0, idx, vol, pan, pri, -1.0f, 2.0f);
    }
    return (unsigned short)ack;
}

unsigned short AudioSFX(int idx, float *pos, int svol, int pri)
{
    int pan;
    if ((game_mode & 0x8000) && !attract_audio_flag)
        return 0;
    if (idx < 0)
        return 0;
    pan = AudioAng(pos);
    return AudioTrack4(-1, idx, svol, pos, pan, pri);
}

unsigned short AudioSFX2(int idx, int pan, int svol, int pri)
{
    if ((game_mode & 0x8000) && !attract_audio_flag)
        return 0;
    if (idx < 0)
        return 0;
    return AudioTrack4(-1, idx, svol, 0, pan, pri);
}

unsigned short AudioSFX3(int idx, float *pos, int svol, int pri)
{
    float volmul;
    int pan;
    if ((game_mode & 0x8000) && !attract_audio_flag)
        return 0;
    if (idx < 0)
        return 0;
    volmul = AudioVolMul(pos);
    if (volmul <= 0.0)
        return 0;
    pan = AudioAng(pos);
    return AudioTrack4(-1, idx, (int)(svol * volmul), pos, pan, pri);
}

void AudioFX(int idx, int svol, int pri)
{
    AudioTrack4(-1, idx, svol, 0, 0x7F, pri);
}

unsigned short AudioLOOP(int idx, float *pos, int svol, int pri)
{
    if ((game_mode & 0x8000) && !attract_audio_flag)
        return 0;
    return AudioTrack4(-1, idx, svol, pos, AudioAng(pos), pri);
}

void audio_stop_all(void)
{
    audQueMod = 1;
    aud_stop_all_sounds();
    QUE_EMPTY();
    AudioTrackKill(0x1FFF);
    AudioTrackInit();
    audQueMod = 0;
}

/* Not inlined into AudioStillPlaying. */
#pragma auto_inline(off)
int AudioQueUpdate(void)
{
    int res = 0;
    int q;
    int pos;
    if (NO_AUDIO)
        return 0;
    if (!AudioLoading && !audQueMod) {
        for (q = 0; q < 2; q++) {
            pos = audQuePos[q];
            if (pos > 0) {
                res = 1;
                if (audQueEndtime[q] == 0.0) {
                    if (audioQue[q][0].idx >= 0)
                        AudioTrack4(-1, audioQue[q][0].idx, audioQue[q][0].vol, 0,
                                    audioQue[q][0].pan, audioQue[q][0].pri);
                    audQueEndtime[q] = (float)vb_counter + audioQue[q][0].len;
                } else if ((float)vb_counter >= audQueEndtime[q]) {
                    if (pos > 1)
#ifdef _MSC_VER
                        memcpy(&audioQue[q][0], &audioQue[q][1], (audQuePos[q] - 1) * sizeof(struct audque));
#else
                        /* The queue moves down one entry: the ranges overlap,
                         * which the original's forward copy handles and
                         * memcpy doesn't promise to. */
                        memmove(&audioQue[q][0], &audioQue[q][1], (audQuePos[q] - 1) * sizeof(struct audque));
#endif
                    audQueEndtime[q] = 0;
                    audQuePos[q] = pos - 1;
                }
            }
        }
    }
    return res;
}
#pragma auto_inline(on)

int AudioStillPlaying(int dtime)
{
    float endtime;
    int i;
    WDOG = 0;
    if (NO_AUDIO)
        return 0;
    aud_poll(1.0f);
    if (AudioQueUpdate()) {
        AudioPlayTimeout += dtime;
        if (AudioPlayTimeout > 50000000) {
            ((void (*)())AudioEndGame)(lbl_00118A78);
            AudioPlayError++;
            return 0;
        }
        return 1;
    }
    for (i = 0; i < 12; i++) {
        endtime = audioTrackData[i].endtime;
        if (audioTrackData[i].idx && endtime > 0 && Time < endtime) {
            AudioPlayTimeout = 0;
            return 0;
        }
    }
    AudioPlayTimeout = 0;
    return 0;
}
