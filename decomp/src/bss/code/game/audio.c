/* Uninitialised data of code/game/audio.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "game/audio.h"

int AudioBlockNum = 0;
struct audque audioQue[2][16] = {0}; /* PDB struct __unnamed[0x10][0x2]; struct audque (game/audio.h) */
int WDOG = 0;
float audQueEndtime[0x2] = {0};
struct CH_INFO ch_info[12] = {0}; /* PDB type (game/audio.h) */
unsigned short tid_00133A08 = 0;
/* PDB DcsResp (as audio_whole.c declares it): a stream request's reply. */
struct DcsResp {
    unsigned long handle;               /* 0x00 */
    volatile int status;                /* 0x04 */
    volatile unsigned int response;     /* 0x08 */
    void *complete;                     /* 0x0C */
    void *user;                         /* 0x10 */
    void *user2;                        /* 0x14 */
};
struct DcsResp streamresp = {0};
int audQuePos[0x2] = {0};
int audQueLine = 0;
unsigned int NO_AUDIO = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int NO_STREAM = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int attract_audio_flag = 0; /* a global; type not in the PDB, size from the next symbol */
struct s_auddata *AudioData = 0; /* not in the PDB; LoadAudioData points it at the loaded audio data (game/audio.h) */
unsigned int AudioLoadTimeout = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int AudioPlayTimeout = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int AudioPlayError = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int AudioErr = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int AudioResets = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int AudioLoadError = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int AudioTimeout = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int AudioBusy = 0; /* a global; type not in the PDB, size from the next symbol */
