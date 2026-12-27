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

static int run(uint32_t seed, uint8_t *gates, float *cv)
{
    uint32_t block, i;
    mi_marbles_init(seed, 44100u);
    for (block = 0; block < kBlocks; ++block) {
        mi_marbles_process(&clock_flags[block * kBlock], kBlock,
                           (uint8_t)(block == 0u),
                           0.5f, 0.5f, 0.0f,
                           0.5f, 0.5f, 0.5f,
                           &gates[block * kBlock * 2u],
                           &cv[block * kBlock * 4u]);
    }
    for (i = 0; i < kSamples * 2u; ++i)
        if (gates[i] > 1u)
            return 1;
    return 0;
}

int main(void)
{
    uint32_t i, gate_count = 0u;
    float lo = 1000.0f, hi = -1000.0f;
    uint8_t deterministic = 1u, finite_range = 1u;

    memset(clock_flags, 0, sizeof clock_flags);
    /* 24-PPQN clock at about 120 BPM, including explicit rising/falling flags. */
    for (i = 0; i < kSamples; i += 919u) {
        clock_flags[i] = 3u;                 /* RISING | HIGH */
        if (i + 1u < kSamples)
            clock_flags[i + 1u] = 4u;        /* FALLING */
    }

    if (run(0x13579BDFu, gates_a, cv_a)) {
        puts("Marbles: invalid gate representation");
        return 1;
    }
    if (run(0x13579BDFu, gates_b, cv_b)) {
        puts("Marbles: invalid gate representation on repeat");
        return 1;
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

    printf("Marbles: deterministic replay: %s\n", deterministic ? "ok" : "FAIL");
    printf("Marbles: gate events: %u\n", (unsigned)gate_count);
    printf("Marbles: X/Y CV range: %.3f .. %.3f V (%s)\n",
           lo, hi, finite_range ? "ok" : "FAIL");
    if (!deterministic || !gate_count || !finite_range || !(hi > lo))
        return 1;
    return 0;
}
