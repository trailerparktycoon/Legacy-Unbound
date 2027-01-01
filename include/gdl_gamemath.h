/* The game's maths, the same bits on every platform (docs/determinism.md,
 * "One maths library").
 *
 * Force-included into the game's own code (gdl_game, src/game/
 * CMakeLists.txt) after the C library's <math.h>, so the decomp's calls to
 * sin, cos, tan, atan, atan2, acos and log go to src/game/gamemath.c
 * instead of the platform's libm. Each C library rounds these its own way
 * on a few inputs (MSVC's CRT, newlib on the Switch, glibc, Apple's libm),
 * and the game keeps the results: a camera angle a bit off moved an item
 * across the edge of the view on one console only, so a monster generator
 * spawned on the Switch and not on the PC (a LAN desync, 2026-11-28).
 * sqrt, floor, fmod and modf are exact in IEEE arithmetic and stay the
 * C library's. */
#ifndef GDL_GAMEMATH_H
#define GDL_GAMEMATH_H

/* No C library header here: the decomp's own units define what they
 * would declare (vsprintf.c's va_list, mb_blit's floorf, pb_texture's
 * malloc). A later <math.h> declares the same functions under these names;
 * in C++ its float overloads become gdl_* overloads too. */
#ifdef __cplusplus
extern "C" {
#endif

double gdl_sin(double x);
double gdl_cos(double x);
double gdl_tan(double x);
double gdl_atan(double x);
double gdl_atan2(double y, double x);
double gdl_acos(double x);
double gdl_log(double x);

#ifdef __cplusplus
}
#endif

#if defined(__linux__) && !defined(GDL_GAMEMATH_IMPL)
/* glibc's <math.h> declares sin and the rest through __MATHCALL_VEC, which
 * pastes the (by then renamed) name onto __DECL_SIMD_: __DECL_SIMD_gdl_sin
 * for each floating type, which glibc never defines, so the declaration
 * doesn't parse. Empty, as glibc's own stubs are (libm-simd-decl-stubs.h):
 * the gdl_* names get no vector variants. Other C libraries don't use
 * these names. */
#define __DECL_SIMD_gdl_sin
#define __DECL_SIMD_gdl_sinf
#define __DECL_SIMD_gdl_sinl
#define __DECL_SIMD_gdl_sinf16
#define __DECL_SIMD_gdl_sinf32
#define __DECL_SIMD_gdl_sinf64
#define __DECL_SIMD_gdl_sinf128
#define __DECL_SIMD_gdl_sinf32x
#define __DECL_SIMD_gdl_sinf64x
#define __DECL_SIMD_gdl_sinf128x
#define __DECL_SIMD_gdl_cos
#define __DECL_SIMD_gdl_cosf
#define __DECL_SIMD_gdl_cosl
#define __DECL_SIMD_gdl_cosf16
#define __DECL_SIMD_gdl_cosf32
#define __DECL_SIMD_gdl_cosf64
#define __DECL_SIMD_gdl_cosf128
#define __DECL_SIMD_gdl_cosf32x
#define __DECL_SIMD_gdl_cosf64x
#define __DECL_SIMD_gdl_cosf128x
#define __DECL_SIMD_gdl_tan
#define __DECL_SIMD_gdl_tanf
#define __DECL_SIMD_gdl_tanl
#define __DECL_SIMD_gdl_tanf16
#define __DECL_SIMD_gdl_tanf32
#define __DECL_SIMD_gdl_tanf64
#define __DECL_SIMD_gdl_tanf128
#define __DECL_SIMD_gdl_tanf32x
#define __DECL_SIMD_gdl_tanf64x
#define __DECL_SIMD_gdl_tanf128x
#define __DECL_SIMD_gdl_atan
#define __DECL_SIMD_gdl_atanf
#define __DECL_SIMD_gdl_atanl
#define __DECL_SIMD_gdl_atanf16
#define __DECL_SIMD_gdl_atanf32
#define __DECL_SIMD_gdl_atanf64
#define __DECL_SIMD_gdl_atanf128
#define __DECL_SIMD_gdl_atanf32x
#define __DECL_SIMD_gdl_atanf64x
#define __DECL_SIMD_gdl_atanf128x
#define __DECL_SIMD_gdl_atan2
#define __DECL_SIMD_gdl_atan2f
#define __DECL_SIMD_gdl_atan2l
#define __DECL_SIMD_gdl_atan2f16
#define __DECL_SIMD_gdl_atan2f32
#define __DECL_SIMD_gdl_atan2f64
#define __DECL_SIMD_gdl_atan2f128
#define __DECL_SIMD_gdl_atan2f32x
#define __DECL_SIMD_gdl_atan2f64x
#define __DECL_SIMD_gdl_atan2f128x
#define __DECL_SIMD_gdl_acos
#define __DECL_SIMD_gdl_acosf
#define __DECL_SIMD_gdl_acosl
#define __DECL_SIMD_gdl_acosf16
#define __DECL_SIMD_gdl_acosf32
#define __DECL_SIMD_gdl_acosf64
#define __DECL_SIMD_gdl_acosf128
#define __DECL_SIMD_gdl_acosf32x
#define __DECL_SIMD_gdl_acosf64x
#define __DECL_SIMD_gdl_acosf128x
#define __DECL_SIMD_gdl_log
#define __DECL_SIMD_gdl_logf
#define __DECL_SIMD_gdl_logl
#define __DECL_SIMD_gdl_logf16
#define __DECL_SIMD_gdl_logf32
#define __DECL_SIMD_gdl_logf64
#define __DECL_SIMD_gdl_logf128
#define __DECL_SIMD_gdl_logf32x
#define __DECL_SIMD_gdl_logf64x
#define __DECL_SIMD_gdl_logf128x
#endif

#ifndef GDL_GAMEMATH_IMPL
#define sin gdl_sin
#define cos gdl_cos
#define tan gdl_tan
#define atan gdl_atan
#define atan2 gdl_atan2
#define acos gdl_acos
#define log gdl_log
#ifndef __cplusplus
/* With equal keys, what bsearch finds and where qsort leaves them depend
 * on the algorithm: the Xbox's and Windows' C runtimes share one, the
 * other C libraries don't (src/functional/crtstr/search.c). */
#define qsort gdl_qsort
#define bsearch gdl_bsearch
#endif
#endif

#endif
