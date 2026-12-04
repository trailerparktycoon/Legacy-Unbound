#include "gdl_datarun.h"
double _real_c000000000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_dynobjgrid_c)
{
    put(0x00114A50, GDL_K_FLOAT, 0x8, (void *)&_real_c000000000000000, sizeof(_real_c000000000000000));
}
