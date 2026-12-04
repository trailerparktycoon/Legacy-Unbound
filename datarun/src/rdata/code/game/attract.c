#include "gdl_datarun.h"
float _real_3a83126f = GDL_XBE_VALUE;
float _real_4f800000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_attract_c)
{
    put(0x00114630, GDL_K_FLOAT, 0x4, (void *)&_real_3a83126f, sizeof(_real_3a83126f));
    put(0x00114634, GDL_K_FLOAT, 0x4, (void *)&_real_4f800000, sizeof(_real_4f800000));
}
