#include "gdl_datarun.h"
float _real_42700000 = GDL_XBE_VALUE;
double _real_405fe00000000000 = GDL_XBE_VALUE;
float _real_3d4ccccd = GDL_XBE_VALUE;
double _real_3ff6666666666666 = GDL_XBE_VALUE;
double _real_3f947ae147ae147b = GDL_XBE_VALUE;
double _real_41b7d78400000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_audio_c)
{
    put(0x00114638, GDL_K_FLOAT, 0x4, (void *)&_real_42700000, sizeof(_real_42700000));
    put(0x00114640, GDL_K_FLOAT, 0x8, (void *)&_real_405fe00000000000, sizeof(_real_405fe00000000000));
    put(0x00114648, GDL_K_FLOAT, 0x4, (void *)&_real_3d4ccccd, sizeof(_real_3d4ccccd));
    put(0x00114650, GDL_K_FLOAT, 0x8, (void *)&_real_3ff6666666666666, sizeof(_real_3ff6666666666666));
    put(0x00114658, GDL_K_FLOAT, 0x8, (void *)&_real_3f947ae147ae147b, sizeof(_real_3f947ae147ae147b));
    put(0x00114660, GDL_K_FLOAT, 0x8, (void *)&_real_41b7d78400000000, sizeof(_real_41b7d78400000000));
}
