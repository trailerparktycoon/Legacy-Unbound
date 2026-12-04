#include "gdl_datarun.h"
double _real_3fdc71c71c71c71c = GDL_XBE_VALUE;
float _real_e0ad78ec = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_newcam_c)
{
    put(0x00114C20, GDL_K_FLOAT, 0x8, (void *)&_real_3fdc71c71c71c71c, sizeof(_real_3fdc71c71c71c71c));
    put(0x00114C28, GDL_K_FLOAT, 0x4, (void *)&_real_e0ad78ec, sizeof(_real_e0ad78ec));
}
