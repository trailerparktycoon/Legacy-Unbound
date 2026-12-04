#include "gdl_datarun.h"
double _real_3fb0000000000000 = GDL_XBE_VALUE;
double _real_3fc8000000000000 = GDL_XBE_VALUE;
float _real_c3340000 = GDL_XBE_VALUE;
float _real_3d888889 = GDL_XBE_VALUE;
float _real_3c088889 = GDL_XBE_VALUE;
double _real_c04e000000000000 = GDL_XBE_VALUE;
double _real_3fa1111111111111 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_message_c)
{
    put(0x00114BF0, GDL_K_FLOAT, 0x8, (void *)&_real_3fb0000000000000, sizeof(_real_3fb0000000000000));
    put(0x00114BF8, GDL_K_FLOAT, 0x8, (void *)&_real_3fc8000000000000, sizeof(_real_3fc8000000000000));
    put(0x00114C00, GDL_K_FLOAT, 0x4, (void *)&_real_c3340000, sizeof(_real_c3340000));
    put(0x00114C04, GDL_K_FLOAT, 0x4, (void *)&_real_3d888889, sizeof(_real_3d888889));
    put(0x00114C08, GDL_K_FLOAT, 0x4, (void *)&_real_3c088889, sizeof(_real_3c088889));
    put(0x00114C10, GDL_K_FLOAT, 0x8, (void *)&_real_c04e000000000000, sizeof(_real_c04e000000000000));
    put(0x00114C18, GDL_K_FLOAT, 0x8, (void *)&_real_3fa1111111111111, sizeof(_real_3fa1111111111111));
}
