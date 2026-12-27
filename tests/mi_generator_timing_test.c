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
static uint8_t upstream_t_rate_divider_index(uint8_t rate)
{
    float semitones = ((float)rate / 127.0f) * 120.0f - 60.0f;
    float quantizer_input = 1.05f * semitones / 96.0f + 0.5f;
    int q = (int)(quantizer_input * 9.0f - 0.05f);
    if (q < 0) q = 0;
    if (q > 8) q = 8;
    return (uint8_t)q;
}

int main(void)
{
    uint32_t sum = 0u;
    int ok = 1;
    ok &= check("straight clock", mi_generator_step_length_for_swing(24000u, 0u, 0u) == 3000u);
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
    ok &= check("Marbles 4x rate remains original through 215 BPM",
                mi_generator_marbles_rate_limit(127u, 2u, 215u) == 127u);
    ok &= check("Marbles 4x rate is bounded at the 216 BPM event-resolution threshold",
                mi_generator_marbles_rate_limit(127u, 2u, 216u) == 100u);
    ok &= check("Marbles 4x rate stays bounded at the FM-1 240 BPM ceiling",
                mi_generator_marbles_rate_limit(127u, 2u, 240u) == 100u);
    ok &= check("Marbles high-tempo 4x cap selects original 3:1 divider",
                upstream_t_rate_divider_index(
                    mi_generator_marbles_rate_limit(127u, 2u, 240u)) == 7u);
    ok &= check("Marbles unrestricted 4x maximum selects original 4:1 divider",
                upstream_t_rate_divider_index(127u) == 8u);
    ok &= check("Marbles 1x range keeps the full rate at 240 BPM",
                mi_generator_marbles_rate_limit(127u, 1u, 240u) == 127u);
    ok &= check("Marbles 0.25x range keeps the full rate at 240 BPM",
                mi_generator_marbles_rate_limit(127u, 0u, 240u) == 127u);
    ok &= check("Marbles rate below the cap is unchanged",
                mi_generator_marbles_rate_limit(100u, 2u, 240u) == 100u);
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
    return ok ? 0 : 1;
}
