// SPDX-License-Identifier: Apache-2.0
// Minimal IEEE-754 ordered comparison helper for the pi32v2 soft-float ABI.
// LLVM lowers ordered float-greater-than to __gtsf2; this target toolchain
// does not ship that compiler-rt builtin.
#include <stdint.h>

int __gtsf2(float a, float b) {
    union { float f; uint32_t u; } x = { .f = a }, y = { .f = b };
    uint32_t ax = x.u & 0x7fffffffu;
    uint32_t ay = y.u & 0x7fffffffu;

    // Ordered comparisons are false for NaNs.
    if ((ax & 0x7f800000u) == 0x7f800000u && (ax & 0x007fffffu)) return 0;
    if ((ay & 0x7f800000u) == 0x7f800000u && (ay & 0x007fffffu)) return 0;

    // IEEE-754 considers both signed zero encodings equal.
    if (ax == 0 && ay == 0) return 0;
    if (x.u == y.u) return 0;

    const int sx = (int)(x.u >> 31);
    const int sy = (int)(y.u >> 31);
    if (sx != sy) return sx ? -1 : 1;
    if (!sx) return x.u > y.u ? 1 : -1;
    return x.u < y.u ? 1 : -1;
}
