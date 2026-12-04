#include "gdl_datarun.h"
float _real_457ff000 = GDL_XBE_VALUE;
float _real_43e00000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_pb_window_c)
{
    put(0x00115034, GDL_K_FLOAT, 0x4, (void *)&_real_457ff000, sizeof(_real_457ff000));
    put(0x00115038, GDL_K_FLOAT, 0x4, (void *)&_real_43e00000, sizeof(_real_43e00000));
}
