/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */
#include "game/newcam.h"

unsigned char lbl_00BEC9C0[0x400] = {0};
struct bosscam_data *BossCamData = 0; /* level_data->bosscam (bosscam.1b.c) */
__declspec(align(32)) unsigned char GameCam[0x60] = {0};
unsigned char pvd_mask[0x4] = {0};
__declspec(align(32)) struct newcam BossCamera = {0}; /* the type bosscam.c uses */
unsigned char piv_xpt[0xC] = {0};
unsigned char pvd_minplane[0x4] = {0};
unsigned char trig_cam_mat[0x40] = {0};
struct newcam *BossCam = 0; /* a pointer where C uses it */
struct worldobj *trig_cam_wobj = 0; /* the triggering object */
