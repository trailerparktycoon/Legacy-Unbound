/* Functional C for the Xbox C runtime's x87 math routines: sin, cos,
 * acos and fmod (docs/functional-c-experiment.md, batch 2).
 *
 * The originals run fsin, fcos, fpatan and fprem. Those return a full
 * 64-bit significand whatever the precision control says, and the caller
 * gets that 80-bit value in ST(0). So these functions work on XcrtX87
 * values: an x87 extended number as its 64-bit significand and its
 * sign/exponent word, in portable C (no long double, no x87). The
 * xcrt_*_d forms take and return doubles, rounding the extended result
 * once more as a store to a double would.
 *
 * sin and cos reduce the argument by the x87's 66-bit pi exactly, as the
 * hardware does, and so match it where libm's correctly reduced sin
 * would not (near multiples of pi). Results agree with the hardware to
 * the last bit except where the hardware itself is off by an ulp of its
 * 64-bit result (difftest.c counts how often).
 */
#ifndef GDL_X87MATH_H
#define GDL_X87MATH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct XcrtX87 {
    uint64_t mant;      /* explicit integer bit at bit 63 */
    uint16_t se;        /* sign (bit 15) and biased exponent (bias 16383) */
} XcrtX87;

XcrtX87 xcrt_x87_from_double(double d);
/* Round to nearest even, as fstp qword under round-to-nearest. */
double xcrt_x87_to_double(XcrtX87 x);

XcrtX87 xcrt_sin_x87(XcrtX87 x);
XcrtX87 xcrt_cos_x87(XcrtX87 x);
XcrtX87 xcrt_acos_x87(double x);
XcrtX87 xcrt_fmod_x87(double x, double y);

double xcrt_sin_d(double x);
double xcrt_cos_d(double x);
double xcrt_acos_d(double x);
double xcrt_fmod_d(double x, double y);

#ifdef __cplusplus
}
#endif

#endif
