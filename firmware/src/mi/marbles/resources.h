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
// Resources definitions.
//
// Automatically generated with:
// make resources


#ifndef MARBLES_RESOURCES_H_
#define MARBLES_RESOURCES_H_
#include "stmlib/stmlib.h"
namespace marbles {
extern const uint8_t lut_raised_cosine[];
extern const uint8_t lut_logit[];
extern const uint8_t dist_icdf_0_0[];
extern const uint8_t dist_icdf_0_1[];
extern const uint8_t dist_icdf_0_2[];
extern const uint8_t dist_icdf_0_3[];
extern const uint8_t dist_icdf_0_4[];
extern const uint8_t dist_icdf_0_5[];
extern const uint8_t dist_icdf_0_6[];
extern const uint8_t dist_icdf_0_7[];
extern const uint8_t dist_icdf_0_8[];
extern const uint8_t dist_icdf_1_0[];
extern const uint8_t dist_icdf_1_1[];
extern const uint8_t dist_icdf_1_2[];
extern const uint8_t dist_icdf_1_3[];
extern const uint8_t dist_icdf_1_4[];
extern const uint8_t dist_icdf_1_5[];
extern const uint8_t dist_icdf_1_6[];
extern const uint8_t dist_icdf_1_7[];
extern const uint8_t dist_icdf_1_8[];
extern const uint8_t dist_icdf_2_0[];
extern const uint8_t dist_icdf_2_1[];
extern const uint8_t dist_icdf_2_2[];
extern const uint8_t dist_icdf_2_3[];
extern const uint8_t dist_icdf_2_4[];
extern const uint8_t dist_icdf_2_5[];
extern const uint8_t dist_icdf_2_6[];
extern const uint8_t dist_icdf_2_7[];
extern const uint8_t dist_icdf_2_8[];
extern const uint8_t dist_icdf_3_0[];
extern const uint8_t dist_icdf_3_1[];
extern const uint8_t dist_icdf_3_2[];
extern const uint8_t dist_icdf_3_3[];
extern const uint8_t dist_icdf_3_4[];
extern const uint8_t dist_icdf_3_5[];
extern const uint8_t dist_icdf_3_6[];
extern const uint8_t dist_icdf_3_7[];
extern const uint8_t dist_icdf_3_8[];
extern const uint8_t dist_icdf_4_0[];
extern const uint8_t dist_icdf_4_1[];
extern const uint8_t dist_icdf_4_2[];
extern const uint8_t dist_icdf_4_3[];
extern const uint8_t dist_icdf_4_4[];
extern const uint8_t dist_icdf_4_5[];
extern const uint8_t dist_icdf_4_6[];
extern const uint8_t dist_icdf_4_7[];
extern const uint8_t dist_icdf_4_8[];
extern const uint8_t* const distributions_table[];
inline uint16_t ReadPacked12(const uint8_t* data, size_t index) {
  size_t pair = index >> 1;
  const uint8_t* p = data + pair * 3;
  if (index & 1u) return static_cast<uint16_t>((p[1] >> 4) | (static_cast<uint16_t>(p[2]) << 4));
  return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1] & 0x0f) << 8));
}
inline float InterpolatePacked12(const uint8_t* data, float phase, size_t size) {
  if (phase <= 0.0f) return static_cast<float>(ReadPacked12(data, 0)) * (1.0f / 4095.0f);
  if (phase >= 1.0f) return static_cast<float>(ReadPacked12(data, size)) * (1.0f / 4095.0f);
  float position = phase * static_cast<float>(size);
  size_t index = static_cast<size_t>(position);
  float fraction = position - static_cast<float>(index);
  float a = static_cast<float>(ReadPacked12(data, index));
  float b = static_cast<float>(ReadPacked12(data, index + 1));
  return (a + (b - a) * fraction) * (1.0f / 4095.0f);
}
}  // namespace marbles
#endif  // MARBLES_RESOURCES_H_
