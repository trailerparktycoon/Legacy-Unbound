#include "gdl_datarun.h"
unsigned char lbl_00114E39[7] = {GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE};

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_mb_model_c)
{
    put(0x00114E39, GDL_K_UINT, 0x1, (void *)&lbl_00114E39[0x0], sizeof(lbl_00114E39[0x0]));
    put(0x00114E3A, GDL_K_UINT, 0x1, (void *)&lbl_00114E39[0x1], sizeof(lbl_00114E39[0x1]));
    put(0x00114E3B, GDL_K_UINT, 0x1, (void *)&lbl_00114E39[0x2], sizeof(lbl_00114E39[0x2]));
    put(0x00114E3C, GDL_K_UINT, 0x1, (void *)&lbl_00114E39[0x3], sizeof(lbl_00114E39[0x3]));
    put(0x00114E3D, GDL_K_UINT, 0x1, (void *)&lbl_00114E39[0x4], sizeof(lbl_00114E39[0x4]));
    put(0x00114E3E, GDL_K_UINT, 0x1, (void *)&lbl_00114E39[0x5], sizeof(lbl_00114E39[0x5]));
    put(0x00114E3F, GDL_K_UINT, 0x1, (void *)&lbl_00114E39[0x6], sizeof(lbl_00114E39[0x6]));
}
