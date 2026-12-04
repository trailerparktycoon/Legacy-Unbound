#include "gdl_datarun.h"
double _real_c00921fb54524550 = GDL_XBE_VALUE;
double _real_401921fb54524550 = GDL_XBE_VALUE;
double _real_400921fb54524550 = GDL_XBE_VALUE;
double _real_3ff921fb54524550 = GDL_XBE_VALUE;
double _real_bff921fb54524550 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_anim_play_c)
{
    put(0x00114608, GDL_K_FLOAT, 0x8, (void *)&_real_c00921fb54524550, sizeof(_real_c00921fb54524550));
    put(0x00114610, GDL_K_FLOAT, 0x8, (void *)&_real_401921fb54524550, sizeof(_real_401921fb54524550));
    put(0x00114618, GDL_K_FLOAT, 0x8, (void *)&_real_400921fb54524550, sizeof(_real_400921fb54524550));
    put(0x00114620, GDL_K_FLOAT, 0x8, (void *)&_real_3ff921fb54524550, sizeof(_real_3ff921fb54524550));
    put(0x00114628, GDL_K_FLOAT, 0x8, (void *)&_real_bff921fb54524550, sizeof(_real_bff921fb54524550));
}
