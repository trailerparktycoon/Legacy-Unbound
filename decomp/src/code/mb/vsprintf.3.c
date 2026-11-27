/* code\mb\vsprintf.c: sRound, exponent and cvt; the first two are statics
 * with register arguments that only keep them next to cvt. This unit is
 * sRound and exponent (0xAA9B0-0xAAB10), which match; statics.txt exports
 * them. cvt is the non-matching unit vsprintf.3b.c, which includes this
 * file: it keeps signp and endp in registers from entry in the
 * original (ecx, ebx); ours reloads them, so the registers and schedule
 * differ through the function. Same size, so the unit fits its range. */

#include <string.h>

double modf(double x, double *ip);

#define MAXEXP 308
#define MAXFRACT 39
#define BUF (MAXEXP + MAXFRACT + 1)

#define ALT 0x08

#define to_digit(c) ((c) - '0')
#define to_char(n) ((n) + '0')

static char *sRound(double fract, int *exp, char *start, char *end, char ch, char *signp)
{
    double tmp;

    if (fract)
        modf(fract * 10, &tmp);
    else
        tmp = to_digit(ch);
    if (tmp > 4) {
        for (;; --end) {
            if (*end == '.')
                --end;
            if (++*end <= '9')
                break;
            *end = '0';
            if (end == start) {
                if (exp) {
                    *end = '1';
                    ++*exp;
                } else {
                    *--end = '1';
                    --start;
                }
                break;
            }
        }
    } else if (*signp == '-') {
        for (;; --end) {
            if (*end == '.')
                --end;
            if (*end != '0')
                break;
            if (end == start)
                *signp = 0;
        }
    }
    return start;
}

static char *exponent(char *p, int exp, int fmtch)
{
    char *t;
    char expbuf[MAXEXP];

    *p++ = fmtch;
    if (exp < 0) {
        exp = -exp;
        *p++ = '-';
    } else
        *p++ = '+';
    t = expbuf + MAXEXP;
    if (exp > 9) {
        do {
            *--t = to_char(exp % 10);
        } while ((exp /= 10) > 9);
        *--t = to_char(exp);
        for (; t < expbuf + MAXEXP; *p++ = *t++)
            ;
    } else {
        *p++ = '0';
        *p++ = to_char(exp);
    }
    return p;
}

int cvt(double number, int prec, int flags, char *signp, int fmtch, char *startp, char *endp)
{
    char *p, *t;
    double fract;
    int dotrim, expcnt, gformat;
    double integer, tmp;

    dotrim = expcnt = gformat = 0;
    if (number < 0) {
        number = -number;
        *signp = '-';
    } else
        *signp = 0;

    fract = modf(number, &integer);

    t = ++startp;
    if (number >= 1)
        for (p = endp - 1; integer; ++expcnt) {
            tmp = modf(integer * .1, &integer);
            *p-- = '0' - (int)((tmp + .01) * -10);
        }
    else
        p = endp - 1;
    switch (fmtch) {
    case 'f':
        if (expcnt)
            for (; ++p < endp; *t++ = *p)
                ;
        else
            *t++ = '0';
        if (prec || flags & ALT)
            *t++ = '.';
        if (fract) {
            if (prec)
                do {
                    fract = modf(fract * 10, &tmp);
                    *t++ = to_char((int)tmp);
                } while (--prec && fract);
            if (fract)
                startp = sRound(fract, (int *)0, startp, t - 1, (char)0, signp);
        }
        for (; prec--; *t++ = '0')
            ;
        break;
    case 'e':
    case 'E':
    eformat:
        if (expcnt) {
            *t++ = *++p;
            if (prec || flags & ALT)
                *t++ = '.';
            for (; prec && ++p < endp; --prec)
                *t++ = *p;
            if (!prec && ++p < endp) {
                fract = 0;
                startp = sRound((double)0, &expcnt, startp, t - 1, *p, signp);
            }
            --expcnt;
        } else if (fract) {
            for (expcnt = -1;; --expcnt) {
                fract = modf(fract * 10, &tmp);
                if (tmp)
                    break;
            }
            *t++ = to_char((int)tmp);
            if (prec || flags & ALT)
                *t++ = '.';
        } else {
            *t++ = '0';
            if (prec || flags & ALT)
                *t++ = '.';
        }
        if (fract) {
            if (prec)
                do {
                    fract = modf(fract * 10, &tmp);
                    *t++ = to_char((int)tmp);
                } while (--prec && fract);
            if (fract)
                startp = sRound(fract, &expcnt, startp, t - 1, (char)0, signp);
        }
        for (; prec--; *t++ = '0')
            ;
        if (gformat && !(flags & ALT)) {
            while (t > startp && *--t == '0')
                ;
            if (*t == '.')
                --t;
            ++t;
        }
        t = exponent(t, expcnt, fmtch);
        break;
    case 'g':
    case 'G':
        if (!prec)
            ++prec;
        if (expcnt > prec || !expcnt && fract && fract < .0001) {
            --prec;
            fmtch -= 2;
            gformat = 1;
            goto eformat;
        }
        if (expcnt)
            for (; ++p < endp; *t++ = *p, --prec)
                ;
        else
            *t++ = '0';
        if (prec || flags & ALT) {
            dotrim = 1;
            *t++ = '.';
        } else
            dotrim = 0;
        if (fract) {
            if (prec) {
                do {
                    fract = modf(fract * 10, &tmp);
                    *t++ = to_char((int)tmp);
                } while (!tmp);
                while (--prec && fract) {
                    fract = modf(fract * 10, &tmp);
                    *t++ = to_char((int)tmp);
                }
            }
            if (fract)
                startp = sRound(fract, (int *)0, startp, t - 1, (char)0, signp);
        }
        if (flags & ALT)
            for (; prec--; *t++ = '0')
                ;
        else if (dotrim) {
            while (t > startp && *--t == '0')
                ;
            if (*t != '.')
                ++t;
        }
    }
    return t - startp;
}
