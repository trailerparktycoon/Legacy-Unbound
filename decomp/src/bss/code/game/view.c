/* Uninitialised data of code/game/view.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "shared/objgrp.h"

unsigned int view_levels[0x4] = {0};
float objpyr[0x3] = {0};
int whichtex[0x10] = {0};
int AudViewPriority = 0;
int AudViewSoundIdx = 0;
int natreelists = 0;
int AudViewPartIdx = 0;
unsigned int view_edges[0x4] = {0};
int inputdelay = 0;
int bgcolor = 0;
struct mbnode *objnode = 0; /* PDB type */
struct atree atree = {0}; /* PDB type (shared/objgrp.h) */
int anim_frame[0x100] = {0};
int AudViewModeIdx = 0;
int whichobject[0x10] = {0};
int whichatree[0x18] = {0};
int AudViewVolume = 0;
struct blitinst *view_mipblits[0x8] = {0}; /* PDB type */
int AudViewBankIdx = 0;
int nextdelay = 0;
unsigned int view_rep_edges[0x4] = {0};
unsigned short ack_001381DC = 0;
struct atreeheader *oldheader = 0; /* PDB type */
int texwhiteon = 0;
float waittime_001381E8 = 0;
struct blitinst *view_blit = 0; /* PDB type */
int MenuPrev = 0;
int mbmodels = 0;
int worldloaded = 0;
int AudViewPan = 0;
int MenuActive = 0;
float atree_frame = 0;
int whichseq[0x18] = {0};
int AudViewMasterVol = 0;
float ambient_add = 0;
int TexWhite = 0;
int animseqidx = 0;
int AudViewSubMenu = 0;
int objanimidx = 0;
float objpos[0x3] = {0};
int AudViewTrackMask = 0;
int AudViewTestMode = 0;
int AudViewSubMenu2 = 0;
int MenuSelect = 0;
struct blitinst *view_bgblit = 0; /* PDB type */
struct polyinst *view_polys[0x8] = {0}; /* PDB type */
int AudViewTrack = 0;
int whichmodel = 0;
int tex_poly_mode = 0;
struct ROMTEX *last_seealpha = 0; /* PDB type */
