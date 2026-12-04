#include "gdl_datarun.h"
extern char sVertBuffer[];

float lbl_00115008 = GDL_XBE_VALUE;
const void *const lbl_0011500C = &sVertBuffer;
float _real_43800000 = GDL_XBE_VALUE;
float _real_3f008081 = GDL_XBE_VALUE;
double _real_3fc45f306dbe5bcd = GDL_XBE_VALUE;
double _real_404ca5dc1a53b118 = GDL_XBE_VALUE;
float _real_33ffff02 = GDL_XBE_VALUE;
float _real_3f19999a = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_pb_objregs_c)
{
    put(0x00115008, GDL_K_FLOAT, 0x4, (void *)&lbl_00115008, sizeof(lbl_00115008));
    put(0x00115010, GDL_K_FLOAT, 0x4, (void *)&_real_43800000, sizeof(_real_43800000));
    put(0x00115014, GDL_K_FLOAT, 0x4, (void *)&_real_3f008081, sizeof(_real_3f008081));
    put(0x00115018, GDL_K_FLOAT, 0x8, (void *)&_real_3fc45f306dbe5bcd, sizeof(_real_3fc45f306dbe5bcd));
    put(0x00115020, GDL_K_FLOAT, 0x8, (void *)&_real_404ca5dc1a53b118, sizeof(_real_404ca5dc1a53b118));
    put(0x00115028, GDL_K_FLOAT, 0x4, (void *)&_real_33ffff02, sizeof(_real_33ffff02));
    put(0x0011502C, GDL_K_FLOAT, 0x4, (void *)&_real_3f19999a, sizeof(_real_3f19999a));
}
