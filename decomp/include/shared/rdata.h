/* Float and double constants in .rdata, declared extern: the older way.
 *
 * Literals now work directly: tools/scripts/objfix.py turns the __real@<hex>
 * COMDAT a literal emits into a reference to __real_<hex>, the name
 * symbols.txt gives the asm .rdata copy (docs/matching.md). _real_<hex> in C
 * is that same symbol, so these declarations keep working. Add-only, sorted
 * by name; one line per constant. */
#ifndef SHARED_RDATA_H
#define SHARED_RDATA_H

extern const float _real_00000000;           /* 0.0f */
extern const double _real_0000000000000000;  /* 0.0 */
extern const float _real_283424dc;  /* 1e-14f */
extern const float _real_3638ef1d;  /* 2.7557319e-6 (1/9!) */
extern const float _real_39500d01;  /* 1.9841270e-4 (1/7!) */
extern const float _real_3c088889;  /* 8.3333338e-3 (1/5!) */
extern const float _real_3c800000;           /* 1/64.0f */
extern const float _real_3e2aaaab;  /* 0.16666667 (1/3!) */
extern const float _real_3f800000;  /* 1.0f */
extern const double _real_3fa1111110c7c411;  /* 0.0333333333 */
extern const double _real_3fa999999999999a;  /* 0.05 */
extern const double _real_3fe3333333333333;  /* 0.6 */
extern const double _real_3ff0000000000000;  /* 1.0 */
extern const double _real_3ff921fb54524550;  /* 1.570796327 (pi/2) */
extern const double _real_400921fb54524550;  /* 3.141592654 (pi) */
extern const double _real_4012d97c7f3db3fc;  /* 4.712388981 (3 pi/2) */
extern const double _real_401921fb54524550;  /* 6.283185308 (2 pi) */
extern const float _real_bf800000;  /* -1.0f */
extern const double _real_bfd0000000000000;  /* -0.25 */
extern const double _real_c00921fb54524550;  /* -3.141592654 (-pi) */

#endif
