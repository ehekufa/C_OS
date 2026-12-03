#ifndef COS_MATH_UTIL_HPP
#define COS_MATH_UTIL_HPP

#include "types.h"

namespace cos_math {

static inline int abs_i(int v) { return v < 0 ? -v : v; }
static inline int min_i(int a, int b) { return a < b ? a : b; }
static inline int max_i(int a, int b) { return a > b ? a : b; }
static inline int clamp_i(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Integer square root */
static inline uint32_t isqrt32(uint32_t n) {
    if (n == 0) return 0;
    uint32_t res = 0;
    uint32_t bit = 1U << 30;
    while (bit > n) bit >>= 2;
    while (bit != 0) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

/* Fixed-point sin1024: angle 0..1023 (full circle = 1024), returns -256..+256 */
static inline int sin1024(int angle) {
    angle &= 1023;
    bool neg = false;
    if (angle >= 512) {
        angle -= 512;
        neg = true;
    }
    if (angle >= 256) {
        angle = 512 - angle;
    }
    int p = (angle * (512 - angle)) >> 8; /* 0..256 */
    int p2 = (p * p) >> 8;
    int val = (198 * p + 58 * p2 + 128) >> 8;
    return neg ? -val : val;
}

static inline int cos1024(int angle) {
    return sin1024(angle + 256);
}

} // namespace cos_math

#endif
