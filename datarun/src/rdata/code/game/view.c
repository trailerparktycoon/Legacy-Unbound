#include "gdl_datarun.h"
float _real_c61c4000 = GDL_XBE_VALUE;
float _real_461c4000 = GDL_XBE_VALUE;
unsigned int lbl_00114D8C = GDL_XBE_VALUE;
unsigned int _real_bfb999999999999a[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};
float _real_c0c90fdb = GDL_XBE_VALUE;
float _real_40c90fdb = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_view_c)
{
    put(0x00114D84, GDL_K_FLOAT, 0x4, (void *)&_real_c61c4000, sizeof(_real_c61c4000));
    put(0x00114D88, GDL_K_FLOAT, 0x4, (void *)&_real_461c4000, sizeof(_real_461c4000));
    put(0x00114D8C, GDL_K_UINT, 0x4, (void *)&lbl_00114D8C, sizeof(lbl_00114D8C));
    put(0x00114D90, GDL_K_UINT, 0x4, (void *)&_real_bfb999999999999a[0x0], sizeof(_real_bfb999999999999a[0x0]));
    put(0x00114D94, GDL_K_UINT, 0x4, (void *)&_real_bfb999999999999a[0x1], sizeof(_real_bfb999999999999a[0x1]));
    put(0x00114D98, GDL_K_FLOAT, 0x4, (void *)&_real_c0c90fdb, sizeof(_real_c0c90fdb));
    put(0x00114D9C, GDL_K_FLOAT, 0x4, (void *)&_real_40c90fdb, sizeof(_real_40c90fdb));
}
