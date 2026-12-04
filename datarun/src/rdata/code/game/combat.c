#include "gdl_datarun.h"
double _real_3ffccccccccccccd = GDL_XBE_VALUE;
float _real_3fc00000 = GDL_XBE_VALUE;
float _real_40200000 = GDL_XBE_VALUE;
double _real_3fe69fbe76c8b439 = GDL_XBE_VALUE;
double _real_bf847ae147ae147b = GDL_XBE_VALUE;
double _real_3ff3333333333333 = GDL_XBE_VALUE;
double _real_4059000000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_combat_c)
{
    put(0x00114980, GDL_K_FLOAT, 0x8, (void *)&_real_3ffccccccccccccd, sizeof(_real_3ffccccccccccccd));
    put(0x00114988, GDL_K_FLOAT, 0x4, (void *)&_real_3fc00000, sizeof(_real_3fc00000));
    put(0x0011498C, GDL_K_FLOAT, 0x4, (void *)&_real_40200000, sizeof(_real_40200000));
    put(0x00114990, GDL_K_FLOAT, 0x8, (void *)&_real_3fe69fbe76c8b439, sizeof(_real_3fe69fbe76c8b439));
    put(0x00114998, GDL_K_FLOAT, 0x8, (void *)&_real_bf847ae147ae147b, sizeof(_real_bf847ae147ae147b));
    put(0x001149A0, GDL_K_FLOAT, 0x8, (void *)&_real_3ff3333333333333, sizeof(_real_3ff3333333333333));
    put(0x001149A8, GDL_K_FLOAT, 0x8, (void *)&_real_4059000000000000, sizeof(_real_4059000000000000));
}
