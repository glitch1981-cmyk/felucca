/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2011 Emilie Gillet; C adaptation tests for Felucca.
 * Grids algorithm/resources: Mutable Instruments eurorack, GPL-3.0-or-later. */
#include <stdint.h>
#include <stdio.h>
#include "../firmware/src/mi_grids.h"

static int failures;
static void check(const char *name, int ok);

static void check(const char *name, int ok);
/* The 25 learned rhythm maps are copied from the pinned upstream resources.cc.
 * Hash every byte so a partial/truncated table cannot hide behind one pattern. */
extern const uint8_t node_0[], node_1[], node_2[], node_3[], node_4[];
extern const uint8_t node_5[], node_6[], node_7[], node_8[], node_9[];
extern const uint8_t node_10[], node_11[], node_12[], node_13[], node_14[];
extern const uint8_t node_15[], node_16[], node_17[], node_18[], node_19[];
extern const uint8_t node_20[], node_21[], node_22[], node_23[], node_24[];
extern const uint32_t mi_grids_euclidean_lut[1024];

static uint32_t hash_bytes(const uint8_t *data, uint32_t n)
{
    uint32_t h = 2166136261u, i;
    for (i = 0; i < n; ++i)
        h = (h ^ data[i]) * 16777619u;
    return h;
}

static void test_upstream_resources(void)
{
    static const uint32_t expected[25] = {
        0x4e2772e1u, 0x8bc6080au, 0x49312dacu, 0x3a2afa03u, 0x2a0ccd0bu,
        0x9eb0923eu, 0xefd64ab8u, 0x9408208bu, 0xd4e0dad3u, 0x34577bfcu,
        0xbe6f3b5fu, 0xfa63e16cu, 0x5815b2a6u, 0xe1b42f11u, 0xed94aba9u,
        0x809fbc26u, 0x00c87386u, 0xa4457666u, 0x98957db6u, 0x227bad8fu,
        0x26153fa5u, 0xface8671u, 0xcd0ac409u, 0xf5edef06u, 0x42c16b4eu
    };
    static const uint8_t *const nodes[25] = {
        node_0, node_1, node_2, node_3, node_4, node_5, node_6, node_7, node_8,
        node_9, node_10, node_11, node_12, node_13, node_14, node_15, node_16,
        node_17, node_18, node_19, node_20, node_21, node_22, node_23, node_24
    };
    uint32_t i;
    int ok = 1;
    for (i = 0; i < 25u; ++i) {
        uint32_t got = hash_bytes(nodes[i], 96u);
        if (got != expected[i]) {
            printf("  node_%u hash: %08x != %08x\\n", (unsigned)i, got, expected[i]);
            ok = 0;
        }
    }
    check("all 25 x 96-byte rhythm maps match pinned upstream resources", ok);
}

/* Golden hashes generated from upstream PatternGenerator::ReadDrumMap and
 * EvaluateDrums at a 9 x 9 X/Y grid. Randomness is zero here so these vectors
 * isolate all map interpolation and the three independent density thresholds. */
