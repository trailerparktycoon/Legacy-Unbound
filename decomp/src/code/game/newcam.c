/* code\game\newcam.c, CamReset and DebugCamInit, with newcam.obj's .data
 * and .bss as real statics (CamReset needs ZOOM_FRAMES, MAX_ZOOM_FRAMES and
 * CamAvgPosArrow static): the whole file is in newcam_all.h. */
#define NEWCAM_OWN_DATA
#include "newcam_all.h"
