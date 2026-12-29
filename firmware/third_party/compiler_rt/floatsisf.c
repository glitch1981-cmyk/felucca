// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Signed 32-bit integer to IEEE-754 binary32 conversion.
// Round-to-nearest, ties-to-even, matching LLVM compiler-rt.
#define SINGLE_PRECISION
#include "fp_lib.h"
#include "int_lib.h"

COMPILER_RT_ABI fp_t __floatsisf(si_int value) {
    const int width = (int)(sizeof value * CHAR_BIT);
    if (value == 0)
        return fromRep(0);

    rep_t sign = 0;
    su_int magnitude = (su_int)value;
    if (value < 0) {
        sign = signBit;
        magnitude = (su_int)0 - magnitude;
    }

    const int exponent = (width - 1) - __builtin_clz(magnitude);
    rep_t result;
    if (exponent <= significandBits) {
        const int shift = significandBits - exponent;
        result = ((rep_t)magnitude << shift) ^ implicitBit;
    } else {
        const int shift = exponent - significandBits;
        result = ((rep_t)magnitude >> shift) ^ implicitBit;
        const rep_t round = (rep_t)magnitude << (typeWidth - shift);
        if (round > signBit)
            result++;
        if (round == signBit)
            result += result & 1u;
    }

    result += (rep_t)(exponent + exponentBias) << significandBits;
    return fromRep(result | sign);
}
