#include "gdl_datarun.h"
double _real_40d3880000000000 = GDL_XBE_VALUE;
double _real_40dd4c0000000000 = GDL_XBE_VALUE;
float _real_4e000000 = GDL_XBE_VALUE;
double _real_3ee4f8b588e368f1 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_mb_objects_c)
{
    put(0x00114E40, GDL_K_FLOAT, 0x8, (void *)&_real_40d3880000000000, sizeof(_real_40d3880000000000));
    put(0x00114E48, GDL_K_FLOAT, 0x8, (void *)&_real_40dd4c0000000000, sizeof(_real_40dd4c0000000000));
    put(0x00114E50, GDL_K_FLOAT, 0x4, (void *)&_real_4e000000, sizeof(_real_4e000000));
    put(0x00114E58, GDL_K_FLOAT, 0x8, (void *)&_real_3ee4f8b588e368f1, sizeof(_real_3ee4f8b588e368f1));
}
