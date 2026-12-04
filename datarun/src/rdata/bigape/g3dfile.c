#include "gdl_datarun.h"
float lbl_00115050 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_bigape_g3dfile_c)
{
    put(0x00115050, GDL_K_FLOAT, 0x4, (void *)&lbl_00115050, sizeof(lbl_00115050));
}
