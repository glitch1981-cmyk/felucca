// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// IEEE-754 binary32 to signed 32-bit integer conversion.
// Semantics follow LLVM compiler-rt __fixsfsi: truncate toward zero and
// saturate values outside the signed 32-bit range.
#include <stdint.h>
#include <limits.h>

int32_t __fixsfsi(float value) {
    union { float f; uint32_t u; } src = { .f = value };
    const uint32_t sign = src.u >> 31;
    const uint32_t exp = (src.u >> 23) & 0xffu;
    const uint32_t frac = src.u & 0x7fffffu;

    if (exp == 0xffu)
        return sign ? INT32_MIN : INT32_MAX;

    const int exponent = (int)exp - 127;
    if (exponent < 0)
        return 0;

    const uint32_t significand = frac | 0x800000u;
    if (exponent > 31)
        return sign ? INT32_MIN : INT32_MAX;

    if (exponent == 31) {
        if (sign && significand == 0x800000u)
            return INT32_MIN;
        return sign ? INT32_MIN : INT32_MAX;
    }

    uint32_t magnitude;
    if (exponent < 23)
        magnitude = significand >> (23 - exponent);
    else
        magnitude = significand << (exponent - 23);

    if (sign)
        return -(int32_t)magnitude;
    return magnitude > INT32_MAX ? INT32_MAX : (int32_t)magnitude;
}
