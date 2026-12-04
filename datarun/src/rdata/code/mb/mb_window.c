#include "gdl_datarun.h"
double _real_40dfffc000000000 = GDL_XBE_VALUE;
double _real_c0dfffc000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_mb_window_c)
{
    put(0x00114F18, GDL_K_FLOAT, 0x8, (void *)&_real_40dfffc000000000, sizeof(_real_40dfffc000000000));
    put(0x00114F20, GDL_K_FLOAT, 0x8, (void *)&_real_c0dfffc000000000, sizeof(_real_c0dfffc000000000));
}
