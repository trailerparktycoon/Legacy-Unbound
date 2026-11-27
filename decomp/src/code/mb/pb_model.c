/* code\mb\pb_model.c */
#include "mb/pb_modules.h"

void pbInitModel(void)
{
    pbg->model_p = &pb_global_model;
    pb_global_model.count = 0;
}

void pbResetModel(void)
{
    if (pbg->model_p == 0)
        pbg->model_p = &pb_global_model;
}

/* pbCloseModel was folded by the retail link (/OPT:ICF). */
