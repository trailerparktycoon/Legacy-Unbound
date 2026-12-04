#include "gdl_datarun.h"
float lbl_0011506C = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_bigape_g3drendercontext_c)
{
    put(0x0011506C, GDL_K_FLOAT, 0x4, (void *)&lbl_0011506C, sizeof(lbl_0011506C));
}
