#include "gdl_datarun.h"
float lbl_0011503C = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_shell3d_g3d_c)
{
    put(0x0011503C, GDL_K_FLOAT, 0x4, (void *)&lbl_0011503C, sizeof(lbl_0011503C));
}
