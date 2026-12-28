/* SPDX-License-Identifier: GPL-3.0-only
 * Host regression tests for the Felucca/Grids/Marbles timing adapter. */
#include <stdint.h>
#include <stdio.h>
#include "mi_generator_timing.h"

static int check(const char *name, int ok)
{
    printf("MI generator timing: %s %s\n", name, ok ? "ok" : "FAIL");
    return ok;
}

/* Mirror the upstream TGenerator's HysteresisQuantizer2 mapping from RATE
 * to its nine external-clock divider ratios. */
static uint8_t upstream_t_rate_divider_index_from_state(uint8_t rate, uint8_t previous)
{
    float semitones = ((float)rate / 127.0f) * 120.0f - 60.0f;
    float value = (1.05f * semitones / 96.0f + 0.5f) * 9.0f - 0.5f;
    float hysteresis_sign = value > (float)previous ? -1.0f : 1.0f;
    int q = (int)(value + hysteresis_sign * 0.05f + 0.5f);
    if (q < 0) q = 0;
    if (q > 8) q = 8;
    return (uint8_t)q;
}

static uint8_t upstream_t_rate_divider_index(uint8_t rate)
{
    return upstream_t_rate_divider_index_from_state(rate, 0u);
}

static float upstream_t_max_output_hz(uint8_t rate, uint8_t range,
                                      uint16_t bpm, uint8_t model)
{
    static const float divider[9] = {
        0.25f, 1.0f / 3.0f, 0.5f, 2.0f / 3.0f, 1.0f,
        1.5f, 2.0f, 3.0f, 4.0f
    };
    static const float range_factor[3] = {0.25f, 1.0f, 4.0f};
    static const float model_factor[7] = {1.0f, 16.0f, 1.0f, 1.0f, 8.0f, 1.0f, 1.0f};
    return ((float)bpm * 24.0f / 60.0f) *
           divider[upstream_t_rate_divider_index(rate)] *
           range_factor[range] * model_factor[model];
}

static int test_all_marbles_rate_caps(void)
{
    uint16_t bpm;
    uint8_t model, requested_range;
    for (model = 0u; model < 7u; ++model) {
        for (requested_range = 0u; requested_range < 3u; ++requested_range) {
            for (bpm = 40u; bpm <= 240u; ++bpm) {
                uint8_t range = mi_generator_marbles_range_limit(
                    requested_range, bpm, model);
                uint8_t max_index = mi_generator_marbles_max_divider_index(
                    range, bpm, model);
                uint8_t cap = mi_generator_marbles_rate_limit(
                    127u, requested_range, bpm, model);
                if (max_index > 8u ||
                    upstream_t_rate_divider_index_from_state(cap, 0u) != max_index ||
                    upstream_t_rate_divider_index_from_state(cap, 8u) != max_index ||
                    upstream_t_max_output_hz(cap, range, bpm, model) > 44100.0f / 32.0f) {
                    printf("Marbles rate cap FAIL: model=%u range=%u BPM=%u effective=%u cap=%u index=%u\n",
                           (unsigned)model, (unsigned)requested_range, (unsigned)bpm,
                           (unsigned)range, (unsigned)cap, (unsigned)max_index);
                    return 0;
                }
            }
        }
    }
    printf("Marbles rate caps: all 7 models x 3 ranges x 201 BPM values fit the original hysteresis quantizer and 32-sample boundary\n");
    return 1;
}

static int test_sample_position_reciprocal(void)
{
    uint32_t samples, block, consumed;
    for (samples = 1u; samples <= 512u; ++samples) {
        uint32_t reciprocal = UINT32_MAX / samples;
        for (block = 1u; block <= 32u; ++block) {
            for (consumed = 0u; consumed <= samples; ++consumed) {
                uint32_t expected = (uint32_t)(
                    ((uint64_t)consumed * block + samples - 1u) / samples);
                if (mi_generator_sample_position(
                        consumed, block, samples, reciprocal) != expected)
                    return 0;
            }
        }
    }
    /* Exercise the maximum external-clock sample span and full block size. */
    for (samples = 32000u; samples <= 33075u; samples += 107u) {
        uint32_t reciprocal = UINT32_MAX / samples;
        for (block = 1u; block <= 128u; ++block) {
            uint32_t probes[5] = {0u, 1u, samples / 3u, samples / 2u, samples};
            uint32_t i;
            for (i = 0u; i < 5u; ++i) {
                consumed = probes[i];
                uint32_t expected = (uint32_t)(
                    ((uint64_t)consumed * block + samples - 1u) / samples);
                if (mi_generator_sample_position(
                        consumed, block, samples, reciprocal) != expected)
                    return 0;
            }
        }
    }
    return 1;
}

