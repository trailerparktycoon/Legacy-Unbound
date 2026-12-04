#include "gdl_datarun.h"
double _real_3f70101010101010 = GDL_XBE_VALUE;
float _real_40400000 = GDL_XBE_VALUE;
float _real_c0400000 = GDL_XBE_VALUE;
float _real_437f0000 = GDL_XBE_VALUE;
double _real_3fd51eb851eb851f = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_controls_c)
{
    put(0x001149B0, GDL_K_FLOAT, 0x8, (void *)&_real_3f70101010101010, sizeof(_real_3f70101010101010));
    put(0x001149B8, GDL_K_FLOAT, 0x4, (void *)&_real_40400000, sizeof(_real_40400000));
    put(0x001149BC, GDL_K_FLOAT, 0x4, (void *)&_real_c0400000, sizeof(_real_c0400000));
    put(0x001149C0, GDL_K_FLOAT, 0x4, (void *)&_real_437f0000, sizeof(_real_437f0000));
    put(0x001149C8, GDL_K_FLOAT, 0x8, (void *)&_real_3fd51eb851eb851f, sizeof(_real_3fd51eb851eb851f));
}
