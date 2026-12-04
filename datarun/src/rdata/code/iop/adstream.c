#include "gdl_datarun.h"
int lbl_00115070 = GDL_XBE_VALUE;
unsigned int lbl_00115074 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_iop_adstream_c)
{
    put(0x00115070, GDL_K_SINT, 0x4, (void *)&lbl_00115070, sizeof(lbl_00115070));
    put(0x00115074, GDL_K_UINT, 0x4, (void *)&lbl_00115074, sizeof(lbl_00115074));
}
