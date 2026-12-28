// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// IEEE-754 binary32 conversion from unsigned 32-bit integer.
// Round-to-nearest, ties-to-even, matching LLVM compiler-rt.
#define SINGLE_PRECISION
#include "fp_lib.h"
#include "int_lib.h"

COMPILER_RT_ABI fp_t __floatunsisf(su_int a) {
    const int aWidth = sizeof a * CHAR_BIT;
    if (a == 0)
        return fromRep(0);

    const int exponent = (aWidth - 1) - __builtin_clz(a);
    rep_t result;
    if (exponent <= significandBits) {
        const int shift = significandBits - exponent;
        result = ((rep_t)a << shift) ^ implicitBit;
    } else {
        const int shift = exponent - significandBits;
        result = ((rep_t)a >> shift) ^ implicitBit;
        rep_t round = (rep_t)a << (typeWidth - shift);
        if (round > signBit)
            result++;
        if (round == signBit)
            result += result & 1;
    }
    result += (rep_t)(exponent + exponentBias) << significandBits;
    return fromRep(result);
}
