/* code\mb\vsprintf.c (second unit): vsprintf and sprintf, a 4.4BSD-style
 * formatter writing into a buffer. cvt (still asm) takes stack arguments.
 * isinf and isnan are inlined here; the retail image has one copy of them,
 * in vsprintf.c. */

#include <string.h>

/* The original walks its arguments as a pointer into the caller's stack,
 * which only works where they are all there (x86). Other builds take a
 * va_list and the compiler's va_arg; callers that pass (char *)&fmt + 4
 * have to build a va_list for them. A %ld argument is the game's 4-byte
 * long, an int where long is wider. Macros rather than typedefs, so cl
 * sees the unit as it was. */
#if defined(_M_IX86) || defined(__i386__)
#define VSPRINTF_STACK_ARGS 1
#define vsprintf_args char *
#define VSPRINTF_LONG long
#else
#define VSPRINTF_STACK_ARGS 0
#include <stdarg.h>
#define vsprintf_args va_list
#define VSPRINTF_LONG int
#endif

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

#if VSPRINTF_STACK_ARGS
#define va_arg(ap, t) (*(t *)((ap += sizeof(t)) - sizeof(t)))
#endif

int cvt(double number, int prec, int flags, char *signp, int fmtch, char *startp, char *endp);

static int isnan(double x)
{
    if (!(x <= 0.0) && !(x >= 0.0))
        return 1;
    return 0;
}

static int isinf(double x)
{
    if (!(x <= 0.0) && !(x >= 0.0))
        return 1;
    return 0;
}

#define PRINT(ptr, len) \
    { \
        memcpy(fp, (ptr), (len)); \
        fp += (len); \
    }
#define PAD(howmany, with) \
    { \
        if ((n = (howmany)) > 0) { \
            while (n > PADSIZE) { \
                PRINT(with, PADSIZE); \
                n -= PADSIZE; \
            } \
            PRINT(with, n); \
        } \
    }

#define SARG() \
    (flags & LONGINT ? va_arg(ap, VSPRINTF_LONG) : \
     flags & SHORTINT ? (long)(short)va_arg(ap, int) : \
     (long)va_arg(ap, int))
#define UARG() \
    (flags & LONGINT ? va_arg(ap, unsigned VSPRINTF_LONG) : \
     flags & SHORTINT ? (unsigned long)(unsigned short)va_arg(ap, int) : \
     (unsigned long)va_arg(ap, unsigned int))

