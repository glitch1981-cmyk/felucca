//===-- lib/addsf3.c - Single-precision addition ------------------*- C -*-===//
//
// Derived from LLVM compiler-rt fp_add_impl.inc.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// FM-1 uses the IEEE-754 default rounding mode (round to nearest, ties even).
// This target's bundled runtime omits __addsf3, so provide the compiler-rt
// single-precision implementation without fenv dependencies.

#define SINGLE_PRECISION
#include "fp_lib.h"

COMPILER_RT_ABI fp_t __addsf3(fp_t a, fp_t b) {
  rep_t aRep = toRep(a);
  rep_t bRep = toRep(b);
  const rep_t aAbs = aRep & absMask;
  const rep_t bAbs = bRep & absMask;

  if (aAbs - REP_C(1) >= infRep - REP_C(1) ||
      bAbs - REP_C(1) >= infRep - REP_C(1)) {
    if (aAbs > infRep) return fromRep(aRep | quietBit);
    if (bAbs > infRep) return fromRep(bRep | quietBit);
    if (aAbs == infRep) {
      if ((aRep ^ bRep) == signBit) return fromRep(qnanRep);
      return a;
    }
    if (bAbs == infRep) return b;
    if (!aAbs) {
      if (!bAbs) return fromRep(aRep & bRep);
      return b;
    }
    if (!bAbs) return a;
  }

  if (bAbs > aAbs) {
    const rep_t t = aRep;
    aRep = bRep;
    bRep = t;
  }

  int aExponent = (aRep >> significandBits) & maxExponent;
  int bExponent = (bRep >> significandBits) & maxExponent;
  rep_t aSignificand = aRep & significandMask;
  rep_t bSignificand = bRep & significandMask;

  if (aExponent == 0) aExponent = normalize(&aSignificand);
  if (bExponent == 0) bExponent = normalize(&bSignificand);

  const rep_t resultSign = aRep & signBit;
  const bool subtraction = (aRep ^ bRep) & signBit;

  aSignificand = (aSignificand | implicitBit) << 3;
  bSignificand = (bSignificand | implicitBit) << 3;

  const unsigned int align = aExponent - bExponent;
  if (align) {
    if (align < typeWidth) {
      const bool sticky = (bSignificand << (typeWidth - align)) != 0;
      bSignificand = (bSignificand >> align) | sticky;
    } else {
      bSignificand = 1;
    }
  }

  if (subtraction) {
    aSignificand -= bSignificand;
    if (aSignificand == 0) return fromRep(0);
    if (aSignificand < (implicitBit << 3)) {
      const int shift = rep_clz(aSignificand) - rep_clz(implicitBit << 3);
      aSignificand <<= shift;
      aExponent -= shift;
    }
  } else {
    aSignificand += bSignificand;
    if (aSignificand & (implicitBit << 4)) {
      const bool sticky = aSignificand & 1;
      aSignificand = (aSignificand >> 1) | sticky;
      ++aExponent;
    }
  }

  if (aExponent >= maxExponent) return fromRep(infRep | resultSign);

  if (aExponent <= 0) {
    const int shift = 1 - aExponent;
    const bool sticky = (aSignificand << (typeWidth - shift)) != 0;
    aSignificand = (aSignificand >> shift) | sticky;
    aExponent = 0;
  }

  const int roundGuardSticky = aSignificand & 0x7;
  rep_t result = (aSignificand >> 3) & significandMask;
  result |= (rep_t)aExponent << significandBits;
  result |= resultSign;

  // IEEE-754 round-to-nearest, ties-to-even.
  if (roundGuardSticky > 0x4) ++result;
  if (roundGuardSticky == 0x4) result += result & 1;
  return fromRep(result);
}
