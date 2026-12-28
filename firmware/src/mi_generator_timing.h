/* SPDX-License-Identifier: GPL-3.0-only
 * Felucca host timing adapter for Mutable Instruments Grids.
 * Grids advances 8 steps per quarter note and holds swing polarity for
 * two consecutive steps (step & 2), unlike Felucca STEP's every-step phase. */
#ifndef FELUCCA_MI_GENERATOR_TIMING_H
#define FELUCCA_MI_GENERATOR_TIMING_H

#include <stdint.h>

/* The external MIDI clock can run at a tempo different from the stored BPM.
 * Derive the Marbles rate-limit tempo from the active quarter-note sample span,
 * so its 32-sample event budget follows the clock actually driving the engine. */
static inline uint16_t mi_generator_bpm_from_beat_samples(uint32_t quarter_samples)
{
    uint64_t bpm;
    if (!quarter_samples)
        return 120u;
    bpm = ((uint64_t)44100u * 60u + quarter_samples / 2u) / quarter_samples;
    if (bpm < 40u) bpm = 40u;
    if (bpm > 240u) bpm = 240u;
    return (uint16_t)bpm;
}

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

/* Map an elapsed sample position onto the host control block exactly.
 * reciprocal = floor(UINT32_MAX / samples), prepared once per block. With
 * consumed <= samples and block_samples <= 128, the numerator fits uint32_t
 * for the supported external-clock span (samples <= 33075). The reciprocal
 * estimate is at most one low; the final multiply corrects that case.
 * This replaces a 64-bit divide in the per-pulse Grids loop. */
static inline uint32_t mi_generator_sample_position(
    uint32_t consumed, uint32_t block_samples, uint32_t samples,
    uint32_t reciprocal)
{
    uint32_t numerator = consumed * block_samples + samples - 1u;
    uint32_t position = (uint32_t)(((uint64_t)numerator * reciprocal) >> 32);
    if ((position + 1u) * samples <= numerator)
        ++position;
    return position;
}

/* Gate transitions produced sample-by-sample by original Marbles T outputs.
 * Felucca consumes note events at 32-sample control boundaries, so preserve
 * both edges even when a complete pulse fits inside one host block. */
/* The FM-1 starts/releases notes on 32-sample control boundaries. Marbles
 * CLUSTERS can multiply its T master ramp by 16, DIVIDER by 8, other models
 * by 1. Select the highest original T divider that fits the 44.1 kHz host
 * event budget; lower the requested range only if even the 0.25x divider
 * cannot fit. Integer rational arithmetic keeps this out of the audio FP path. */
static inline uint8_t mi_generator_marbles_max_divider_index(
    uint8_t range, uint16_t bpm, uint8_t model)
{
    static const uint8_t ratio_num[9] = {1u, 1u, 1u, 2u, 1u, 3u, 2u, 3u, 4u};
    static const uint8_t ratio_den[9] = {4u, 3u, 2u, 3u, 1u, 2u, 1u, 1u, 1u};
    static const uint8_t range_num[3] = {1u, 1u, 4u};
    static const uint8_t range_den[3] = {4u, 1u, 1u};
    static const uint8_t model_multiplier[7] = {1u, 16u, 1u, 1u, 8u, 1u, 1u};
    int i;
    if (range > 2u) range = 2u;
    if (model > 6u) model = 0u;
    for (i = 8; i >= 0; --i) {
        uint64_t lhs = (uint64_t)bpm * 24u * 32u *
                       ratio_num[i] * range_num[range] * model_multiplier[model];
        uint64_t rhs = (uint64_t)44100u * 60u * ratio_den[i] * range_den[range];
        if (lhs <= rhs)
            return (uint8_t)i;
    }
    return 0xFFu;
}

static inline uint8_t mi_generator_marbles_range_limit(
    uint8_t range, uint16_t bpm, uint8_t model)
{
    if (range > 2u) range = 2u;
    while (range > 0u &&
           mi_generator_marbles_max_divider_index(range, bpm, model) == 0xFFu)
        --range;
    return range;
}

static inline uint8_t mi_generator_marbles_rate_limit(
    uint8_t rate, uint8_t range, uint16_t bpm, uint8_t model)
{
    static const uint8_t max_rate_for_divider[9] = {
        25u, 36u, 46u, 57u, 68u, 79u, 89u, 100u, 127u
    };
    uint8_t effective_range = mi_generator_marbles_range_limit(range, bpm, model);
    uint8_t max_index = mi_generator_marbles_max_divider_index(
        effective_range, bpm, model);
    uint8_t maximum = max_index == 0xFFu ? 25u : max_rate_for_divider[max_index];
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