int vsprintf(char *fp, const char *fmt0, vsprintf_args ap)
{
    char *fmt;
    int ch;
    int n;
    char *cp;
    int flags;
    int ret;
    int width;
    int prec;
    char sign;
    double _double;
    int fpprec;
    unsigned long _ulong;
    enum { OCT, DEC, HEX, BIN } base;
    int dprec;
    int fieldsz;
    int realsz;
    int size;
    char *xdigs = 0;
    char softsign;
    char buf[BUF];
    char ox[2];
    char *orig_fp = fp;
    const char VFP_blanks[PADSIZE] = { ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',
                                       ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ' };
    const char VFP_zeroes[PADSIZE] = { '0', '0', '0', '0', '0', '0', '0', '0',
                                       '0', '0', '0', '0', '0', '0', '0', '0' };

    fmt = (char *)fmt0;
    ret = 0;

    for (;;) {
        for (cp = fmt; (ch = *fmt) != '\0' && ch != '%'; fmt++)
            ;
        if ((n = fmt - cp) != 0) {
            PRINT(cp, n);
            ret += n;
        }
        if (ch == '\0')
            goto done;
        fmt++;

        flags = 0;
        dprec = 0;
        fpprec = 0;
        width = 0;
        prec = -1;
        sign = '\0';

    rflag:
        ch = *fmt++;
    reswitch:
        switch (ch) {
        case ' ':
            if (!sign)
                sign = ' ';
            goto rflag;
        case '#':
            flags |= ALT;
            goto rflag;
        case '*':
            if ((width = va_arg(ap, int)) >= 0)
                goto rflag;
            width = -width;
            /* FALLTHROUGH */
        case '-':
            flags |= LADJUST;
            goto rflag;
        case '+':
            sign = '+';
            goto rflag;
        case '.':
            if ((ch = *fmt++) == '*') {
                n = va_arg(ap, int);
                prec = n < 0 ? -1 : n;
                goto rflag;
            }
            n = 0;
            while (is_digit(ch)) {
                n = 10 * n + to_digit(ch);
                ch = *fmt++;
            }
            prec = n < 0 ? -1 : n;
            goto reswitch;
        case '0':
            flags |= ZEROPAD;
            goto rflag;
        case '1': case '2': case '3': case '4':
        case '5': case '6': case '7': case '8': case '9':
            n = 0;
            do {
                n = 10 * n + to_digit(ch);
                ch = *fmt++;
            } while (is_digit(ch));
            width = n;
            goto reswitch;
        case 'L':
            flags |= LONGDBL;
            goto rflag;
        case 'h':
            flags |= SHORTINT;
            goto rflag;
        case 'l':
            flags |= LONGINT;
            goto rflag;
        case 'c':
            *(cp = buf) = va_arg(ap, int);
            size = 1;
            sign = '\0';
            break;
        case 'D':
            flags |= LONGINT;
            /* FALLTHROUGH */
        case 'd':
        case 'i':
            _ulong = SARG();
            if ((long)_ulong < 0) {
                _ulong = -_ulong;
                sign = '-';
            }
            base = DEC;
            goto number;
        case 'e':
        case 'E':
        case 'f':
        case 'g':
        case 'G':
            _double = va_arg(ap, double);
            if (isinf(_double)) {
                if (_double < 0)
                    sign = '-';
                cp = lbl_0012FB50;
                size = 3;
                break;
            }
            if (isnan(_double)) {
                cp = lbl_0012FB54;
                size = 3;
                break;
            }
            if (prec > MAXFRACT) {
                if (ch != 'g' && ch != 'G' || (flags & ALT))
                    fpprec = prec - MAXFRACT;
                prec = MAXFRACT;
            } else if (prec == -1)
                prec = DEFPREC;
            cp = buf;
            *cp = '\0';
            size = cvt(_double, prec, flags, &softsign, ch, cp, buf + sizeof(buf));
            if (softsign)
                sign = '-';
            if (*buf == '\0')
                ++cp;
            break;
        case 'n':
            if (flags & LONGINT)
                *va_arg(ap, VSPRINTF_LONG *) = ret;
            else if (flags & SHORTINT)
                *va_arg(ap, short *) = ret;
            else
                *va_arg(ap, int *) = ret;
            continue;
        case 'O':
            flags |= LONGINT;
            /* FALLTHROUGH */
        case 'o':
            _ulong = UARG();
            base = OCT;
            goto nosign;
        case 'p':
            _ulong = (unsigned long)va_arg(ap, void *);
            base = HEX;
            xdigs = lbl_0012FB58;
            flags |= HEXPREFIX;
            ch = 'x';
            goto nosign;
        case 's':
            if ((cp = va_arg(ap, char *)) == 0)
                cp = lbl_0012FB6C;
            if (prec >= 0) {
                char *p = memchr(cp, 0, prec);

                if (p != 0) {
                    size = p - cp;
                    if (size > prec)
                        size = prec;
                } else
                    size = prec;
            } else
                size = strlen(cp);
            sign = '\0';
            break;
        case 'U':
            flags |= LONGINT;
            /* FALLTHROUGH */
        case 'u':
            _ulong = UARG();
            base = DEC;
            goto nosign;
        case 'B':
        case 'b':
            _ulong = UARG();
            base = BIN;
            goto nosign;
        case 'X':
            xdigs = lbl_0012FB74;
            goto hex;
        case 'x':
            xdigs = lbl_0012FB88;
        hex:
            _ulong = UARG();
            base = HEX;
            if (flags & ALT && _ulong != 0)
                flags |= HEXPREFIX;
        nosign:
            sign = '\0';
        number:
            if ((dprec = prec) >= 0)
                flags &= ~ZEROPAD;
            cp = buf + BUF;
            if (_ulong != 0 || prec != 0) {
                switch (base) {
                case OCT:
                    do {
                        *--cp = to_char(_ulong & 7);
                        _ulong >>= 3;
                    } while (_ulong);
                    if (flags & ALT && *cp != '0')
                        *--cp = '0';
                    break;
                case DEC:
                    while (_ulong >= 10) {
                        *--cp = to_char(_ulong % 10);
                        _ulong /= 10;
                    }
                    *--cp = to_char(_ulong);
                    break;
                case HEX:
                    do {
                        *--cp = xdigs[_ulong & 15];
                        _ulong >>= 4;
                    } while (_ulong);
                    break;
                case BIN:
                    do {
                        *--cp = to_char(_ulong & 1);
                        _ulong >>= 1;
                    } while (_ulong);
                    break;
                default:
                    cp = lbl_0012FB9C;
                    size = strlen(cp);
                    goto skipsize;
                }
            }
            size = buf + BUF - cp;
        skipsize:
            break;
        default:
            if (ch == '\0')
                goto done;
            cp = buf;
            *cp = ch;
            size = 1;
            sign = '\0';
            break;
        }

        fieldsz = size + fpprec;
        if (sign)
            fieldsz++;
        else if (flags & HEXPREFIX)
            fieldsz += 2;
        realsz = dprec > fieldsz ? dprec : fieldsz;

        if ((flags & (LADJUST | ZEROPAD)) == 0)
            PAD(width - realsz, VFP_blanks);
        if (sign) {
            PRINT(&sign, 1);
        } else if (flags & HEXPREFIX) {
            ox[0] = '0';
            ox[1] = ch;
            PRINT(ox, 2);
        }
        if ((flags & (LADJUST | ZEROPAD)) == ZEROPAD)
            PAD(width - realsz, VFP_zeroes);
        PAD(dprec - fieldsz, VFP_zeroes);
        PRINT(cp, size);
        PAD(fpprec, VFP_zeroes);
        if (flags & LADJUST)
            PAD(width - realsz, VFP_blanks);
        ret += width > realsz ? width : realsz;
        *fp = 0;
    }
done:
    *fp = 0;
    return strlen(orig_fp);
}

int sprintf(char *buf, const char *fmt, ...)
{
#if VSPRINTF_STACK_ARGS
    return vsprintf(buf, fmt, (char *)&fmt + sizeof(fmt));
#else
    va_list ap;
    int ret;

    va_start(ap, fmt);
    ret = vsprintf(buf, fmt, ap);
    va_end(ap);
    return ret;
#endif
}
