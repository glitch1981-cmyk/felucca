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
/* The FM-1 starts/releases notes on 32-sample control boundaries (1378.125
 * events/s at 44.1 kHz). Original Marbles T can multiply its master ramp:
 * CLUSTERS reaches 16x per output, DIVIDER reaches 8x, other models 1x.
 * Keep the original algorithms intact but constrain only the host clock
 * settings that could produce multiple same-lane edges inside one block. */
static inline uint8_t mi_generator_marbles_range_limit(uint8_t range, uint8_t model)
{
    if (model == 1u && range > 0u) /* CLUSTERS: allow its 16x output multiplier */
        return 0u;                 /* 0.25x T range */
    if (model == 4u && range > 1u) /* DIVIDER: allow its 8x output multiplier */
        return 1u;                 /* 1x T range */
    return range;
}

static inline uint8_t mi_generator_marbles_rate_limit(
    uint8_t rate, uint8_t range, uint16_t bpm, uint8_t model)
{
    uint8_t effective_range = mi_generator_marbles_range_limit(range, model);
    uint8_t maximum = 127u;
    if (model == 1u) {             /* CLUSTERS: max ratio 16:1 */
        if (bpm >= 216u)
            maximum = 100u;        /* 3:1 * 0.25x * 16 = 12x */
    } else if (model == 4u) {      /* DIVIDER: max ratio 8:1 */
        if (effective_range == 1u)
            maximum = bpm >= 216u ? 75u : 85u; /* 1.5x or 2x, then * 8 */
    } else if (effective_range == 2u && bpm >= 216u) {
        maximum = 100u;            /* 3:1 * 4x = 12x */
    }
    return (uint8_t)(rate > maximum ? maximum : rate);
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
