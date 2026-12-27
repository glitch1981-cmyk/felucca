/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2011 Emilie Gillet; C adaptation tests for Felucca.
 * Grids algorithm/resources: Mutable Instruments eurorack, GPL-3.0-or-later. */
#include <stdint.h>
#include <stdio.h>
#include "../firmware/src/mi_grids.h"

static int failures;

static void check(const char *name, int ok)
{
    printf("mi_grids: %-54s %s\n", name, ok ? "ok" : "FAIL");
    failures += !ok;
}

int main(void)
{
    mi_grids_t a, b;
    const uint8_t silent[MI_GRIDS_PARTS] = {0u, 0u, 0u};
    const uint8_t full[MI_GRIDS_PARTS] = {255u, 255u, 255u};
    const uint8_t middle_only[MI_GRIDS_PARTS] = {0u, 255u, 0u};
    uint32_t i;
    uint8_t any_hit = 0u;

    mi_grids_init(&a, 0x1234u);
    mi_grids_init(&b, 0x1234u);
    mi_grids_set_drum_settings(&a, 128u, 128u, 0u, silent);
    mi_grids_set_drum_settings(&b, 128u, 128u, 0u, silent);
    {
        uint8_t deterministic = 1u, silent_ok = 1u;
        for (i = 0; i < 96u; ++i) {
            mi_grids_tick_clock(&a, 1u);
            mi_grids_tick_clock(&b, 1u);
            deterministic &= (uint8_t)(mi_grids_state(&a) == mi_grids_state(&b));
            silent_ok &= (uint8_t)((mi_grids_state(&a) & 0x07u) == 0u);
        }
        check("same seed and controls are deterministic", deterministic);
        check("zero density suppresses all drum gates", silent_ok);
    }
    check("32-step phase wraps after 96 clock pulses", mi_grids_step(&a) == 0u);

    mi_grids_reset(&a);
    for (i = 0; i < 7u; ++i)
        mi_grids_tick_clock(&a, 1u);
    check("phase advances before transport reset", mi_grids_step(&a) != 0u);
    mi_grids_reset(&a);
    check("transport reset returns Grids to step zero", mi_grids_step(&a) == 0u);

    mi_grids_set_drum_settings(&a, 128u, 128u, 0u, silent);
    for (i = 0; i < 15u; ++i)
        mi_grids_tick_clock(&a, 1u);
    /* Change controls mid-pattern: the host refreshes these every event block. */
    mi_grids_set_drum_settings(&a, 128u, 128u, 0u, full);
    any_hit = 0u;
    for (i = 0; i < 96u; ++i) {
        mi_grids_tick_clock(&a, 1u);
        any_hit |= (uint8_t)(mi_grids_state(&a) & 0x07u);
    }
    check("live density edit takes effect without a transport reset", any_hit != 0u);

    mi_grids_reset(&a);
    mi_grids_set_drum_settings(&a, 128u, 128u, 0u, middle_only);
    any_hit = 0u;
    {
        uint8_t isolated = 1u;
        for (i = 0; i < 96u; ++i) {
            uint8_t state;
            mi_grids_tick_clock(&a, 1u);
            state = mi_grids_state(&a);
            any_hit |= (uint8_t)(state & 0x02u);
            isolated &= (uint8_t)((state & 0x05u) == 0u);
        }
        check("per-part density isolates BD and HH", isolated);
    }
    check("middle density lane remains independently active", any_hit != 0u);

    mi_grids_reset(&a);
    mi_grids_set_drum_settings(&a, 128u, 128u, 255u, full);
    mi_grids_set_options(&a, MI_GRIDS_DRUMS, 0u, 0u, 1u);
    mi_grids_tick_clock(&a, 1u);
    check("swing mode suppresses original per-step perturbation",
          a.part_perturbation[0] == 0u && a.part_perturbation[1] == 0u &&
          a.part_perturbation[2] == 0u);

    mi_grids_reset(&a);
    mi_grids_set_drum_settings(&a, 128u, 128u, 0u, full);
    mi_grids_set_options(&a, MI_GRIDS_DRUMS, 0u, 0u, 0u);
    any_hit = 0u;
    for (i = 0; i < 96u && !any_hit; ++i) {
        mi_grids_tick_clock(&a, 1u);
        any_hit = (uint8_t)(mi_grids_state(&a) & 0x07u);
    }
    check("trigger mode produces a gate before its pulse timeout", any_hit != 0u);
    for (i = 0; i < 43u; ++i)
        mi_grids_increment_pulse_counter(&a);
    check("trigger mode holds the state for 43 FM-1 samples",
          (mi_grids_state(&a) & 0x07u) != 0u);
    mi_grids_increment_pulse_counter(&a);
    check("trigger mode clears after approximately 1 ms at 44.1 kHz",
          (mi_grids_state(&a) & 0x07u) == 0u);

    return failures ? 1 : 0;
}
