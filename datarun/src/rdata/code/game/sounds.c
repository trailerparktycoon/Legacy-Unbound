#include "gdl_datarun.h"
float _real_43600000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_sounds_c)
{
    put(0x00114D80, GDL_K_FLOAT, 0x4, (void *)&_real_43600000, sizeof(_real_43600000));
}
