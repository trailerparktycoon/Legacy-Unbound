#include "gdl_datarun.h"
double _real_3f80000000000000 = GDL_XBE_VALUE;
double _real_4059400000000000 = GDL_XBE_VALUE;
double _real_4052400000000000 = GDL_XBE_VALUE;
double _real_3fefae147ae147ae = GDL_XBE_VALUE;
float _real_42c9fae1 = GDL_XBE_VALUE;
double _real_405a400000000000 = GDL_XBE_VALUE;
double _real_4043000000000000 = GDL_XBE_VALUE;
double _real_4043800000000000 = GDL_XBE_VALUE;
double _real_4037000000000000 = GDL_XBE_VALUE;
double _real_4044800000000000 = GDL_XBE_VALUE;
double _real_404e000000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_gamemain_c)
{
    put(0x00114B08, GDL_K_FLOAT, 0x8, (void *)&_real_3f80000000000000, sizeof(_real_3f80000000000000));
    put(0x00114B10, GDL_K_FLOAT, 0x8, (void *)&_real_4059400000000000, sizeof(_real_4059400000000000));
    put(0x00114B18, GDL_K_FLOAT, 0x8, (void *)&_real_4052400000000000, sizeof(_real_4052400000000000));
    put(0x00114B20, GDL_K_FLOAT, 0x8, (void *)&_real_3fefae147ae147ae, sizeof(_real_3fefae147ae147ae));
    put(0x00114B28, GDL_K_FLOAT, 0x4, (void *)&_real_42c9fae1, sizeof(_real_42c9fae1));
    put(0x00114B30, GDL_K_FLOAT, 0x8, (void *)&_real_405a400000000000, sizeof(_real_405a400000000000));
    put(0x00114B38, GDL_K_FLOAT, 0x8, (void *)&_real_4043000000000000, sizeof(_real_4043000000000000));
    put(0x00114B40, GDL_K_FLOAT, 0x8, (void *)&_real_4043800000000000, sizeof(_real_4043800000000000));
    put(0x00114B48, GDL_K_FLOAT, 0x8, (void *)&_real_4037000000000000, sizeof(_real_4037000000000000));
    put(0x00114B50, GDL_K_FLOAT, 0x8, (void *)&_real_4044800000000000, sizeof(_real_4044800000000000));
    put(0x00114B58, GDL_K_FLOAT, 0x8, (void *)&_real_404e000000000000, sizeof(_real_404e000000000000));
}
