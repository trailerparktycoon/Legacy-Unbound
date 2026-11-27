/* code\game\bosscam.c: GameCameraInit (0x1E550-0x1E570), clearing the game
 * camera. The PDB has no type for GameCam; it is 0x60 bytes of words.
 * Matches with the lbl_00134210 store before the memset (the other order
 * loads eax before ecx and stores the 0 after the rep stosd). */
void *memset(void *dst, int c, unsigned int n);
#pragma intrinsic(memset)

struct gamecam {
    unsigned int w[0x18];
};

extern struct gamecam GameCam;
extern float lbl_00134210;

void GameCameraInit(void)
{
    lbl_00134210 = 0;
    memset(&GameCam, 0, sizeof(GameCam));
}
