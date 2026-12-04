#include "gdl_datarun.h"
float lbl_00114DE0[3] = {GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE};

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_mb_lights_c)
{
    put(0x00114DE0, GDL_K_FLOAT, 0x4, (void *)&lbl_00114DE0[0x0], sizeof(lbl_00114DE0[0x0]));
    put(0x00114DE4, GDL_K_FLOAT, 0x4, (void *)&lbl_00114DE0[0x1], sizeof(lbl_00114DE0[0x1]));
    put(0x00114DE8, GDL_K_FLOAT, 0x4, (void *)&lbl_00114DE0[0x2], sizeof(lbl_00114DE0[0x2]));
}
