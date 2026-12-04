/* gamemath.c (include/gdl_gamemath.h): close to the C library's answers,
 * the C standard's special cases, and fixed bits for fixed inputs, so a
 * platform whose build computes them differently fails here first. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

double gdl_sin(double x);
double gdl_cos(double x);
double gdl_tan(double x);
double gdl_atan(double x);
double gdl_atan2(double y, double x);
double gdl_acos(double x);
double gdl_log(double x);

static int fails;

static uint64_t bits(double d)
{
    uint64_t u;
    memcpy(&u, &d, sizeof u);
    return u;
}

static void near(const char *what, double x, double got, double want, double rel)
{
    double err = fabs(got - want), lim = rel * (fabs(want) > 1e-300 ? fabs(want) : 1e-300);
    if (!(err <= lim) && !(err < 1e-300)) {
        printf("FAIL %s(%.17g): %.17g, C library %.17g\n", what, x, got, want);
        fails++;
    }
}

static void same(const char *what, double got, double want)
{
    if (bits(got) != bits(want) && !(got != got && want != want)) {
        printf("FAIL %s: %.17g (%016llx), want %.17g (%016llx)\n", what, got, (unsigned long long)bits(got), want,
               (unsigned long long)bits(want));
        fails++;
    }
}

static uint64_t rng = 0x9E3779B97F4A7C15ull;

static double uniform(double lo, double hi)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return lo + (hi - lo) * (double)(rng >> 11) / 9007199254740992.0;
}

int main(void)
{
    const double pi = 3.14159265358979311600;
    int i;
    uint64_t h = 0xCBF29CE484222325ull;

    for (i = 0; i < 200000; i++) {
        double a = uniform(-50.0, 50.0), y = uniform(-500.0, 500.0), x = uniform(-500.0, 500.0);
        double u = uniform(-1.0, 1.0), p = uniform(1e-6, 1e6);
        near("atan", a, gdl_atan(a), atan(a), 1e-15);
        near("atan2", y, gdl_atan2(y, x), atan2(y, x), 1e-15);
        near("log", p, gdl_log(p), log(p), 1e-15);
        near("sin", a, gdl_sin(a), sin(a), 1e-12);
        near("cos", a, gdl_cos(a), cos(a), 1e-12);
        near("acos", u, gdl_acos(u), acos(u), 1e-15);
        if (fabs(cos(a)) > 1e-3)
            near("tan", a, gdl_tan(a), tan(a), 1e-12);
        if (i < 1000) {
            uint64_t v[5] = {bits(gdl_atan2(y, x)), bits(gdl_atan(a)), bits(gdl_log(p)), bits(gdl_sin(a)),
                             bits(gdl_tan(a))};
            for (int k = 0; k < 5; k++)
                h = (h ^ v[k]) * 0x100000001B3ull;
        }
    }
    /* C11 Annex F's atan2 cases, signed zeros included. */
    same("atan2(+0,+0)", gdl_atan2(0.0, 0.0), 0.0);
    same("atan2(-0,+0)", gdl_atan2(-0.0, 0.0), -0.0);
    same("atan2(+0,-0)", gdl_atan2(0.0, -0.0), pi);
    same("atan2(-0,-0)", gdl_atan2(-0.0, -0.0), -pi);
    same("atan2(+0,-1)", gdl_atan2(0.0, -1.0), pi);
    same("atan2(-0,-1)", gdl_atan2(-0.0, -1.0), -pi);
    same("atan2(-0,1)", gdl_atan2(-0.0, 1.0), -0.0);
    same("atan2(1,0)", gdl_atan2(1.0, 0.0), pi / 2);
    same("atan2(-1,-0)", gdl_atan2(-1.0, -0.0), -pi / 2);
    same("atan(-0)", gdl_atan(-0.0), -0.0);
    same("atan(inf)", gdl_atan(HUGE_VAL), pi / 2);
    same("log(1)", gdl_log(1.0), 0.0);
    same("log(0)", gdl_log(0.0), -HUGE_VAL);
    same("log(inf)", gdl_log(HUGE_VAL), HUGE_VAL);
    if (!(gdl_log(-1.0) != gdl_log(-1.0))) {
        printf("FAIL log(-1) is not NaN\n");
        fails++;
    }
    near("atan2(1,1)", 1.0, gdl_atan2(1.0, 1.0), pi / 4, 2.3e-16);
    near("log(2)", 2.0, gdl_log(2.0), 0.69314718055994531, 2.3e-16);
    /* The first 1,000 inputs' results, bit for bit, as the PC computes them
     * (2026-11-28): every platform must give the same. */
    if (h != 0x121b6b1d12e023cbull) {
        printf("FAIL the results' bits differ from the PC's (121b6b1d12e023cb)\n");
        fails++;
    }
    printf("gamemath: %s, bits %016llx\n", fails ? "FAIL" : "pass", (unsigned long long)h);
    return fails != 0;
}
