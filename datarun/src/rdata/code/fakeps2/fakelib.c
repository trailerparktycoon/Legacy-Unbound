#include "gdl_datarun.h"
extern char lbl_0012C298[];
extern char lbl_0012C29C[];

const void *const lbl_00114DB0[2] = {&lbl_0012C298, &lbl_0012C29C};
float _real_c2fe0000 = GDL_XBE_VALUE;
float _real_43000000 = GDL_XBE_VALUE;
float _real_42fe0000 = GDL_XBE_VALUE;
float _real_3b808081 = GDL_XBE_VALUE;
float _real_3d800000 = GDL_XBE_VALUE;
float _real_283424dc = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_fakeps2_fakelib_c)
{
    put(0x00114DB8, GDL_K_FLOAT, 0x4, (void *)&_real_c2fe0000, sizeof(_real_c2fe0000));
    put(0x00114DBC, GDL_K_FLOAT, 0x4, (void *)&_real_43000000, sizeof(_real_43000000));
    put(0x00114DC0, GDL_K_FLOAT, 0x4, (void *)&_real_42fe0000, sizeof(_real_42fe0000));
    put(0x00114DC4, GDL_K_FLOAT, 0x4, (void *)&_real_3b808081, sizeof(_real_3b808081));
    put(0x00114DC8, GDL_K_FLOAT, 0x4, (void *)&_real_3d800000, sizeof(_real_3d800000));
    put(0x00114DCC, GDL_K_FLOAT, 0x4, (void *)&_real_283424dc, sizeof(_real_283424dc));
}
