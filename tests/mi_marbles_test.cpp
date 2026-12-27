/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host integration test for the original Mutable Instruments Marbles algorithms. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "mi_marbles.h"

static const uint32_t kBlock = 128u;
static const uint32_t kBlocks = 128u;
static const uint32_t kSamples = kBlock * kBlocks;

static uint8_t clock_flags[kSamples];
static uint8_t gates_a[kSamples * 2u], gates_b[kSamples * 2u];
static float cv_a[kSamples * 4u], cv_b[kSamples * 4u];

static int run(uint32_t seed, uint32_t sample_rate, uint8_t *gates, float *cv)
{
    uint32_t block, i;
    uint32_t pulse_samples = (sample_rate + 24u) / 48u; /* 120 BPM, 24 PPQN */
    memset(clock_flags, 0, sizeof clock_flags);
    for (i = 0; i < kSamples; i += pulse_samples) {
        clock_flags[i] = 3u;                 /* RISING | HIGH */
        if (i + 1u < kSamples)
            clock_flags[i + 1u] = 4u;        /* FALLING */
    }

    mi_marbles_init(seed, sample_rate);
    for (block = 0; block < kBlocks; ++block) {
        mi_marbles_process(&clock_flags[block * kBlock], kBlock,
                           (uint8_t)(block == 0u),
                           0.5f, 0.5f, 0.0f,
                           0u, 1u, 0.0f, 16u, 0.0f, 0.0f,
                           0.5f, 0.5f, 0.5f,
                           0u, 2u, 0.0f, 16u, 0u,
                           0.5f, 0.5f, 0.0f, 0u, 2u, 0.0f, 16u, 0u,
                           &gates[block * kBlock * 2u],
                           &cv[block * kBlock * 4u]);
    }
    for (i = 0; i < kSamples * 2u; ++i)
        if (gates[i] > 1u)
            return 1;
    return 0;
}

static int test_sample_rate(uint32_t sample_rate)
{
    uint32_t i, gate_count = 0u;
    float lo = 1000.0f, hi = -1000.0f;
    uint8_t deterministic = 1u, finite_range = 1u;

    memset(gates_a, 0, sizeof gates_a);
    memset(gates_b, 0, sizeof gates_b);
    memset(cv_a, 0, sizeof cv_a);
    memset(cv_b, 0, sizeof cv_b);
    if (run(0x13579BDFu, sample_rate, gates_a, cv_a) ||
        run(0x13579BDFu, sample_rate, gates_b, cv_b)) {
        printf("Marbles: invalid gate representation at %u Hz\n", (unsigned)sample_rate);
        return 0;
    }

    for (i = 0; i < kSamples * 2u; ++i) {
        gate_count += gates_a[i] != 0u;
        deterministic &= (uint8_t)(gates_a[i] == gates_b[i]);
    }
    for (i = 0; i < kSamples * 4u; ++i) {
        float v = cv_a[i];
        deterministic &= (uint8_t)(cv_a[i] == cv_b[i]);
        finite_range &= (uint8_t)(v == v && v >= -5.001f && v <= 5.001f);
        if (v < lo) lo = v;
        if (v > hi) hi = v;
    }

    printf("Marbles %u Hz: deterministic=%s gates=%u CV=%.3f..%.3f V %s\n",
           (unsigned)sample_rate, deterministic ? "ok" : "FAIL",
           (unsigned)gate_count, lo, hi, finite_range ? "ok" : "FAIL");
    return deterministic && gate_count && finite_range && hi > lo;
}

int main(void)
{
    if (!test_sample_rate(32000u) || !test_sample_rate(44100u))
        return 1;
    return 0;
}
