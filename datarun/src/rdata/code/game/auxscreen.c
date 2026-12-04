#include "gdl_datarun.h"
double _real_4014000000000000 = GDL_XBE_VALUE;
double _real_403e000000000000 = GDL_XBE_VALUE;
float _real_42000000 = GDL_XBE_VALUE;
float _real_3f2ac083 = GDL_XBE_VALUE;
float _real_40c00000 = GDL_XBE_VALUE;
float _real_c1400000 = GDL_XBE_VALUE;
double _real_4008000000000000 = GDL_XBE_VALUE;
double _real_4024000000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_auxscreen_c)
{
    put(0x00114670, GDL_K_FLOAT, 0x8, (void *)&_real_4014000000000000, sizeof(_real_4014000000000000));
    put(0x00114678, GDL_K_FLOAT, 0x8, (void *)&_real_403e000000000000, sizeof(_real_403e000000000000));
    put(0x00114680, GDL_K_FLOAT, 0x4, (void *)&_real_42000000, sizeof(_real_42000000));
    put(0x00114684, GDL_K_FLOAT, 0x4, (void *)&_real_3f2ac083, sizeof(_real_3f2ac083));
    put(0x00114688, GDL_K_FLOAT, 0x4, (void *)&_real_40c00000, sizeof(_real_40c00000));
    put(0x0011468C, GDL_K_FLOAT, 0x4, (void *)&_real_c1400000, sizeof(_real_c1400000));
    put(0x00114690, GDL_K_FLOAT, 0x8, (void *)&_real_4008000000000000, sizeof(_real_4008000000000000));
    put(0x00114698, GDL_K_FLOAT, 0x8, (void *)&_real_4024000000000000, sizeof(_real_4024000000000000));
}
