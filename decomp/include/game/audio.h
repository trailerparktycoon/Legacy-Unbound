/* code\game\audio.c */
#ifndef GAME_AUDIO_H
#define GAME_AUDIO_H

#include "shared/gdl_int.h"

void AudioFX(int idx, int svol, int pri);

/* Named in the PDB, but sounds_6.c and sounds_8.c already reference these by
 * address, so symbols.txt keeps the lbl_ names (symbols_manual.txt has the
 * evidence). */
#define volMusic lbl_001186AC
#define mono_flag lbl_00BEDA90
#define AudioLoading lbl_00BEDA94

/* The PDB has no types for the loaded sound tables; these layouts come
 * from the offsets audio.c uses. s_audpart is the PDB's. */
typedef struct s_audsound {
    char name[16];      /* 0x00 */
    int id;             /* 0x10 */
    float length;       /* 0x14 */
    float lastplay;     /* 0x18 */
} s_audsound; /* 0x1C */

typedef struct s_audbank {
    char file[16];      /* 0x00 */
    char name[16];      /* 0x10 */
    int unk20;          /* 0x20 */
    short nsounds;      /* 0x24 */
    short first;        /* 0x26 */
    short loaded;       /* 0x28 */
    unsigned short playing; /* 0x2A */
} s_audbank; /* 0x2C */


struct s_audpart {
    char name[16];      /* 0x00 */
    int size;           /* 0x10 */
    int maxsounds;      /* 0x14 */
    int numbanks;       /* 0x18 */
    int bankidx[64];    /* 0x1C */
    int curbank;        /* 0x11C */
    int handle;         /* 0x120 */
}; /* 0x124 */

typedef struct s_audmode {
    char name[16];             /* 0x00 */
    int numparts;              /* 0x10 */
    struct s_audpart parts[32]; /* 0x14 */
} s_audmode; /* 0x2494 */

typedef struct s_auddata {
    int nmodes;                /* 0x00 */
    int nbanks;                /* 0x04 */
    int unk08;                 /* 0x08 */
    struct s_audmode *modes;   /* 0x0C */
    struct s_audbank *banks;   /* 0x10 */
    struct s_audsound *sounds; /* 0x14 */
} s_auddata;

/* The file as it is on the disc: modes, banks and sounds are offsets from its
 * start. The 32-bit builds rebase them in place (LoadAudioData), so the file
 * is the s_auddata; with wider pointers LoadAudioData fills an s_auddata of
 * its own from it. */
typedef struct s_auddata_file {
    int nmodes;                /* 0x00 */
    int nbanks;                /* 0x04 */
    int unk08;                 /* 0x08 */
    uint32_t modes;            /* 0x0C */
    uint32_t banks;            /* 0x10 */
    uint32_t sounds;           /* 0x14 */
} s_auddata_file;

/* audio.c's channel table and play queues (ch_info, audioQue), from the
 * offsets audio.c uses; src/bss/code/game/audio.c defines them with these. */
struct CH_INFO {
    int index;      /* 0x00 */
    int lastidx;    /* 0x04 */
    int num;        /* 0x08 */
    int frame;      /* 0x0C */
    int vol;        /* 0x10 */
    int pan;        /* 0x14 */
    int pri;        /* 0x18 */
    int endframe;   /* 0x1C */
};

struct audque {
    int idx;    /* 0x00 */
    int vol;    /* 0x04 */
    int pan;    /* 0x08 */
    int pri;    /* 0x0C */
    float len;  /* 0x10 */
}; /* 0x14 */

#endif