static void test_upstream_map_interpolation(void)
{
    static const uint8_t coords[9] = {0u, 32u, 64u, 96u, 128u, 160u, 192u, 224u, 255u};
    static const uint8_t density[MI_GRIDS_PARTS] = {64u, 128u, 192u};
    static const uint32_t expected[81] = {
        0xb0d49bdbu, 0x2dcb9c35u, 0xd6a772f5u, 0xd663c311u, 0xd7ad0df5u, 0x1db86921u, 0xb1f06a21u, 0x60a36317u, 0x36bef748u,
        0xc89f7005u, 0x28ed9981u, 0xe5c8c3bcu, 0xed804b55u, 0x8bba17c3u, 0x08530805u, 0xd9bbd371u, 0x45f2fb14u, 0x3c79ec9cu,
        0xcafa1c27u, 0xffbf2ed5u, 0x248e0f7au, 0xa60b7b47u, 0xe0d0aca3u, 0xb0348c73u, 0x9b471201u, 0x90c2aceeu, 0xe308d9cbu,
        0x459ed9ceu, 0x10f1f1eau, 0x754d6383u, 0xe1d3f8e7u, 0x6f117635u, 0x601f3327u, 0xb1685677u, 0x5a904395u, 0x3996b6fcu,
        0xdfa426a1u, 0x0abe31ceu, 0x3925bc74u, 0x33f09185u, 0xdf68a067u, 0x1a47e8f7u, 0x5d51920eu, 0x6d034b05u, 0x73f07d53u,
        0x877912c5u, 0xce860758u, 0x41ba6e8cu, 0x67647188u, 0x9507c993u, 0x809373d3u, 0xb35af785u, 0xc8d07f37u, 0xbb7113a3u,
        0x3b371befu, 0x33eafe61u, 0xed50982fu, 0xb4f3f94du, 0x94a1f060u, 0x5058f177u, 0xafbd65bau, 0xe7d5c3beu, 0x227e0b77u,
        0xead5ef83u, 0x27f98bb7u, 0xe37627e3u, 0x83b420c8u, 0xd0312523u, 0x1822eeacu, 0xd594688cu, 0xa48d1c1au, 0x2978035cu,
        0x9895d6dcu, 0x5f4c96f8u, 0xc6ff6f75u, 0x48f0b131u, 0x907f74e6u, 0x47ca7d07u, 0xb4dd73f0u, 0x5cdb375bu, 0x33287e0bu
    };
    uint32_t yi, xi;
    int ok = 1;
    for (yi = 0; yi < 9u; ++yi) {
        for (xi = 0; xi < 9u; ++xi) {
            mi_grids_t g;
            uint32_t step, h = 2166136261u;
            mi_grids_init(&g, 0x68BEu);
            mi_grids_set_drum_settings(&g, coords[xi], coords[yi], 0u, density);
            mi_grids_set_options(&g, 0u, 0u, 0u);
            for (step = 0; step < MI_GRIDS_STEPS; ++step) {
                mi_grids_tick_clock(&g, 1u);
                h = (h ^ (mi_grids_state(&g) & 0x3Fu)) * 16777619u;
                mi_grids_tick_clock(&g, 1u);
                mi_grids_tick_clock(&g, 1u);
            }
            if (h != expected[yi * 9u + xi]) {
                printf("  map X=%u Y=%u hash: %08x != %08x\\n",
                       coords[xi], coords[yi], h, expected[yi * 9u + xi]);
                ok = 0;
            }
        }
    }
    check("81 upstream X/Y interpolation points preserve 32-step gates and accents", ok);
}


static void check(const char *name, int ok)
{
    printf("mi_grids: %-54s %s\n", name, ok ? "ok" : "FAIL");
    failures += !ok;
}

static void test_upstream_golden(void)
{
    static const uint8_t expected_hits[MI_GRIDS_STEPS] = {
        5u,0u,4u,0u,6u,4u,4u,4u,4u,0u,0u,0u,2u,0u,0u,0u,
        5u,0u,4u,0u,6u,4u,4u,4u,4u,0u,4u,0u,6u,0u,4u,0u
    };
    static const uint8_t expected_accents[MI_GRIDS_STEPS] = {
        5u,0u,0u,0u,2u,0u,0u,0u,0u,0u,0u,0u,2u,0u,0u,0u,
        5u,0u,0u,0u,6u,0u,0u,0u,4u,0u,0u,0u,6u,0u,0u,0u
    };
    const uint8_t density[MI_GRIDS_PARTS] = {18u, 82u, 192u};
    mi_grids_t g;
    uint32_t step;
    uint8_t hits_ok = 1u, accents_ok = 1u;

    /* Upstream PatternGenerator::EvaluateDrums + AVRlib Random, pinned to
     * pichenettes/eurorack f4cfa7697095a28d292bff758beb51deb49b5a86. */
    mi_grids_init(&g, 0x68BEu);
    mi_grids_set_drum_settings(&g, 195u, 53u, 229u, density);
    mi_grids_set_options(&g, 0u, 0u, 0u);
    for (step = 0; step < MI_GRIDS_STEPS; ++step) {
        uint8_t state;
        mi_grids_tick_clock(&g, 1u);
        state = mi_grids_state(&g);
        hits_ok &= (uint8_t)((state & 0x07u) == expected_hits[step]);
        accents_ok &= (uint8_t)(((state >> 3) & 0x07u) == expected_accents[step]);
        mi_grids_tick_clock(&g, 1u);
        mi_grids_tick_clock(&g, 1u);
    }
    check("32-step drum gates match pinned upstream reference", hits_ok);
    check("32-step accent bits match pinned upstream reference", accents_ok);
}

static void test_upstream_euclidean_resources(void)
{
    uint32_t i, hash = 2166136261u;
    for (i = 0u; i < 1024u; ++i)
        hash = (hash ^ mi_grids_euclidean_lut[i]) * 16777619u;
    check("1024-entry Euclidean LUT matches pinned upstream resource", hash == 0xda5fe614u);
}

