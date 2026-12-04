#include "gdl_datarun.h"
float lbl_00115044 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_shell3d_g3dworld_c)
{
    put(0x00115044, GDL_K_FLOAT, 0x4, (void *)&lbl_00115044, sizeof(lbl_00115044));
}
