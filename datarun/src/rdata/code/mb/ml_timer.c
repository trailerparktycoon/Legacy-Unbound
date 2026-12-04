#include "gdl_datarun.h"
int lbl_00114FD8[8] = {GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE};

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_ml_timer_c)
{
    put(0x00114FD8, GDL_K_SINT, 0x4, (void *)&lbl_00114FD8[0x0], sizeof(lbl_00114FD8[0x0]));
    put(0x00114FDC, GDL_K_SINT, 0x4, (void *)&lbl_00114FD8[0x1], sizeof(lbl_00114FD8[0x1]));
    put(0x00114FE0, GDL_K_SINT, 0x4, (void *)&lbl_00114FD8[0x2], sizeof(lbl_00114FD8[0x2]));
    put(0x00114FE4, GDL_K_SINT, 0x4, (void *)&lbl_00114FD8[0x3], sizeof(lbl_00114FD8[0x3]));
    put(0x00114FE8, GDL_K_SINT, 0x4, (void *)&lbl_00114FD8[0x4], sizeof(lbl_00114FD8[0x4]));
    put(0x00114FEC, GDL_K_SINT, 0x4, (void *)&lbl_00114FD8[0x5], sizeof(lbl_00114FD8[0x5]));
    put(0x00114FF0, GDL_K_SINT, 0x4, (void *)&lbl_00114FD8[0x6], sizeof(lbl_00114FD8[0x6]));
    put(0x00114FF4, GDL_K_SINT, 0x4, (void *)&lbl_00114FD8[0x7], sizeof(lbl_00114FD8[0x7]));
}
