#include "gdl_datarun.h"
float _real_3c888889 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_clock_c)
{
    put(0x0011497C, GDL_K_FLOAT, 0x4, (void *)&_real_3c888889, sizeof(_real_3c888889));
}
