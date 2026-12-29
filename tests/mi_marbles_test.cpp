/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host integration test for the original Mutable Instruments Marbles algorithms. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "mi_marbles.h"
#include "mi_generator_timing.h"
#include "marbles/random/random_stream.h"
#include "marbles/resources.h"

static const uint32_t kBlock = 128u;
static const uint32_t kBlocks = 1024u;
static const uint32_t kSamples = kBlock * kBlocks;

static uint8_t clock_flags[kSamples];
static uint8_t gates_a[kSamples * 2u], gates_b[kSamples * 2u];
static float cv_a[kSamples * 4u], cv_b[kSamples * 4u];
static uint8_t selected_scale;

static int run(uint32_t seed, uint32_t sample_rate, uint8_t variant, uint8_t *gates, float *cv, float x_steps = 0.5f)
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
                           (uint8_t)((variant >> 4) & 7u), 1u, 0u, 16u, 0.5f, 0.5f, 0.0f,
                           0.5f, 0.5f, x_steps,
                           (variant & 1u) ? 1u : 0u, (variant & 1u) ? 0u : 2u, (variant & 1u) ? 1u : 0u,
                           selected_scale,
                           (variant & 2u) ? 0.25f : 0.5f, (variant & 2u) ? 0.75f : 0.5f, (variant & 2u) ? 0.8f : 0.0f,
                           (variant & 4u) ? 11u : ((variant & 2u) ? 11u : 6u), (variant & 2u) ? 0u : 2u,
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
    if (run(0x13579BDFu, sample_rate, 0u, gates_a, cv_a) ||
        run(0x13579BDFu, sample_rate, 0u, gates_b, cv_b)) {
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

static int test_xy_variants(uint32_t sample_rate)
{
    uint32_t i;
    float x_lo = 1000.0f, x_hi = -1000.0f, y_lo = 1000.0f, y_hi = -1000.0f;
    memset(gates_a, 0, sizeof gates_a);
    memset(gates_b, 0, sizeof gates_b);
    memset(cv_a, 0, sizeof cv_a);
    memset(cv_b, 0, sizeof cv_b);
    if (run(0x2468ACE1u, sample_rate, 1u, gates_a, cv_a) ||
        run(0x2468ACE1u, sample_rate, 1u, gates_b, cv_b))
        return 0;
    for (i = 0; i < kSamples; ++i) {
        float x1 = cv_a[i * 4u], x2 = cv_a[i * 4u + 1u], x3 = cv_a[i * 4u + 2u];
        float y = cv_a[i * 4u + 3u];
        if (cv_a[i * 4u] != cv_b[i * 4u] ||
            cv_a[i * 4u + 1u] != cv_b[i * 4u + 1u] ||
            cv_a[i * 4u + 2u] != cv_b[i * 4u + 2u] ||
            y != cv_b[i * 4u + 3u])
            return 0;
        if (x1 < x_lo) x_lo = x1; if (x1 > x_hi) x_hi = x1;
        if (x2 < x_lo) x_lo = x2; if (x2 > x_hi) x_hi = x2;
        if (x3 < x_lo) x_lo = x3; if (x3 > x_hi) x_hi = x3;
        if (y < y_lo) y_lo = y; if (y > y_hi) y_hi = y;
    }
    printf("Marbles X/Y %u Hz: deterministic=yes X=%.3f..%.3f V Y=%.3f..%.3f V\n",
           (unsigned)sample_rate, x_lo, x_hi, y_lo, y_hi);
    return x_lo >= -0.001f && x_hi <= 2.001f && y_lo >= -5.001f && y_hi <= 5.001f &&
           x_hi > x_lo && y_hi > y_lo;
}

static int test_xy_group_ranges(uint32_t sample_rate)
{
    uint32_t i, j;
    float xa_lo = 1000.0f, xa_hi = -1000.0f;
    float xb_lo = 1000.0f, xb_hi = -1000.0f;
    float ya_lo = 1000.0f, ya_hi = -1000.0f;
    float yb_lo = 1000.0f, yb_hi = -1000.0f;
    int ok = 1;

    /* Bit 0 changes X only to +2 V; bit 1 changes Y only to +2 V. */
    memset(gates_a, 0, sizeof gates_a);
    memset(gates_b, 0, sizeof gates_b);
    memset(cv_a, 0, sizeof cv_a);
    memset(cv_b, 0, sizeof cv_b);
    if (run(0x10293847u, sample_rate, 1u, gates_a, cv_a) ||
        run(0x10293847u, sample_rate, 2u, gates_b, cv_b))
        return 0;

    for (i = 0; i < kSamples; ++i) {
        for (j = 0; j < 3u; ++j) {
            const float xa = cv_a[i * 4u + j];
            const float xb = cv_b[i * 4u + j];
            if (xa < xa_lo) xa_lo = xa;
            if (xa > xa_hi) xa_hi = xa;
            if (xb < xb_lo) xb_lo = xb;
            if (xb > xb_hi) xb_hi = xb;
        }
        if (cv_a[i * 4u + 3u] < ya_lo) ya_lo = cv_a[i * 4u + 3u];
        if (cv_a[i * 4u + 3u] > ya_hi) ya_hi = cv_a[i * 4u + 3u];
        if (cv_b[i * 4u + 3u] < yb_lo) yb_lo = cv_b[i * 4u + 3u];
        if (cv_b[i * 4u + 3u] > yb_hi) yb_hi = cv_b[i * 4u + 3u];
    }

    ok &= xa_lo >= -0.001f && xa_hi <= 2.001f;   /* X +2 V */
    ok &= xb_lo >= -5.001f && xb_hi <= 5.001f;   /* X +/-5 V */
    ok &= ya_lo >= -5.001f && ya_hi <= 5.001f;   /* Y +/-5 V */
    ok &= yb_lo >= -0.001f && yb_hi <= 2.001f;   /* Y +2 V */
    printf("Marbles independent X/Y range controls %u Hz: %s\n",
           (unsigned)sample_rate, ok ? "ok" : "FAIL");
    return ok;
}

static int test_y_divider(uint32_t sample_rate)
{
    uint32_t i;
    int changed = 0;
    memset(gates_a, 0, sizeof gates_a);
    memset(gates_b, 0, sizeof gates_b);
    memset(cv_a, 0, sizeof cv_a);
    memset(cv_b, 0, sizeof cv_b);
    if (run(0x31415926u, sample_rate, 0u, gates_a, cv_a) ||
        run(0x31415926u, sample_rate, 4u, gates_b, cv_b))
        return 0;
    for (i = 0; i < kSamples; ++i)
        changed |= cv_a[i * 4u + 3u] != cv_b[i * 4u + 3u];
    printf("Marbles Y divider %u Hz: %s\n", (unsigned)sample_rate, changed ? "ok" : "FAIL");
    return changed;
}

static int test_stock_t_models(uint32_t sample_rate)
{
    uint32_t model;
    for (model = 0; model < 7u; ++model) {
        uint32_t i, gates = 0u;
        memset(gates_a, 0, sizeof gates_a);
        memset(cv_a, 0, sizeof cv_a);
        if (run(0x27182818u, sample_rate, (uint8_t)(model << 4), gates_a, cv_a))
            return 0;
        for (i = 0; i < kSamples * 2u; ++i)
            gates += gates_a[i] != 0u;
        if (!gates) {
            printf("Marbles T model %u %u Hz: FAIL\n", (unsigned)model, (unsigned)sample_rate);
            return 0;
        }
    }
    printf("Marbles stock T models %u Hz: ok\n", (unsigned)sample_rate);
    return 1;
}


static int test_factory_scales(uint32_t sample_rate)
{
    uint32_t scale, i;
    int ok = 1;
    memset(gates_a, 0, sizeof gates_a);
    memset(cv_a, 0, sizeof cv_a);
    selected_scale = 0u;
    if (run(0x5CA1E123u, sample_rate, 0u, gates_a, cv_a, 0.75f))
        return 0;
    for (scale = 1u; scale < 6u; ++scale) {
        int changed = 0;
        memset(gates_b, 0, sizeof gates_b);
        memset(cv_b, 0, sizeof cv_b);
        selected_scale = (uint8_t)scale;
        if (run(0x5CA1E123u, sample_rate, 0u, gates_b, cv_b, 0.75f))
            return 0;
        for (i = 0; i < kSamples; ++i)
            changed |= cv_a[i * 4u] != cv_b[i * 4u] ||
                       cv_a[i * 4u + 1u] != cv_b[i * 4u + 1u] ||
                       cv_a[i * 4u + 2u] != cv_b[i * 4u + 2u];
        ok &= changed;
    }
    selected_scale = 0u;
    printf("Marbles six original factory scales %u Hz: %s\n",
           (unsigned)sample_rate, ok ? "ok" : "FAIL");
    return ok;
}

static int test_max_rate_block_edges(uint8_t model, uint16_t bpm,
                                        uint8_t requested_range, float bias)
{
    uint32_t block, tick, sample, lane, i;
    uint32_t gate_rises[2] = {0u, 0u};
    uint8_t rate = mi_generator_marbles_rate_limit(127u, requested_range, bpm, model);
    uint8_t range = mi_generator_marbles_range_limit(requested_range, bpm, model);
    const uint32_t clock_denominator = (uint32_t)bpm; /* original Marbles T expects quarter-note clock */
    const uint32_t clock_period_samples =
        (44100u * 60u + clock_denominator / 2u) / clock_denominator;
    /* RampExtractor starts from its stock 4,000-sample history and learns
     * external-clock timing over several pulses. Check the FM-1 event budget
     * only after eight real clock edges, not during that original acquisition
     * transient. */
    const uint32_t acquisition_samples = clock_period_samples * 8u;
    const float normalized_rate = (float)rate / 127.0f;

    memset(clock_flags, 0, sizeof clock_flags);
    memset(gates_a, 0, sizeof gates_a);
    memset(cv_a, 0, sizeof cv_a);
    for (tick = 0u; ; ++tick) {
        sample = (tick * 44100u * 60u + clock_denominator / 2u) / clock_denominator;
        if (sample >= kSamples)
            break;
        clock_flags[sample] = 3u;
        if (sample + 1u < kSamples)
            clock_flags[sample + 1u] = 4u;
    }

    mi_marbles_init(0x24044100u + (uint32_t)model * 257u + bpm, 44100u);
    for (block = 0u; block < kBlocks; ++block) {
        mi_marbles_process(&clock_flags[block * kBlock], kBlock,
                           (uint8_t)(block == 0u),
                           normalized_rate, bias, 0.0f,
                           model, range, 0u, 16u, 0.0f, 0.5f, 0.0f,
                           0.5f, 0.5f, 0.5f,
                           0u, 2u, 0u, 0u,
                           0.5f, 0.5f, 0.5f, 6u, 2u,
                           &gates_a[block * kBlock * 2u],
                           &cv_a[block * kBlock * 4u]);
    }

    for (lane = 0u; lane < 2u; ++lane) {
        uint8_t was_high = 0u;
        uint8_t rises_in_control_block = 0u;
        uint32_t first_rise_in_control_block = 0u;
        for (i = 0u; i < kSamples; ++i) {
            uint8_t high = gates_a[i * 2u + lane] != 0u;
            if (i == acquisition_samples || (i & 31u) == 0u)
                rises_in_control_block = 0u;
            if (high && !was_high) {
                if (!rises_in_control_block)
                    first_rise_in_control_block = i;
                ++rises_in_control_block;
                ++gate_rises[lane];
                if (i >= acquisition_samples && rises_in_control_block > 1u) {
                    printf("Marbles model %u at %u BPM: T%u multiple steady-state rises at samples %u and %u; range=%u rate=%u\n",
                           (unsigned)model, (unsigned)bpm, (unsigned)(lane + 1u),
                           (unsigned)first_rise_in_control_block, (unsigned)i,
                           (unsigned)range, (unsigned)rate);
                    return 0;
                }
            }
            was_high = high;
        }
    }
    printf("Marbles model %u at %u BPM: range=%u rate=%u; T1=%u T2=%u rises after %u-sample acquisition, <=1 per 32-sample block\n",
           (unsigned)model, (unsigned)bpm, (unsigned)range, (unsigned)rate,
           (unsigned)gate_rises[0], (unsigned)gate_rises[1],
           (unsigned)acquisition_samples);
    return gate_rises[0] + gate_rises[1] > 0u;
}


static uint32_t hash_float_table(const float *table)
{
    uint32_t h = 2166136261u, i;
    union { float f; uint32_t u; } bits;
    for (i = 0u; i < 257u; ++i) {
        bits.f = table[i];
        h = (h ^ bits.u) * 16777619u;
    }
    return h;
}

static int test_upstream_lookup_tables(void)
{
    const int ok =
        hash_float_table(marbles::lut_raised_cosine) == 0x1839dec9u &&
        hash_float_table(marbles::lut_sine) == 0x48e31c1fu &&
        hash_float_table(marbles::lut_logit) == 0x2555a00bu;
    printf("Marbles upstream 257-entry cosine/sine/logit tables: %s\\n", ok ? "ok" : "FAIL");
    return ok;
}

/* The 45 beta ICDF tables are the original Mutable Instruments resources,
 * packed to nearest Q0.12. These FNV-1a hashes were generated by quantizing
 * every value in the pinned upstream resources.cc table to round(value*4095).
 * This guards every source curve, including the 5%/95% tail segments. */
static int test_upstream_icdf_tables(void)
{
    static const uint32_t expected[45] = {
        0x800b366cu, 0xed95af5bu, 0x1c030b01u, 0x600225f6u, 0x25dede4du,
        0x9e07dddau, 0x16b6b8ddu, 0x249a988bu, 0x8e57a817u,
        0x2432c803u, 0x8b4726fcu, 0x194d3425u, 0x07eb39bdu, 0xb20b9bbcu,
        0x7800d838u, 0x7d7d2f36u, 0x94299a36u, 0xead4823du,
        0x0fffe814u, 0x5283662au, 0xb55ef88cu, 0x07ef056bu, 0xcbbe78f4u,
        0xc49b3be3u, 0x20fa868cu, 0x3f1ec421u, 0xb58f0fb5u,
        0x2dd81a17u, 0xbb296b7fu, 0xaec546dfu, 0xbe063b76u, 0x3e8e6539u,
        0x92db443au, 0x3c8e4978u, 0x3133a4c0u, 0x23fe8d58u,
        0xb344c668u, 0x1c24e74au, 0xdf6ac257u, 0xef233b9bu, 0x2c9b3448u,
        0xd29719bbu, 0xa4354528u, 0x8d6d85c1u, 0x12074bb6u
    };
    uint32_t row, column, i, table = 0u;
    int ok = 1;
    for (row = 0u; row < 5u; ++row) {
        for (column = 0u; column < 9u; ++column, ++table) {
            const uint8_t *bytes = marbles::distributions_table[row * 10u + column];
            uint32_t hash = 2166136261u;
            for (i = 0u; i < 582u; ++i)
                hash = (hash ^ bytes[i]) * 16777619u;
            if (hash != expected[table]) {
                printf("Marbles ICDF table %u/%u hash: %08x != %08x\\n",
                       (unsigned)row, (unsigned)column,
                       (unsigned)hash, (unsigned)expected[table]);
                ok = 0;
            }
        }
    }
    printf("Marbles all 45 ICDF tables match pinned upstream Q0.12 conversion: %s\\n",
           ok ? "ok" : "FAIL");
    return ok;
}

static int test_random_stream_float_conversion(void)
{
    marbles::RandomGenerator word_generator, float_generator;
    marbles::RandomStream word_stream, float_stream;
    uint32_t i;
    word_generator.Init(0x6A09E667u);
    float_generator.Init(0x6A09E667u);
    word_stream.Init(&word_generator);
    float_stream.Init(&float_generator);
    for (i = 0u; i < 4096u; ++i) {
        uint32_t word = word_stream.GetWord();
        float expected = static_cast<float>(word) / 4294967296.0f;
        float actual = float_stream.GetFloat();
        uint32_t expected_bits, actual_bits;
        memcpy(&expected_bits, &expected, sizeof expected_bits);
        memcpy(&actual_bits, &actual, sizeof actual_bits);
        if (expected_bits != actual_bits) {
            printf("Marbles random float mismatch at %u: %08x != %08x\n",
                   (unsigned)i, (unsigned)expected_bits, (unsigned)actual_bits);
            return 0;
        }
    }
    printf("Marbles random float conversion matches upstream: ok\n");
    return 1;
}

static int test_host_cv_mapping(void)
{
    int ok = 1;
    ok &= mi_marbles_rate_from_normalized(0.0f) == -60.0f;
    ok &= mi_marbles_rate_from_normalized(0.5f) == 0.0f;
    ok &= mi_marbles_rate_from_normalized(1.0f) == 60.0f;
    ok &= mi_marbles_rate_from_normalized(-1.0f) == -60.0f;
    ok &= mi_marbles_rate_from_normalized(2.0f) == 60.0f;
    ok &= mi_marbles_cv_to_bipolar(0.0f, 0u) == -32767;
    ok &= mi_marbles_cv_to_bipolar(1.0f, 0u) == 0;
    ok &= mi_marbles_cv_to_bipolar(2.0f, 0u) == 32767;
    ok &= mi_marbles_cv_to_bipolar(0.0f, 1u) == -32767;
    ok &= mi_marbles_cv_to_bipolar(2.5f, 1u) == 0;
    ok &= mi_marbles_cv_to_bipolar(5.0f, 1u) == 32767;
    ok &= mi_marbles_cv_to_bipolar(-5.0f, 2u) == -32767;
    ok &= mi_marbles_cv_to_bipolar(0.0f, 2u) == 0;
    ok &= mi_marbles_cv_to_bipolar(5.0f, 2u) == 32767;
    ok &= mi_marbles_deja_vu(0.0f) == 0.0f;
    ok &= mi_marbles_deja_vu(0.47f) == 0.5f;
    ok &= mi_marbles_deja_vu(0.5f) == 0.5f;
    ok &= mi_marbles_deja_vu(0.53f) == 0.5f;
    ok &= mi_marbles_deja_vu(1.0f) == 1.0f;
    printf("Marbles host rate/CV normalization and original Deja Vu curve: %s\n", ok ? "ok" : "FAIL");
    return ok;
}

int main(void)
{
    if (!test_upstream_lookup_tables() || !test_upstream_icdf_tables() || !test_random_stream_float_conversion() || !test_host_cv_mapping() || !test_sample_rate(32000u) || !test_sample_rate(44100u) ||
        !test_xy_variants(32000u) || !test_xy_variants(44100u) ||
        !test_xy_group_ranges(32000u) || !test_xy_group_ranges(44100u) ||
        !test_y_divider(32000u) || !test_y_divider(44100u) ||
        !test_factory_scales(32000u) || !test_factory_scales(44100u) ||
        !test_stock_t_models(32000u) || !test_stock_t_models(44100u) ||
        !test_max_rate_block_edges(0u, 240u, 2u, 0.5f) ||
        !test_max_rate_block_edges(1u, 240u, 2u, 1.0f) ||
        !test_max_rate_block_edges(1u, 215u, 2u, 1.0f) ||
        !test_max_rate_block_edges(4u, 240u, 2u, 1.0f) ||
        !test_max_rate_block_edges(4u, 215u, 2u, 1.0f) ||
        !test_max_rate_block_edges(6u, 240u, 2u, 1.0f))
        return 1;
    return 0;
}
