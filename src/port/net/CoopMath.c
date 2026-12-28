// @lan: see CoopMath.h. Everything is calculated with twice the digits that the result has, so that what's rounded on the
// way doesn't show in it: it's nearly always the number that is closest to the true one.
#include "CoopMath.h"

#include <math.h> // (only sqrt, which every system rounds in the same way)
#include <stdint.h>

#ifdef __clang__
#pragma STDC FP_CONTRACT OFF // multiply first, round, then add
#endif

bool gCoopSameMath = false;

#define HALF_PI 1.5707963267948966
#define PI 3.141592653589793
// Half pi in two parts: a multiple of the first one, up to a few million times, is exact
#define HALF_PI_HIGH 1.5707963267341256
#define HALF_PI_LOW 6.077100506506192e-11

// x less the nearest multiple of half pi, which is counted in quarters of a turn
static double Turn(double x, int* quarters) {
    int count;

    if ((x > 1.0e6) || (x < -1.0e6)) {
        if ((x > 1.0e15) || (x < -1.0e15)) {
            x = 0.0; // (floats that large are more than a turn apart)
        }
        x -= (2.0 * PI) * (double) (int64_t) (x / (2.0 * PI));
    }
    count = (int) (x / HALF_PI + ((x >= 0.0) ? 0.5 : -0.5));
    *quarters = count & 3;
    return (x - count * HALF_PI_HIGH) - count * HALF_PI_LOW;
}

// For up to an eighth of a turn, as sums of powers
static double SmallSin(double x) {
    const double q = x * x;

    return x + x * q * (-1.0 / 6.0 + q * (1.0 / 120.0 + q * (-1.0 / 5040.0 + q * (1.0 / 362880.0 + q * (-1.0 / 39916800.0 +
           q * (1.0 / 6227020800.0))))));
}

static double SmallCos(double x) {
    const double q = x * x;

    return 1.0 + q * (-1.0 / 2.0 + q * (1.0 / 24.0 + q * (-1.0 / 720.0 + q * (1.0 / 40320.0 + q * (-1.0 / 3628800.0 +
           q * (1.0 / 479001600.0))))));
}

static double AnySin(double x, int more) {
    int quarters;
    const double rest = Turn(x, &quarters);

    switch ((quarters + more) & 3) {
        case 0:
            return SmallSin(rest);
        case 1:
            return SmallCos(rest);
        case 2:
            return -SmallSin(rest);
        default:
            return -SmallCos(rest);
    }
}

float CoopMath_Sin(float x) {
    return (x - x == 0.0f) ? (float) AnySin(x, 0) : (x - x); // (otherwise it isn't a number)
}

float CoopMath_Cos(float x) {
    return (x - x == 0.0f) ? (float) AnySin(x, 1) : (x - x);
}

static double AnyAtan(double x) {
    const bool minus = x < 0.0;
    double y = minus ? -x : x;
    double add = 0.0;
    double q;
    bool from = false;

    if (y > 1.0) { // a right angle less the other one
        y = 1.0 / y;
        from = true;
    }
    if (y > 0.2679491924311227) { // 15 degrees: 30 less
        y = (y * 1.7320508075688772 - 1.0) / (1.7320508075688772 + y);
        add = PI / 6.0;
    }
    q = y * y;
    y = add + (y + y * q * (-1.0 / 3.0 + q * (1.0 / 5.0 + q * (-1.0 / 7.0 + q * (1.0 / 9.0 + q * (-1.0 / 11.0 +
        q * (1.0 / 13.0 + q * (-1.0 / 15.0 + q * (1.0 / 17.0 + q * (-1.0 / 19.0 + q * (1.0 / 21.0)))))))))));
    if (from) {
        y = HALF_PI - y;
    }
    return minus ? -y : y;
}

float CoopMath_Atan(float x) {
    return (x == x) ? (float) AnyAtan(x) : x;
}

float CoopMath_Acos(float x) {
    const double wide = x;

    if (!((wide >= -1.0) && (wide <= 1.0))) {
        return (float) sqrt(-1.0); // not a number, as the system's
    }
    return (wide == -1.0) ? (float) PI : (float) (2.0 * AnyAtan(sqrt((1.0 - wide) / (1.0 + wide))));
}
