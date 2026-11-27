/* code\game\main.c: start-up, the movie test loop and GauntletMain. */
#ifndef GAME_MAIN_H
#define GAME_MAIN_H

#include "shared/fakelib.h"

/* The debug prints (and one other three-argument debug call shared with
 * MBInit) are empty in the retail build; /OPT:ICF folded them into the one
 * copy symbols.txt calls AudioEndGame. */
#define printf ((void (*)())AudioEndGame)
#define MAIN_EMPTY_FN ((void (*)())AudioEndGame)

int sprintf(char *buf, const char *fmt, ...);

void main_init(char **argv);
void test_movies(void);
void DefunctThreads(unsigned int Flags);

void default_options(void);
void ResetClock(void);
void InitMemHandler(void);
void init_psx2(char *elf);
void AdsAllocBuffer(void);
void pbLoadPalettes(void);
void InitErrors(int errline, int max_scroll_err);
void text_init(void);
void MBInit(void);
void LoadAudioData(void);
void InitControls(void);
void MBWindowSetHang(float hangle);
void LockModels(int level);
int BytesFree(void);
void LockMem(int level);
void FreeUnlockedMem(int level);
void PlayVQMovie(char *strFilename);
void pbPulseTime(void);
void serve_io(void);
void adsPoll(void);

extern int MEM_BYTES;
extern unsigned __int64 AuxLevels;
extern unsigned __int64 OptionEdges;

/* main.c data (asm .data for now). */
extern int dbg_test_movies;
extern int test_movie_idx1;
extern int test_movie_idx2;
extern char *movie_list1[7];  /* test_movies' static locals */
extern char *movie_list2[26];

#endif
