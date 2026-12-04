#include "gdl_datarun.h"
float lbl_00115040 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_shell3d_g3dutils_c)
{
    put(0x00115040, GDL_K_FLOAT, 0x4, (void *)&lbl_00115040, sizeof(lbl_00115040));
}
