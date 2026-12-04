#include "gdl_datarun.h"
float lbl_00114DEC = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_mb_main_c)
{
    put(0x00114DEC, GDL_K_FLOAT, 0x4, (void *)&lbl_00114DEC, sizeof(lbl_00114DEC));
}
