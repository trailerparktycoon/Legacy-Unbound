/* code\mb\pb_text.c */
#include "mb/pb_modules.h"

void pbInitText(void)
{
    pbg->text_p = &pb_global_text;
}

void pbResetText(void)
{
    if (pbg->text_p == 0)
        pbg->text_p = &pb_global_text;
}

/* pbCloseText was folded by the retail link (/OPT:ICF). */
