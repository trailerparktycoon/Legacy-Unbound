/* code\mb\ml_error.c, PrintErrors. Errorf is empty in the retail build and
   folded into AudioEndGame (mb/ml_lane.h), so it has no code of its own. */
#include "mb/ml_lane.h"

extern unsigned char num_errors;
extern char errorlist[9][64];
extern unsigned char first_error;
extern int max_scrolling_errors;
extern int ErrorLine;

extern int XYPrintBlackBG;  /* ml_text.c */
extern int XYPrintPriority; /* ml_text.c */

extern char lbl_0012E208[]; /* "\n========== ERRORS ========== \n" */
extern char lbl_0012E228[]; /* "%s\n" */

void MBSetFontColor(unsigned int color);
void MBDrawText(int x, int y, char *str);

void PrintErrors(int fatal)
{
    int y = ErrorLine - num_errors + 1;
    int idx;
    int i;

    XYPrintBlackBG = 1;
    XYPrintPriority = 1;
    MBSetFontColor(0xFF0000);
    i = 0;
    if (fatal)
        Errorf(lbl_0012E208);
    idx = first_error;
    for (; i < num_errors; i++) {
        if (fatal)
            Errorf(lbl_0012E228, errorlist[idx]);
        MBDrawText(2, y * 8, errorlist[idx]);
        idx++;
        if (idx >= max_scrolling_errors)
            idx = 0;
        y++;
    }
    XYPrintBlackBG = 0;
    XYPrintPriority = 0;
}
