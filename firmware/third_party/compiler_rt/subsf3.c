// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// IEEE-754 binary32 subtraction for the pi32v2 soft-float ABI.
// a - b is implemented as a + (-b), flipping only b's sign bit so that
// the compiler cannot recursively lower unary floating-point arithmetic.
#include <stdint.h>

extern float __addsf3(float a, float b);

float __subsf3(float a, float b) {
    union { float f; uint32_t u; } rhs = { .f = b };
    rhs.u ^= 0x80000000u;
    return __addsf3(a, rhs.f);
}
