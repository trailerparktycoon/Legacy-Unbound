#include "gdl_datarun.h"
float _real_be800000 = GDL_XBE_VALUE;
unsigned int _real_3fdfffffff768fa0[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};
unsigned int _real_3fb1111111111111[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};
unsigned int _real_3f523455472f3e87[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};
unsigned int _real_3fa0000000000000[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};
unsigned int _real_3fb5555555555555[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};
unsigned int _real_3fa10f51ac9afe1e[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};
unsigned int _real_3fb113404ea4a8c1[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};
unsigned int _real_3fb11116a8b8f14e[2] = {GDL_XBE_VALUE, GDL_XBE_VALUE};

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_sfx_c)
{
    put(0x00114D14, GDL_K_FLOAT, 0x4, (void *)&_real_be800000, sizeof(_real_be800000));
    put(0x00114D18, GDL_K_UINT, 0x4, (void *)&_real_3fdfffffff768fa0[0x0], sizeof(_real_3fdfffffff768fa0[0x0]));
    put(0x00114D1C, GDL_K_UINT, 0x4, (void *)&_real_3fdfffffff768fa0[0x1], sizeof(_real_3fdfffffff768fa0[0x1]));
    put(0x00114D20, GDL_K_UINT, 0x4, (void *)&_real_3fb1111111111111[0x0], sizeof(_real_3fb1111111111111[0x0]));
    put(0x00114D24, GDL_K_UINT, 0x4, (void *)&_real_3fb1111111111111[0x1], sizeof(_real_3fb1111111111111[0x1]));
    put(0x00114D28, GDL_K_UINT, 0x4, (void *)&_real_3f523455472f3e87[0x0], sizeof(_real_3f523455472f3e87[0x0]));
    put(0x00114D2C, GDL_K_UINT, 0x4, (void *)&_real_3f523455472f3e87[0x1], sizeof(_real_3f523455472f3e87[0x1]));
    put(0x00114D30, GDL_K_UINT, 0x4, (void *)&_real_3fa0000000000000[0x0], sizeof(_real_3fa0000000000000[0x0]));
    put(0x00114D34, GDL_K_UINT, 0x4, (void *)&_real_3fa0000000000000[0x1], sizeof(_real_3fa0000000000000[0x1]));
    put(0x00114D38, GDL_K_UINT, 0x4, (void *)&_real_3fb5555555555555[0x0], sizeof(_real_3fb5555555555555[0x0]));
    put(0x00114D3C, GDL_K_UINT, 0x4, (void *)&_real_3fb5555555555555[0x1], sizeof(_real_3fb5555555555555[0x1]));
    put(0x00114D40, GDL_K_UINT, 0x4, (void *)&_real_3fa10f51ac9afe1e[0x0], sizeof(_real_3fa10f51ac9afe1e[0x0]));
    put(0x00114D44, GDL_K_UINT, 0x4, (void *)&_real_3fa10f51ac9afe1e[0x1], sizeof(_real_3fa10f51ac9afe1e[0x1]));
    put(0x00114D48, GDL_K_UINT, 0x4, (void *)&_real_3fb113404ea4a8c1[0x0], sizeof(_real_3fb113404ea4a8c1[0x0]));
    put(0x00114D4C, GDL_K_UINT, 0x4, (void *)&_real_3fb113404ea4a8c1[0x1], sizeof(_real_3fb113404ea4a8c1[0x1]));
    put(0x00114D50, GDL_K_UINT, 0x4, (void *)&_real_3fb11116a8b8f14e[0x0], sizeof(_real_3fb11116a8b8f14e[0x0]));
    put(0x00114D54, GDL_K_UINT, 0x4, (void *)&_real_3fb11116a8b8f14e[0x1], sizeof(_real_3fb11116a8b8f14e[0x1]));
}
