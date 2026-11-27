/* code\mb\pb_diag.c */
#include "mb/pb_modules.h"

/* Only pbResetDiag is in the retail image: pbInitDiag, MBInitControls,
 * MBDiagControls and the empty menu functions were unreferenced or folded
 * (pbInitGlobal does not call pbInitDiag in this build). */

void pbResetDiag(void)
{
    if (pbg->diag_p == 0)
        pbg->diag_p = &pb_global_diag;
}
