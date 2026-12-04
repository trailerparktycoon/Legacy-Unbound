#include "gdl_datarun.h"
float lbl_00115048 = GDL_XBE_VALUE;
float _real_477fff00 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_shell3d_gcontrolpads_c)
{
    put(0x00115048, GDL_K_FLOAT, 0x4, (void *)&lbl_00115048, sizeof(lbl_00115048));
    put(0x0011504C, GDL_K_FLOAT, 0x4, (void *)&_real_477fff00, sizeof(_real_477fff00));
}
