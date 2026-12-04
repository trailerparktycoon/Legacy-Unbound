#include "gdl_datarun.h"
double _real_bfa999999999999a = GDL_XBE_VALUE;
double _real_bf60624dd2f1a9fc = GDL_XBE_VALUE;
double _real_40af400000000000 = GDL_XBE_VALUE;
double _real_bf1a36e2eb1c432d = GDL_XBE_VALUE;
double _real_40f86a0000000000 = GDL_XBE_VALUE;
double _real_413e848000000000 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_mb_math_c)
{
    put(0x00114DF0, GDL_K_FLOAT, 0x8, (void *)&_real_bfa999999999999a, sizeof(_real_bfa999999999999a));
    put(0x00114DF8, GDL_K_FLOAT, 0x8, (void *)&_real_bf60624dd2f1a9fc, sizeof(_real_bf60624dd2f1a9fc));
    put(0x00114E00, GDL_K_FLOAT, 0x8, (void *)&_real_40af400000000000, sizeof(_real_40af400000000000));
    put(0x00114E08, GDL_K_FLOAT, 0x8, (void *)&_real_bf1a36e2eb1c432d, sizeof(_real_bf1a36e2eb1c432d));
    put(0x00114E10, GDL_K_FLOAT, 0x8, (void *)&_real_40f86a0000000000, sizeof(_real_40f86a0000000000));
    put(0x00114E18, GDL_K_FLOAT, 0x8, (void *)&_real_413e848000000000, sizeof(_real_413e848000000000));
}
