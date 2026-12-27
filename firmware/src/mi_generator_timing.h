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

/* Gate transitions produced sample-by-sample by original Marbles T outputs.
 * Felucca consumes note events at 32-sample control boundaries, so preserve
 * both edges even when a complete pulse fits inside one host block. */
/* At the FM-1's 32-sample control boundary, Marbles T may emit at most
 * one rising edge per lane per block. At 44.1 kHz and Felucca's 240 BPM
 * ceiling, 16x external 24-PPQN clock would be 1382.4 Hz (> 1 edge / 32
 * samples). Capping the 4x range's top rate detent to 100/127 selects the
 * upstream 3x divider instead (12x total, 1152 Hz maximum). At 215 BPM,
 * 16x is still 1376 Hz and remains representable. All other settings keep
 * the original upstream rate range. */
static inline uint8_t mi_generator_marbles_rate_limit(
    uint8_t rate, uint8_t range, uint16_t bpm)
{
    return (uint8_t)(range == 2u && bpm >= 216u && rate > 100u ? 100u : rate);
}

typedef struct {
    uint32_t last_rise;
    uint8_t rose;
    uint8_t fell;
    uint8_t high;
} mi_generator_gate_edges_t;

static inline mi_generator_gate_edges_t mi_generator_gate_scan(
    const uint8_t *gates, uint32_t samples, uint32_t stride, uint8_t was_high)
{
    mi_generator_gate_edges_t result = {0u, 0u, 0u, (uint8_t)(was_high != 0u)};
    uint32_t i;
    for (i = 0u; i < samples; ++i) {
        uint8_t high = (uint8_t)(gates[i * stride] != 0u);
        if (high && !result.high) {
            result.rose = 1u;
            result.last_rise = i;
        } else if (!high && result.high) {
            result.fell = 1u;
        }
        result.high = high;
    }
    return result;
}

#endif
