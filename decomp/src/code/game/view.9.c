/* code\game\view.c, DispAudioMenu (0x8B7B0-0x8BBB9): the audio viewer's
 * three lists, modes, parts with their banks, and the bank's sounds, each
 * scrolled to keep the pick in view. A PDB static without arguments,
 * global here as the AudioMenu unit calls it. Non-matching: the logic and
 * frame agree, but registers and stack slots differ, and cl folds the
 * sounds list's row counter y into i (likely the cl 13.00.9254 vs 9466
 * gap). */

#include "game/audio.h"
#include "game/view.h"

int sprintf(char *buf, const char *fmt, ...);

extern s_auddata *AudioData;
extern int AudViewModeIdx;
extern int AudViewPartIdx;
extern int AudViewSoundIdx;
extern int AudViewBankIdx;
extern int AudViewSubMenu;
extern char lbl_0012BF8C[];
extern char lbl_0012BF94[];
extern char lbl_0012BF9C[];
extern char lbl_0012BFA4[];
extern char lbl_0012BFBC[];
extern char lbl_0012BFD4[];

void DispAudioMenu(void)
{
    int selcolor;
    int ymax;
    struct s_audpart *part;
    char buf[0x80];
    int ymin, y;
    int p;
    struct s_audmode *mode;
    struct s_audbank *bank;
    struct s_audsound *snd;
    int i, n;

    selcolor = AudViewSubMenu == 0 ? 0xFFFF00 : 0xFF00;
    for (i = 0; i < AudioData->nmodes; i++) {
        mode = &AudioData->modes[i];
        sprintf(buf, lbl_0012BF8C, mode->name);
        xyechofc(i == AudViewModeIdx ? selcolor : 0xFFFFFF, 2, i + 5, buf);
    }

    mode = &AudioData->modes[AudViewModeIdx];
    selcolor = AudViewSubMenu == 1 ? 0xFFFF00 : 0xFF00;
    y = -1;
    n = 0;
    for (p = 0; p < mode->numparts; p++) {
        for (i = 0; i < mode->parts[p].numbanks; i++) {
            if (p == AudViewPartIdx && i == AudViewBankIdx)
                y = n;
            n++;
        }
        n++;
    }
    ymin = y - 15 > 0 ? y - 15 : 0;
    ymax = ymin + 29;
    if (ymax >= n) {
        ymax = n - 1;
        ymin = ymax - 29 > 0 ? ymax - 29 : 0;
    }
    y = 0;
    for (p = 0; p < mode->numparts; p++) {
        part = &mode->parts[p];
        if (y >= ymin && y <= ymax) {
            sprintf(buf, lbl_0012BF94, part->name);
            xyechofc(p == AudViewPartIdx ? selcolor : 0xFFFFFF, 10, y - ymin + 5, buf);
        }
        y++;
        for (i = 0; i < part->numbanks; i++, y++) {
            if (y >= ymin && y <= ymax) {
                sprintf(buf, lbl_0012BF9C, AudioData->banks[part->bankidx[i]].name);
                xyechofc(p == AudViewPartIdx && i == AudViewBankIdx ? selcolor : 0xFFFFFF, 10,
                         y - ymin + 5, buf);
            }
        }
    }
    for (; y < 30; y++)
        xyechofc(0xFFFFFF, 10, y + 5, lbl_0012BFA4);

    part = &AudioData->modes[AudViewModeIdx].parts[AudViewPartIdx];
    bank = &AudioData->banks[part->bankidx[AudViewBankIdx]];
    snd = &AudioData->sounds[bank->first];
    selcolor = AudViewSubMenu == 2 ? 0xFFFF00 : 0xFF00;
    ymin = AudViewSoundIdx - 15 > 0 ? AudViewSoundIdx - 15 : 0;
    ymax = ymin + 29;
    if (ymax >= bank->nsounds) {
        ymax = bank->nsounds - 1;
        ymin = ymax - 29 > 0 ? ymax - 29 : 0;
    }
    y = 0;
    for (i = 0; i < bank->nsounds; i++, snd++, y++) {
        if (y >= ymin && y <= ymax) {
            sprintf(buf, lbl_0012BFBC, snd->name, (part->bankidx[AudViewBankIdx] & 0x7FFF) << 16 | i,
                    snd->length);
            xyechofc(i == AudViewSoundIdx ? selcolor : 0xFFFFFF, 25, i - ymin + 5, buf);
        }
    }
    for (; y < 30; y++)
        xyechofc(0xFFFFFF, 25, y + 5, lbl_0012BFD4);
}