int main(void)
{
    uint32_t sum = 0u;
    int ok = 1;
    ok &= check("straight clock", mi_generator_step_length_for_swing(24000u, 0u, 0u) == 3000u);
    ok &= check("active quarter samples recover the internal 120 BPM tempo",
                mi_generator_bpm_from_beat_samples(22050u) == 120u);
    ok &= check("active quarter samples recover an external 240 BPM tempo",
                mi_generator_bpm_from_beat_samples(11025u) == 240u);
    ok &= check("external 240 BPM overrides a stored 120 BPM for Marbles rate limiting",
                mi_generator_marbles_rate_limit(127u, 2u,
                    mi_generator_bpm_from_beat_samples(11025u), 0u) == 100u &&
                mi_generator_marbles_rate_limit(127u, 2u, 120u, 0u) == 127u);
    ok &= check("active tempo conversion rounds and clamps to the supported 40..240 BPM range",
                mi_generator_bpm_from_beat_samples(29400u) == 90u &&
                mi_generator_bpm_from_beat_samples(100000u) == 40u &&
                mi_generator_bpm_from_beat_samples(1u) == 240u &&
                mi_generator_bpm_from_beat_samples(0u) == 120u);
    ok &= check("first swing pair is long",
                mi_generator_step_length_for_swing(24000u, 100u, 0u) == 4200u &&
                mi_generator_step_length_for_swing(24000u, 100u, 1u) == 4200u);
    ok &= check("second swing pair is short",
                mi_generator_step_length_for_swing(24000u, 100u, 2u) == 1800u &&
                mi_generator_step_length_for_swing(24000u, 100u, 3u) == 1800u);
    ok &= check("half swing matches Felucca ratio",
                mi_generator_step_length_for_swing(24000u, 50u, 0u) == 3600u &&
                mi_generator_step_length_for_swing(24000u, 50u, 2u) == 2400u);
    ok &= check("swing clamps to native 100 maximum",
                mi_generator_step_length_for_swing(24000u, 255u, 0u) == 4200u);
    ok &= check("Marbles normal models keep 4x rate through 215 BPM",
                mi_generator_marbles_rate_limit(127u, 2u, 215u, 0u) == 127u);
    ok &= check("Marbles normal models cap 4x rate at 216 BPM",
                mi_generator_marbles_rate_limit(127u, 2u, 216u, 0u) == 100u);
    ok &= check("Marbles normal high-tempo cap selects original 3:1 divider",
                upstream_t_rate_divider_index(
                    mi_generator_marbles_rate_limit(127u, 2u, 240u, 0u)) == 7u);
    ok &= check("Marbles CLUSTERS preserves 4x range through 215 BPM with lowest 0.25x divider",
                mi_generator_marbles_range_limit(2u, 215u, 1u) == 2u &&
                mi_generator_marbles_rate_limit(127u, 2u, 215u, 1u) == 25u &&
                upstream_t_rate_divider_index(25u) == 0u);
    ok &= check("Marbles CLUSTERS drops only to 1x range at 216 BPM",
                mi_generator_marbles_range_limit(2u, 216u, 1u) == 1u &&
                mi_generator_marbles_rate_limit(127u, 2u, 216u, 1u) == 57u &&
                upstream_t_rate_divider_index(57u) == 3u);
    ok &= check("Marbles DIVIDER preserves 4x range and selects 0.5x divider through 215 BPM",
                mi_generator_marbles_range_limit(2u, 215u, 4u) == 2u &&
                mi_generator_marbles_rate_limit(127u, 2u, 215u, 4u) == 46u &&
                upstream_t_rate_divider_index(46u) == 2u);
    ok &= check("Marbles DIVIDER preserves 4x range and selects 1/3 divider from 216 BPM",
                mi_generator_marbles_range_limit(2u, 216u, 4u) == 2u &&
                mi_generator_marbles_rate_limit(127u, 2u, 216u, 4u) == 36u &&
                upstream_t_rate_divider_index(36u) == 1u);
    ok &= check("Marbles DIVIDER 0.25x range keeps full rate",
                mi_generator_marbles_rate_limit(127u, 0u, 240u, 4u) == 127u);
    ok &= check("Marbles MARKOV model keeps full 4x range rate at 240 BPM",
                mi_generator_marbles_rate_limit(127u, 2u, 240u, 6u) == 100u &&
                upstream_t_max_output_hz(100u, 2u, 240u, 6u) <= 44100.0f / 32.0f);
    ok &= check("Marbles unrestricted 4x maximum selects original 4:1 divider",
                upstream_t_rate_divider_index(127u) == 8u);
    ok &= check("Marbles rate below the model cap is unchanged",
                mi_generator_marbles_rate_limit(100u, 2u, 240u, 0u) == 100u);
    ok &= check("Marbles normal model cap fits 32-sample FM-1 boundary",
                upstream_t_max_output_hz(100u, 2u, 240u, 0u) <= 44100.0f / 32.0f);
    ok &= check("Marbles CLUSTERS 1x-range cap fits 32-sample FM-1 boundary",
                upstream_t_max_output_hz(57u, 1u, 240u, 1u) <= 44100.0f / 32.0f);
    ok &= check("Marbles CLUSTERS 4x-range minimum divider fits through 215 BPM",
                upstream_t_max_output_hz(25u, 2u, 215u, 1u) <= 44100.0f / 32.0f);
    ok &= check("Marbles DIVIDER 4x-range cap fits at 240 BPM",
                upstream_t_max_output_hz(36u, 2u, 240u, 4u) <= 44100.0f / 32.0f);
    ok &= check("Marbles DIVIDER 4x-range 0.5x divider fits through 215 BPM",
                upstream_t_max_output_hz(46u, 2u, 215u, 4u) <= 44100.0f / 32.0f);
    ok &= test_all_marbles_rate_caps();
    for (uint8_t step = 0u; step < 32u; ++step)
        sum += mi_generator_step_length_for_swing(24000u, 100u, step);
    ok &= check("32-step pattern has no accumulated swing drift", sum == 96000u);
    {
        const uint8_t short_pulse[8] = {0u, 0u, 1u, 1u, 0u, 0u, 0u, 0u};
        const uint8_t held_gate[8] = {1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u};
        const uint8_t falling[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
        const uint8_t interleaved[8] = {0u, 0u, 1u, 0u, 1u, 1u, 0u, 0u};
        mi_generator_gate_edges_t e;
        e = mi_generator_gate_scan(short_pulse, 8u, 1u, 0u);
        ok &= check("short Marbles pulse preserves rise and fall inside one block",
                    e.rose && e.fell && !e.high && e.last_rise == 2u);
        e = mi_generator_gate_scan(held_gate, 8u, 1u, 0u);
        ok &= check("Marbles high gate preserves its rising edge across blocks",
                    e.rose && !e.fell && e.high && e.last_rise == 0u);
        e = mi_generator_gate_scan(falling, 8u, 1u, 1u);
        ok &= check("Marbles gate falling edge is not lost at block start",
                    !e.rose && e.fell && !e.high);
        e = mi_generator_gate_scan(&interleaved[0], 4u, 2u, 0u);
        ok &= check("interleaved Marbles T1 scan uses its own gate lane",
                    e.rose && e.fell && !e.high && e.last_rise == 1u);
        e = mi_generator_gate_scan(&interleaved[1], 4u, 2u, 0u);
        ok &= check("interleaved Marbles T2 scan uses its own gate lane",
                    e.rose && e.fell && !e.high && e.last_rise == 2u);
    }
    ok &= check("reciprocal sample mapping is bit-exact with integer ceiling division",
                test_sample_position_reciprocal());
    return ok ? 0 : 1;
}
