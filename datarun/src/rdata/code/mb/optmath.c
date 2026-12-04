#include "gdl_datarun.h"
float lbl_00114FF8 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_optmath_c)
{
    put(0x00114FF8, GDL_K_FLOAT, 0x4, (void *)&lbl_00114FF8, sizeof(lbl_00114FF8));
}
