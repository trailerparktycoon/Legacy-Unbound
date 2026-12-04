#include "gdl_datarun.h"
double _real_3f323456789abcdf = GDL_XBE_VALUE;
double _real_410a5e0000000000 = GDL_XBE_VALUE;
double _real_3ed36b06e70b7421 = GDL_XBE_VALUE;
double _real_4153c68000000000 = GDL_XBE_VALUE;
double _real_3e89e409340f4581 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_shop_c)
{
    put(0x00114D58, GDL_K_FLOAT, 0x8, (void *)&_real_3f323456789abcdf, sizeof(_real_3f323456789abcdf));
    put(0x00114D60, GDL_K_FLOAT, 0x8, (void *)&_real_410a5e0000000000, sizeof(_real_410a5e0000000000));
    put(0x00114D68, GDL_K_FLOAT, 0x8, (void *)&_real_3ed36b06e70b7421, sizeof(_real_3ed36b06e70b7421));
    put(0x00114D70, GDL_K_FLOAT, 0x8, (void *)&_real_4153c68000000000, sizeof(_real_4153c68000000000));
    put(0x00114D78, GDL_K_FLOAT, 0x8, (void *)&_real_3e89e409340f4581, sizeof(_real_3e89e409340f4581));
}
