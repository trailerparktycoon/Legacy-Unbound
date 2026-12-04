#include "gdl_datarun.h"
float _real_6258d727 = GDL_XBE_VALUE;
double _real_bfeffffde7210be9 = GDL_XBE_VALUE;
double _real_3feffffde7210be9 = GDL_XBE_VALUE;
double _real_3f90000000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_btricol_c)
{
    put(0x00114778, GDL_K_FLOAT, 0x4, (void *)&_real_6258d727, sizeof(_real_6258d727));
    put(0x00114780, GDL_K_FLOAT, 0x8, (void *)&_real_bfeffffde7210be9, sizeof(_real_bfeffffde7210be9));
    put(0x00114788, GDL_K_FLOAT, 0x8, (void *)&_real_3feffffde7210be9, sizeof(_real_3feffffde7210be9));
    put(0x00114790, GDL_K_FLOAT, 0x8, (void *)&_real_3f90000000000000, sizeof(_real_3f90000000000000));
}
