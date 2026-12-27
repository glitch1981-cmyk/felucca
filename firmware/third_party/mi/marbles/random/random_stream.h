// Copyright 2015 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------
//
// Stream of random values, filled from a hardware RNG, with a fallback
// mechanism.

#ifndef MARBLES_RANDOM_RANDOM_STREAM_H_
#define MARBLES_RANDOM_RANDOM_STREAM_H_

#include "stmlib/stmlib.h"

#include "stmlib/utils/ring_buffer.h"

#include "marbles/random/random_generator.h"

namespace marbles {

class RandomStream {
 public:
  RandomStream() { }
  ~RandomStream() { }
  
  inline void Init(RandomGenerator* fallback_generator) {
    fallback_generator_ = fallback_generator;
    buffer_.Init();
  }

  inline void Write(uint32_t value) {
    // buffer_.Swallow(1);
    // buffer_.Overwrite(value);
    if (buffer_.writable()) {
      buffer_.Overwrite(value);
    }
    fallback_generator_->Mix(value);
  }
  
  inline uint32_t GetWord() {
    if (buffer_.readable()) {
      return buffer_.ImmediateRead();
    } else {
      return fallback_generator_->GetWord();
    }
  }
  
  inline float GetFloat() {
    uint32_t word = GetWord();
    if (!word) return 0.0f;

    /* Exact IEEE-754 equivalent of float(word) / 2^32, without the
     * target's missing uint32->float soft-float helper. */
    uint32_t msb = 0u;
    for (uint32_t v = word; v >>= 1; ) ++msb;

    uint32_t exponent = msb + 95u;
    uint32_t significand;
    if (msb <= 23u) {
      significand = word << (23u - msb);
    } else {
      uint32_t shift = msb - 23u;
      significand = word >> shift;
      uint32_t mask = (1u << shift) - 1u;
      uint32_t remainder = word & mask;
      uint32_t halfway = 1u << (shift - 1u);
      if (remainder > halfway ||
          (remainder == halfway && (significand & 1u))) {
        ++significand;
        if (significand == 0x1000000u) {
          significand >>= 1;
          ++exponent;
        }
      }
    }

    union { float f; uint32_t u; } result;
    result.u = (exponent << 23) | (significand & 0x7FFFFFu);
    return result.f;
  }
  
 private:
  stmlib::RingBuffer<uint32_t, 128> buffer_;
  RandomGenerator* fallback_generator_;
  
  DISALLOW_COPY_AND_ASSIGN(RandomStream);
};

}  // namespace marbles

#endif  // MARBLES_RANDOM_RANDOM_STREAM_H_
