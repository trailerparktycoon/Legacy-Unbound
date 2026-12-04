#include "gdl_datarun.h"
int lbl_00115078 = GDL_XBE_VALUE;
int lbl_0011507C = GDL_XBE_VALUE;
int lbl_00115080 = GDL_XBE_VALUE;
int lbl_00115084 = GDL_XBE_VALUE;
unsigned int lbl_00115088 = GDL_XBE_VALUE;
unsigned int lbl_0011508C = GDL_XBE_VALUE;
int lbl_00115090 = GDL_XBE_VALUE;
unsigned int lbl_00115094 = GDL_XBE_VALUE;
double sOldWeight[5] = {GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE};
double sLastWeight[5] = {GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE};
unsigned int lbl_001150E8 = GDL_XBE_VALUE;
double _real_4072c00000000000 = GDL_XBE_VALUE;
double _real_3f10004001000400 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_iop_bank_c)
{
    put(0x00115078, GDL_K_SINT, 0x4, (void *)&lbl_00115078, sizeof(lbl_00115078));
    put(0x0011507C, GDL_K_SINT, 0x4, (void *)&lbl_0011507C, sizeof(lbl_0011507C));
    put(0x00115080, GDL_K_SINT, 0x4, (void *)&lbl_00115080, sizeof(lbl_00115080));
    put(0x00115084, GDL_K_SINT, 0x4, (void *)&lbl_00115084, sizeof(lbl_00115084));
    put(0x00115088, GDL_K_UINT, 0x4, (void *)&lbl_00115088, sizeof(lbl_00115088));
    put(0x0011508C, GDL_K_UINT, 0x4, (void *)&lbl_0011508C, sizeof(lbl_0011508C));
    put(0x00115090, GDL_K_SINT, 0x4, (void *)&lbl_00115090, sizeof(lbl_00115090));
    put(0x00115094, GDL_K_UINT, 0x4, (void *)&lbl_00115094, sizeof(lbl_00115094));
    put(0x00115098, GDL_K_FLOAT, 0x8, (void *)&sOldWeight[0x0], sizeof(sOldWeight[0x0]));
    put(0x001150A0, GDL_K_FLOAT, 0x8, (void *)&sOldWeight[0x1], sizeof(sOldWeight[0x1]));
    put(0x001150A8, GDL_K_FLOAT, 0x8, (void *)&sOldWeight[0x2], sizeof(sOldWeight[0x2]));
    put(0x001150B0, GDL_K_FLOAT, 0x8, (void *)&sOldWeight[0x3], sizeof(sOldWeight[0x3]));
    put(0x001150B8, GDL_K_FLOAT, 0x8, (void *)&sOldWeight[0x4], sizeof(sOldWeight[0x4]));
    put(0x001150C0, GDL_K_FLOAT, 0x8, (void *)&sLastWeight[0x0], sizeof(sLastWeight[0x0]));
    put(0x001150C8, GDL_K_FLOAT, 0x8, (void *)&sLastWeight[0x1], sizeof(sLastWeight[0x1]));
    put(0x001150D0, GDL_K_FLOAT, 0x8, (void *)&sLastWeight[0x2], sizeof(sLastWeight[0x2]));
    put(0x001150D8, GDL_K_FLOAT, 0x8, (void *)&sLastWeight[0x3], sizeof(sLastWeight[0x3]));
    put(0x001150E0, GDL_K_FLOAT, 0x8, (void *)&sLastWeight[0x4], sizeof(sLastWeight[0x4]));
    put(0x001150E8, GDL_K_UINT, 0x4, (void *)&lbl_001150E8, sizeof(lbl_001150E8));
    put(0x001150F0, GDL_K_FLOAT, 0x8, (void *)&_real_4072c00000000000, sizeof(_real_4072c00000000000));
    put(0x001150F8, GDL_K_FLOAT, 0x8, (void *)&_real_3f10004001000400, sizeof(_real_3f10004001000400));
}
