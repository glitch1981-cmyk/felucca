// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#define SINGLE_PRECISION
#include "fp_lib.h"
// IEEE-754 binary32 comparison helpers, derived from LLVM compiler-rt.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "fp_lib.h"

typedef long CMP_RESULT;
enum { LE_LESS=-1, LE_EQUAL=0, LE_GREATER=1, LE_UNORDERED=1 };

static inline CMP_RESULT __leXf2__(fp_t a, fp_t b) {
  const srep_t ai=toRep(a), bi=toRep(b);
  const rep_t aa=ai & absMask, ba=bi & absMask;
  if (aa>infRep || ba>infRep) return LE_UNORDERED;
  if ((aa|ba)==0) return LE_EQUAL;
  if ((ai&bi)>=0) return ai<bi ? LE_LESS : (ai==bi ? LE_EQUAL : LE_GREATER);
  return ai>bi ? LE_LESS : (ai==bi ? LE_EQUAL : LE_GREATER);
}
enum { GE_LESS=-1, GE_EQUAL=0, GE_GREATER=1, GE_UNORDERED=-1 };
static inline CMP_RESULT __geXf2__(fp_t a, fp_t b) {
  const srep_t ai=toRep(a), bi=toRep(b);
  const rep_t aa=ai & absMask, ba=bi & absMask;
  if (aa>infRep || ba>infRep) return GE_UNORDERED;
  if ((aa|ba)==0) return GE_EQUAL;
  if ((ai&bi)>=0) return ai<bi ? GE_LESS : (ai==bi ? GE_EQUAL : GE_GREATER);
  return ai>bi ? GE_LESS : (ai==bi ? GE_EQUAL : GE_GREATER);
}

long __lesf2(fp_t a, fp_t b) { return __leXf2__(a,b); }
long __gesf2(fp_t a, fp_t b) { return __geXf2__(a,b); }
long __ltsf2(fp_t a, fp_t b) { return __leXf2__(a,b); }
long __gtsf2(fp_t a, fp_t b) { return __geXf2__(a,b); }
long __eqsf2(fp_t a, fp_t b) { return __leXf2__(a,b); }
long __nesf2(fp_t a, fp_t b) { return __leXf2__(a,b); }
