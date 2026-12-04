#include "gdl_datarun.h"
int lbl_00114A48 = GDL_XBE_VALUE;

GDL_DATARUN_FN(gdl_dfill_rdata_code_game_dcs_ps2_c)
{
    put(0x00114A48, GDL_K_SINT, 0x4, (void *)&lbl_00114A48, sizeof(lbl_00114A48));
}
