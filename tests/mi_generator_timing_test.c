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
    return ok ? 0 : 1;
}