static void test_euclidean_mode(void)
{
    static const uint8_t density[MI_GRIDS_PARTS] = {64u, 32u, 48u};
    static const uint8_t lengths[MI_GRIDS_PARTS] = {120u, 56u, 88u}; /* 16, 8, 12 steps */
    static const uint8_t expected_hits[MI_GRIDS_STEPS] = {
        7u,0u,0u,0u,0u,0u,0u,0u,1u,0u,0u,0u,4u,0u,0u,0u,
        3u,0u,0u,0u,0u,0u,0u,0u,5u,0u,0u,0u,0u,0u,0u,0u
    };
    static const uint8_t expected_reset[MI_GRIDS_STEPS] = {
        7u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,0u,
        2u,0u,0u,0u,0u,0u,0u,0u,4u,0u,0u,0u,0u,0u,0u,0u
    };
    mi_grids_t g;
    uint32_t step;
    uint8_t hits_ok = 1u, reset_ok = 1u;

    mi_grids_init(&g, 0x68BEu);
    mi_grids_set_drum_settings(&g, 128u, 128u, 0u, density);
    mi_grids_set_euclidean_lengths(&g, lengths);
    mi_grids_set_output_mode(&g, MI_GRIDS_OUTPUT_EUCLIDEAN);
    mi_grids_set_options(&g, 0u, 0u, 0u);
    for (step = 0u; step < MI_GRIDS_STEPS; ++step) {
        uint8_t state;
        mi_grids_tick_clock(&g, 1u);
        state = mi_grids_state(&g);
        hits_ok &= (uint8_t)((state & 0x07u) == expected_hits[step]);
        reset_ok &= (uint8_t)(((state >> 3) & 0x07u) == expected_reset[step]);
        mi_grids_tick_clock(&g, 1u);
        mi_grids_tick_clock(&g, 1u);
    }
    check("Euclidean 32-step gates match pinned upstream patterns", hits_ok);
    check("Euclidean reset outputs follow each lane's original length", reset_ok);
    mi_grids_set_options(&g, 0u, 0u, 1u);
    check("original Euclidean mode does not add Grids' drum swing", mi_grids_swing_amount(&g) == 0);
    mi_grids_reset(&g);
    check("transport reset clears all three Euclidean phases",
          g.euclidean_step[0] == 0u && g.euclidean_step[1] == 0u && g.euclidean_step[2] == 0u);
}

static void test_bulk_pulse_counter(void)
{
    uint32_t gate, state, counter, samples;
    int equivalent = 1;
    for (gate = 0; gate < 2u; ++gate) {
        for (state = 0; state < 3u; ++state) {
            for (counter = 0; counter < 256u; ++counter) {
                for (samples = 0; samples <= 64u; ++samples) {
                    mi_grids_t repeated, bulk;
                    uint32_t i;
                    mi_grids_init(&repeated, 1u);
                    mi_grids_init(&bulk, 1u);
                    repeated.settings.gate_mode = (uint8_t)gate;
                    bulk.settings.gate_mode = (uint8_t)gate;
                    repeated.state = bulk.state = state == 0u ? 0u : state == 1u ? 1u : 0x7Fu;
                    repeated.pulse_duration_counter = bulk.pulse_duration_counter = (uint8_t)counter;
                    for (i = 0; i < samples; ++i)
                        mi_grids_increment_pulse_counter(&repeated);
                    mi_grids_advance_pulse_counter(&bulk, samples);
                    if (repeated.pulse_duration_counter != bulk.pulse_duration_counter ||
                        repeated.state != bulk.state)
                        equivalent = 0;
                }
            }
        }
    }
    check("bulk pulse aging exactly matches per-sample updates, including wrap and gate mode", equivalent);
}

int main(void)
{
    mi_grids_t a, b;
    const uint8_t silent[MI_GRIDS_PARTS] = {0u, 0u, 0u};
    const uint8_t full[MI_GRIDS_PARTS] = {255u, 255u, 255u};
    const uint8_t middle_only[MI_GRIDS_PARTS] = {0u, 255u, 0u};
    uint32_t i;
    uint8_t any_hit = 0u;

    test_upstream_golden();
    test_upstream_resources();
    test_upstream_euclidean_resources();
    test_euclidean_mode();
    test_upstream_map_interpolation();
    test_bulk_pulse_counter();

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
    mi_grids_set_options(&a, 0u, 0u, 1u);
    mi_grids_tick_clock(&a, 1u);
    check("swing mode suppresses original per-step perturbation",
          a.part_perturbation[0] == 0u && a.part_perturbation[1] == 0u &&
          a.part_perturbation[2] == 0u);

    mi_grids_reset(&a);
    mi_grids_set_drum_settings(&a, 128u, 128u, 0u, full);
    mi_grids_set_options(&a, 0u, 0u, 0u);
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
