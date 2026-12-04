#include "gdl_datarun.h"
double _real_bfeff7ced916872b = GDL_XBE_VALUE;
double _real_3feff7ced916872b = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_worldcol_c)
{
    put(0x00114DA0, GDL_K_FLOAT, 0x8, (void *)&_real_bfeff7ced916872b, sizeof(_real_bfeff7ced916872b));
    put(0x00114DA8, GDL_K_FLOAT, 0x8, (void *)&_real_3feff7ced916872b, sizeof(_real_3feff7ced916872b));
}
