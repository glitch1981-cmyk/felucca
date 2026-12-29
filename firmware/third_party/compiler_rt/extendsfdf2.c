// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// IEEE-754 binary32 to binary64 conversion for the pi32v2 soft-float ABI.
// The conversion is exact and does not perform floating-point arithmetic.
#include <stdint.h>

double __extendsfdf2(float value) {
    union { float f; uint32_t u; } src = { .f = value };
    union { double d; uint64_t u; } dst;
    const uint32_t sign = src.u >> 31;
    const uint32_t exp = (src.u >> 23) & 0xffu;
    const uint32_t frac = src.u & 0x7fffffu;
    uint64_t out;

    if (exp == 0xffu) {
        out = ((uint64_t)sign << 63) | (UINT64_C(0x7ff) << 52);
        if (frac) out |= (uint64_t)frac << 29;
    } else if (exp == 0) {
        if (frac == 0) {
            out = (uint64_t)sign << 63;
        } else {
            // Normalize the binary32 subnormal significand.
            uint32_t f = frac;
            int e = -126;
            while ((f & 0x800000u) == 0) { f <<= 1; --e; }
            f &= 0x7fffffu;
            out = ((uint64_t)sign << 63) |
                  ((uint64_t)(e + 1023) << 52) |
                  ((uint64_t)f << 29);
        }
    } else {
        out = ((uint64_t)sign << 63) |
              ((uint64_t)((int)exp - 127 + 1023) << 52) |
              ((uint64_t)frac << 29);
    }
    dst.u = out;
    return dst.d;
}
