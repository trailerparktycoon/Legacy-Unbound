#include "gdl_datarun.h"
unsigned int lbl_00114FB8[8] = {GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE};

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_ml_fquat_c)
{
    put(0x00114FB8, GDL_K_UINT, 0x4, (void *)&lbl_00114FB8[0x0], sizeof(lbl_00114FB8[0x0]));
    put(0x00114FBC, GDL_K_UINT, 0x4, (void *)&lbl_00114FB8[0x1], sizeof(lbl_00114FB8[0x1]));
    put(0x00114FC0, GDL_K_UINT, 0x4, (void *)&lbl_00114FB8[0x2], sizeof(lbl_00114FB8[0x2]));
    put(0x00114FC4, GDL_K_UINT, 0x4, (void *)&lbl_00114FB8[0x3], sizeof(lbl_00114FB8[0x3]));
    put(0x00114FC8, GDL_K_UINT, 0x4, (void *)&lbl_00114FB8[0x4], sizeof(lbl_00114FB8[0x4]));
    put(0x00114FCC, GDL_K_UINT, 0x4, (void *)&lbl_00114FB8[0x5], sizeof(lbl_00114FB8[0x5]));
    put(0x00114FD0, GDL_K_UINT, 0x4, (void *)&lbl_00114FB8[0x6], sizeof(lbl_00114FB8[0x6]));
    put(0x00114FD4, GDL_K_UINT, 0x4, (void *)&lbl_00114FB8[0x7], sizeof(lbl_00114FB8[0x7]));
}
