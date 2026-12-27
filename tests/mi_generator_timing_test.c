/* SPDX-License-Identifier: GPL-3.0-only
 * Host regression tests for the Felucca/Grids clock adapter. */
#include <stdint.h>
#include <stdio.h>
#include "mi_generator_timing.h"

static int check(const char *name, int ok)
{
    printf("Grids timing: %s %s\n", name, ok ? "ok" : "FAIL");
    return ok;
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
    for (uint8_t step = 0u; step < 32u; ++step)
        sum += mi_generator_step_length_for_swing(24000u, 100u, step);
    ok &= check("32-step pattern has no accumulated swing drift", sum == 96000u);
    {
        const uint8_t short_pulse[8] = {0u, 0u, 1u, 1u, 0u, 0u, 0u, 0u};
        const uint8_t held_gate[8] = {1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u};
        const uint8_t two_pulses[8] = {0u, 1u, 0u, 0u, 1u, 1u, 0u, 0u};
        const uint8_t falling[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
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
        e = mi_generator_gate_scan(two_pulses, 8u, 1u, 0u);
        ok &= check("multiple rises retain the newest CV sample position",
                    e.rose && e.fell && !e.high && e.last_rise == 4u);
    }
    return ok ? 0 : 1;
}
