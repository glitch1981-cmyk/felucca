// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// IEEE-754 binary32 to unsigned 32-bit integer conversion.
// Truncates toward zero; negative and NaN inputs produce zero; positive
// overflow and +infinity saturate to UINT32_MAX.
#include <stdint.h>
#include <limits.h>

uint32_t __fixunssfsi(float value) {
    union { float f; uint32_t u; } src = { .f = value };
    const uint32_t sign = src.u >> 31;
    const uint32_t exp = (src.u >> 23) & 0xffu;
    const uint32_t frac = src.u & 0x7fffffu;

    if (sign || (exp == 0xffu && frac != 0))
        return 0;
    if (exp == 0xffu)
        return UINT32_MAX;

    const int exponent = (int)exp - 127;
    if (exponent < 0)
        return 0;
    if (exponent >= 32)
        return UINT32_MAX;

    const uint32_t significand = frac | 0x800000u;
    if (exponent < 23)
        return significand >> (23 - exponent);
    return significand << (exponent - 23);
}
