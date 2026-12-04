#include "gdl_datarun.h"
float lbl_00115058 = GDL_XBE_VALUE;
float lbl_0011505C = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_bigape_g3dmath3d_c)
{
    put(0x00115058, GDL_K_FLOAT, 0x4, (void *)&lbl_00115058, sizeof(lbl_00115058));
    put(0x0011505C, GDL_K_FLOAT, 0x4, (void *)&lbl_0011505C, sizeof(lbl_0011505C));
}
