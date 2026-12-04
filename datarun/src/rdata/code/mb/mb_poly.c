#include "gdl_datarun.h"
float lbl_00114EC8 = GDL_XBE_VALUE;
unsigned int lbl_00114ECC = GDL_XBE_VALUE;
float stvals[16] = {GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE, GDL_XBE_VALUE};

GDL_DATARUN_FN(gdl_dfill_rdata_code_mb_mb_poly_c)
{
    put(0x00114EC8, GDL_K_FLOAT, 0x4, (void *)&lbl_00114EC8, sizeof(lbl_00114EC8));
    put(0x00114ECC, GDL_K_UINT, 0x4, (void *)&lbl_00114ECC, sizeof(lbl_00114ECC));
    put(0x00114ED0, GDL_K_FLOAT, 0x4, (void *)&stvals[0x0], sizeof(stvals[0x0]));
    put(0x00114ED4, GDL_K_FLOAT, 0x4, (void *)&stvals[0x1], sizeof(stvals[0x1]));
    put(0x00114ED8, GDL_K_FLOAT, 0x4, (void *)&stvals[0x2], sizeof(stvals[0x2]));
    put(0x00114EDC, GDL_K_FLOAT, 0x4, (void *)&stvals[0x3], sizeof(stvals[0x3]));
    put(0x00114EE0, GDL_K_FLOAT, 0x4, (void *)&stvals[0x4], sizeof(stvals[0x4]));
    put(0x00114EE4, GDL_K_FLOAT, 0x4, (void *)&stvals[0x5], sizeof(stvals[0x5]));
    put(0x00114EE8, GDL_K_FLOAT, 0x4, (void *)&stvals[0x6], sizeof(stvals[0x6]));
    put(0x00114EEC, GDL_K_FLOAT, 0x4, (void *)&stvals[0x7], sizeof(stvals[0x7]));
    put(0x00114EF0, GDL_K_FLOAT, 0x4, (void *)&stvals[0x8], sizeof(stvals[0x8]));
    put(0x00114EF4, GDL_K_FLOAT, 0x4, (void *)&stvals[0x9], sizeof(stvals[0x9]));
    put(0x00114EF8, GDL_K_FLOAT, 0x4, (void *)&stvals[0xA], sizeof(stvals[0xA]));
    put(0x00114EFC, GDL_K_FLOAT, 0x4, (void *)&stvals[0xB], sizeof(stvals[0xB]));
    put(0x00114F00, GDL_K_FLOAT, 0x4, (void *)&stvals[0xC], sizeof(stvals[0xC]));
    put(0x00114F04, GDL_K_FLOAT, 0x4, (void *)&stvals[0xD], sizeof(stvals[0xD]));
    put(0x00114F08, GDL_K_FLOAT, 0x4, (void *)&stvals[0xE], sizeof(stvals[0xE]));
    put(0x00114F0C, GDL_K_FLOAT, 0x4, (void *)&stvals[0xF], sizeof(stvals[0xF]));
}
