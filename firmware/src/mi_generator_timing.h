/* SPDX-License-Identifier: GPL-3.0-only
 * Felucca host timing adapter for Mutable Instruments Grids.
 * Grids advances 8 steps per quarter note and holds swing polarity for
 * two consecutive steps (step & 2), unlike Felucca STEP's every-step phase. */
#ifndef FELUCCA_MI_GENERATOR_TIMING_H
#define FELUCCA_MI_GENERATOR_TIMING_H

#include <stdint.h>

static inline uint32_t mi_generator_step_length_for_swing(
    uint32_t quarter_samples, uint32_t swing, uint8_t step_index)
{
    uint32_t base = quarter_samples / 8u;
    uint32_t amount;
    if (swing > 100u)
        swing = 100u;
    amount = (uint32_t)((uint64_t)base * swing / 250u);
    return (step_index & 2u) ? base - amount : base + amount;
}

#endif
