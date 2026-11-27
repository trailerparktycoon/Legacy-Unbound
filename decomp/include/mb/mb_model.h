/* Declarations shared by the code\mb\mb_model.c units (layouts from
 * shell3D.pdb). */
#ifndef MB_MB_MODEL_H
#define MB_MB_MODEL_H

#include "mb/ml_lane.h"
#include "mb/mb_objects.h"
#include "mb/mb_pbview.h"
#include "shared/mb_model.h"

int toupper(int c);
int strncmp(const char *a, const char *b, unsigned int n);
char *strncpy(char *dst, const char *src, unsigned int n);
void *bsearch(const void *key, const void *base, unsigned int num,
              unsigned int width, int (*cmp)(const void *, const void *));

struct fileinfo {
    void (*complete)();
    char *destbuf;
    int destbufsize;
    int bytes_read;
    int done;           /* enum FinfoState */
    int cmd;            /* enum FileCmds */
    int file_len;
    int fd;
    char filename[0x100];
    int compressed;
    char *comp_buff;
    int decomp_size;
};

/* A background model load in progress. */
struct modelinfo {
    struct fileinfo *objects;
    struct fileinfo *textures;
    struct fileinfo *lightmaps;
    int state;
    int done;
    int counter;
};

int MLMReadFile(const char *dir, const char *name, int maxsize,
                unsigned int *dest);
int FileSize(const char *dir, const char *name);
void *AllocMem(int amount);
void *GetMemBase(void);
int BytesFree(void);
void FreeUnlockedMem(int level);
void LockMem(int level);
struct fileinfo *StartFileRead(const char *dir, const char *name,
                               int XXXstart, int destbufsize, char *destbuf,
                               void (*complete)());
void FatalErrorf(const char *fmt, ...);
void MBSetObject(struct mbnode *node, int mbidx);
struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent,
                           unsigned int flags);
void MBResetFonts(void);
void MBResetUnlockedFonts(int level);
void MBLockFonts(int level);
void MBTreeInit(void);
void MBInitStats(void);
void MBInitPsys(void);
void pbRemoveAllTextures(int level);
void pbSetupTexture(int model);
unsigned int pbGetTime(void);
void pbSetTime(unsigned int Time);

int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
int MBOX_FindTexture_Sub(char *name, struct TEXDEF **tex, int mbidx_min,
                         int mbidx_max, int err);
int MBOX_AllocModelMem(int geosize, int texsize, char *desc);
int MBOX_AllocModel(char *dir);
void SetupModel(int model, char *name);
void MBLoadTexturesWait(char *dir, int model);

extern int ITime;
extern int lbl_00B891A0;        /* bytes allocated from the base (ml_mem.c) */

/* File statics and globals of mb_model.c, unnamed in symbols.txt. */
#define sGeoFileName lbl_00114E20       /* "objects.ps2" */
#define sTexFileName lbl_00114E2C       /* "textures.ps2" */
#define bg_model lbl_00BA697C
#define model_name lbl_00BA6980
#define model_info lbl_00BA6C20
#define lock_model_count lbl_00BA6E20
#define model_count lbl_00BA6E80
extern const char lbl_00114E20[];
extern const char lbl_00114E2C[];
extern int lbl_00BA697C;
extern char lbl_00BA6980[0x15][0x20];
extern struct modelinfo lbl_00BA6C20[0x15];
extern int lbl_00BA6E20[0x18];
extern int lbl_00BA6E80;

#define MODELS(p) ((MBV_MODEL *)(p)->model_p)

#endif
