#include "gdl_datarun.h"
float _real_447a0000 = GDL_XBE_VALUE;
double _real_408f400000000000 = GDL_XBE_VALUE;
double _real_3f70000000000000 = GDL_XBE_VALUE;
double _real_4010000000000000 = GDL_XBE_VALUE;
double _real_3fd999999999999a = GDL_XBE_VALUE;
double _real_3fb999999999999a = GDL_XBE_VALUE;
float _real_3e800000 = GDL_XBE_VALUE;
double _real_3fe8000000000000 = GDL_XBE_VALUE;
double _real_3fe999999999999a = GDL_XBE_VALUE;
double _real_3feb333333333333 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_boss_c)
{
    put(0x001146A0, GDL_K_FLOAT, 0x4, (void *)&_real_447a0000, sizeof(_real_447a0000));
    put(0x001146A8, GDL_K_FLOAT, 0x8, (void *)&_real_408f400000000000, sizeof(_real_408f400000000000));
    put(0x001146B0, GDL_K_FLOAT, 0x8, (void *)&_real_3f70000000000000, sizeof(_real_3f70000000000000));
    put(0x001146B8, GDL_K_FLOAT, 0x8, (void *)&_real_4010000000000000, sizeof(_real_4010000000000000));
    put(0x001146C0, GDL_K_FLOAT, 0x8, (void *)&_real_3fd999999999999a, sizeof(_real_3fd999999999999a));
    put(0x001146C8, GDL_K_FLOAT, 0x8, (void *)&_real_3fb999999999999a, sizeof(_real_3fb999999999999a));
    put(0x001146D0, GDL_K_FLOAT, 0x4, (void *)&_real_3e800000, sizeof(_real_3e800000));
    put(0x001146D8, GDL_K_FLOAT, 0x8, (void *)&_real_3fe8000000000000, sizeof(_real_3fe8000000000000));
    put(0x001146E0, GDL_K_FLOAT, 0x8, (void *)&_real_3fe999999999999a, sizeof(_real_3fe999999999999a));
    put(0x001146E8, GDL_K_FLOAT, 0x8, (void *)&_real_3feb333333333333, sizeof(_real_3feb333333333333));
}
