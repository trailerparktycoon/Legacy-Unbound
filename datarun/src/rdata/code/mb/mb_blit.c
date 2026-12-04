#include "gdl_datarun.h"
float lbl_00114DD0 = GDL_XBE_VALUE;
double _real_bfe0000000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_mb_blit_c)
{
    put(0x00114DD0, GDL_K_FLOAT, 0x4, (void *)&lbl_00114DD0, sizeof(lbl_00114DD0));
    put(0x00114DD8, GDL_K_FLOAT, 0x8, (void *)&_real_bfe0000000000000, sizeof(_real_bfe0000000000000));
}
