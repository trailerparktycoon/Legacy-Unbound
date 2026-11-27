/* code\mb\vsprintf.c: isnan (isinf is folded into it by the retail link,
 * /OPT:ICF). sRound, exponent and cvt are vsprintf.3.c (non-matching);
 * vsprintf and sprintf are vsprintf.2.c. */

#include <string.h>

double modf(double x, double *ip);

extern char lbl_0012FB50[]; /* "Inf" */
extern char lbl_0012FB54[]; /* "NaN" */
extern char lbl_0012FB58[]; /* "0123456789abcdef" (for %p) */
extern char lbl_0012FB6C[]; /* "(null)" */
extern char lbl_0012FB74[]; /* "0123456789ABCDEF" */
extern char lbl_0012FB88[]; /* "0123456789abcdef" */
extern char lbl_0012FB9C[]; /* "bug in vsprintf: bad base" */

#define MAXEXP 308
#define MAXFRACT 39
#define DEFPREC 6
#define BUF (MAXEXP + MAXFRACT + 1)
#define PADSIZE 16

#define LONGINT 0x01
#define LONGDBL 0x02
#define SHORTINT 0x04
#define ALT 0x08
#define LADJUST 0x10
#define ZEROPAD 0x20
#define HEXPREFIX 0x40

#define to_digit(c) ((c) - '0')
#define is_digit(c) ((unsigned)to_digit(c) <= 9)
#define to_char(n) ((n) + '0')

#define va_arg(ap, t) (*(t *)((ap += sizeof(t)) - sizeof(t)))

int isnan(double x)
{
    if (!(x <= 0.0) && !(x >= 0.0))
        return 1;
    return 0;
}
