/* code\mb\ml_error.c, the file's tail: FatalErrorf. It follows the parked
   PrintErrors (docs/matching.md), so it is a unit of its own. */
#include <stdarg.h>
#include "mb/ml_lane.h"

extern char lbl_0012BAE8[]; /* "3.5", the version string */
extern char lbl_0012E240[]; /* " VERSION %s" */
extern char lbl_0012E24C[]; /* "\n========== FATAL ERROR ===========\n" */
extern char lbl_0012E274[]; /* "\n==================================\n" */

char *NextErrorStr(void); /* ml_error.c */
void PrintErrors(int fatal);
void bulletproof_printf(const char *str);
void pbErrorDie(void);
int sprintf(char *buf, const char *fmt, ...);
int vsprintf(char *buf, const char *fmt, va_list ap);
char *strcat(char *dst, const char *src);
#pragma intrinsic(strcat)

void FatalErrorf(const char *fmt, ...)
{
    char tbuf[0x20];
    char *s;
    va_list ap;

    s = NextErrorStr();
    va_start(ap, fmt);
    vsprintf(s, fmt, ap);
    s[63] = 0;
    PrintErrors(1);
    sprintf(tbuf, lbl_0012E240, lbl_0012BAE8);
    strcat(s, tbuf);
    bulletproof_printf(s);
    Errorf(lbl_0012E24C);
    Errorf(s);
    Errorf(lbl_0012E274);
    pbErrorDie();
}
