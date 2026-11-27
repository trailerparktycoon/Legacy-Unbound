/* code\game\view.c, first unit: DoAudioView and InitAudioView
 * (0x8B6F0-0x8B7B0), the audio viewer's helpers. The rest of the file (the
 * debug viewer menus) is still asm; AudSetMasterVol before them takes its
 * argument in eax and waits for AudioMenu. Both are static in the PDB and
 * global here, as asm calls them. */

struct view_audpart {
    char name[16];
    int size;
    int maxsounds;
    int numbanks;
    int bankidx[64];
    int curbank;
    int handle;
}; /* 0x124 */

struct view_audmode {
    char name[16];
    int numparts;
    struct view_audpart parts[0x20];
}; /* 0x2494 */

struct view_auddata {
    int unk00[3];
    struct view_audmode *modes;      /* 0x0C */
};

unsigned short AudioTrack4(int track, int idx, int vol, float *pos, int pan, int pri);
void audio_init(void);
void AudioEndGame(void);

extern struct view_auddata *AudioData;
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

/* Plays the selected sound: the bank comes from the selected mode and part. */
unsigned short DoAudioView(void)
{
    int idx;

    idx = AudioData->modes[AudViewModeIdx].parts[AudViewPartIdx].bankidx[AudViewBankIdx] << 16
          | AudViewSoundIdx;
    return AudioTrack4(AudViewTrack, idx, AudViewVolume, 0, AudViewPan, AudViewPriority);
}

void InitAudioView(void)
{
    AudViewBankIdx = 0;
    AudViewVolume = 0x7f;
    AudViewPan = 0x7f;
    AudViewSoundIdx = 0;
    AudViewPartIdx = 0;
    AudViewModeIdx = 0;
    AudViewSubMenu = 2;
    AudViewSubMenu2 = 0;
    AudViewMasterVol = -1;
    AudViewTrack = -1;
    AudViewPriority = 0;
    AudViewTrackMask = 0;
    AudViewTestMode = 0;
    audio_init();
    AudioEndGame(); /* an empty function the link folded several into */
}