#include "gdl_datarun.h"
float lbl_00115030 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_pb_texture_c)
{
    put(0x00115030, GDL_K_FLOAT, 0x4, (void *)&lbl_00115030, sizeof(lbl_00115030));
}
