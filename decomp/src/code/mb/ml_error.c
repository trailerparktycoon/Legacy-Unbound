/* code\mb\ml_error.c */
#include <stdarg.h>
#include "mb/mb_pbview.h"
#include "mb/ml_lane.h"

/* File data, defined in the asm data units for now. */
extern unsigned char next_error;
extern unsigned char num_errors;
extern char errorlist[9][64];
extern char empty_line[64];
extern unsigned char first_error;
extern int errors_inited;
extern int max_scrolling_errors;
extern int ErrorLine;
extern int break_wait;

extern int XYPrintBlackBG;  /* ml_text.c */
extern int XYPrintPriority; /* ml_text.c */

extern unsigned int lbl_0012ED1C; /* colour FatalErrorC hands pbErrorDie */
extern char lbl_0012BAE8[];       /* "3.5", the version string */
extern char lbl_0012E208[];       /* "\n========== ERRORS ========== \n" */
extern char lbl_0012E228[];       /* "%s\n" */
extern char lbl_0012E240[];       /* " VERSION %s" */
extern char lbl_0012E24C[];       /* "\n========== FATAL ERROR ===========\n" */
extern char lbl_0012E274[];       /* "\n==================================\n" */

void bulletproof_printf(const char *str);
void pbErrorDie(void);
void ResetAllocTot(void);
void MBSetFontColor(unsigned int color);
void MBDrawText(int x, int y, char *str);
int sprintf(char *buf, const char *fmt, ...);
int vsprintf(char *buf, const char *fmt, va_list ap);
char *strcat(char *dst, const char *src);
void *memset(void *dst, int c, unsigned int n);
#pragma intrinsic(strcat, memset)

char *NextErrorStr(void) /* static in the original; global so the asm FatalErrorf links to it */
{
    int idx = next_error;

    next_error++;
    if (next_error >= max_scrolling_errors)
        next_error = 0;
    if (num_errors < max_scrolling_errors)
        num_errors++;
    else
        first_error = next_error;
    return errorlist[idx];
}

void FatalErrorC(const char *str, unsigned int color)
{
    lbl_0012ED1C = color;
    bulletproof_printf(str);
    pbErrorDie();
}

void ClearErrors(void)
{
    int i;

    break_wait = 0;
    for (i = 0; i < 8; i++)
        errorlist[i][0] = 0;
    first_error = 0;
    next_error = 0;
    num_errors = 0;
    max_scrolling_errors = 8;
}

void InitErrors(int errline, int max_scroll_err)
{
    PBGLOBAL *g = pbg;

    if (!errors_inited) {
        memset(empty_line, ' ', sizeof(empty_line));
        errors_inited = 1;
        empty_line[63] = 0;
        {
            int i;

            break_wait = 0;
            for (i = 0; i < 8; i++)
                errorlist[i][0] = 0;
            first_error = 0;
            next_error = 0;
            num_errors = 0;
            max_scrolling_errors = 8;
        }
        ResetAllocTot();
    }
    if (errline >= 0)
        ErrorLine = max_scrolling_errors + errline;
    else
        ErrorLine = ((MBV_FRAME *)g->frame_p)->height / 8 - 2;
    if (max_scroll_err > 0)
        max_scrolling_errors = max_scroll_err;
}

/* PrintErrors is in ml_error.3.c, FatalErrorf in ml_error.2.c. */
