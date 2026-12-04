#include "gdl_datarun.h"
double _real_40a0000000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_pb_frame_c)
{
    put(0x00115000, GDL_K_FLOAT, 0x8, (void *)&_real_40a0000000000000, sizeof(_real_40a0000000000000));
}
