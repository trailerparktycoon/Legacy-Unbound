/* code\mb\ml_timer.c: types and globals shared by its units */
#ifndef MB_ML_TIMER_H
#define MB_ML_TIMER_H

typedef struct TIMERFYB {
    unsigned int frame;
    unsigned int count;
    unsigned int current;
    unsigned int last_frame;
} TIMERFYB;

typedef struct TIMERDESCFYB {
    char name[0x10];
    int level;
    unsigned int color;
    unsigned int precision;
} TIMERDESCFYB;

struct blitinst;

void xyechofc1(int color, int x, int y, const char *fmt, ...);
struct blitinst *MBNewTempQuad(void);
void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetColor(struct blitinst *blit, unsigned int color);

extern int XYPrintBlackBG;
extern TIMERDESCFYB *extern_timerFYB_descs;
extern TIMERFYB TimersFYB[0x18];
extern int EnableTimers;
extern TIMERFYB *extern_timersFYB;
extern struct blitinst **extern_timerblits;
extern int extern_num;

#endif
