#include "gdl_datarun.h"
float _real_3c800000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_dyngrid_c)
{
    put(0x00114A4C, GDL_K_FLOAT, 0x4, (void *)&_real_3c800000, sizeof(_real_3c800000));
}
