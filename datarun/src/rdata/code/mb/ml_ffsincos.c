#include "gdl_datarun.h"
float _real_39500d01 = GDL_XBE_VALUE;
float _real_3638ef1d = GDL_XBE_VALUE;
double _real_4012d97c7f3db3fc = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_ml_ffsincos_c)
{
    put(0x00114F28, GDL_K_FLOAT, 0x4, (void *)&_real_39500d01, sizeof(_real_39500d01));
    put(0x00114F2C, GDL_K_FLOAT, 0x4, (void *)&_real_3638ef1d, sizeof(_real_3638ef1d));
    put(0x00114F30, GDL_K_FLOAT, 0x8, (void *)&_real_4012d97c7f3db3fc, sizeof(_real_4012d97c7f3db3fc));
}
