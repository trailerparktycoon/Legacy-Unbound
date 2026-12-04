#include "gdl_datarun.h"
double _real_bfd0000000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_lights_c)
{
    put(0x00114BE8, GDL_K_FLOAT, 0x8, (void *)&_real_bfd0000000000000, sizeof(_real_bfd0000000000000));
}
