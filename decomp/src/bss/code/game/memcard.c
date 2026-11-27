/* Uninitialised data of code/game/memcard.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int iBackPollPort = 0;
int iBackPollCountdown = 0;
unsigned char bBackPollPending = 0;
int iBackPollSlot = 0;
int backpollCheck_type = 0;
void *pfnIdle = 0;
char mem_slot_str[0x10] = {0};
int backpollCheck_format = 0;
int lbl_00136294 = 0;
int vmu_update_counter = 0;
