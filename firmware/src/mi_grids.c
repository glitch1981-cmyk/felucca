/* Copyright 2011 Emilie Gillet.
 * SPDX-License-Identifier: GPL-3.0-or-later
 * C adaptation of Mutable Instruments Grids pattern_generator.cc,
 * pinned to pichenettes/eurorack f4cfa7697095a28d292bff758beb51deb49b5a86.
 * The algorithmic ordering, map interpolation, perturbation, thresholds,
 * accents and 24-PPQN pulse behavior follow upstream. */
#include "mi_grids.h"

extern const uint32_t mi_grids_euclidean_lut[1024];

#define MI_GRIDS_PULSES_PER_STEP 3u
#define MI_GRIDS_PULSE_DURATION 44u /* upstream ISR: 8 ticks at 8 kHz = 1 ms; FM-1 at 44.1 kHz */
#define MI_GRIDS_BIT_COMMON 0x08u
#define MI_GRIDS_BIT_CLOCK  0x10u
#define MI_GRIDS_BIT_RESET  0x20u

extern const uint8_t node_0[96], node_1[96], node_2[96], node_3[96], node_4[96];
extern const uint8_t node_5[96], node_6[96], node_7[96], node_8[96], node_9[96];
extern const uint8_t node_10[96], node_11[96], node_12[96], node_13[96], node_14[96];
extern const uint8_t node_15[96], node_16[96], node_17[96], node_18[96], node_19[96];
extern const uint8_t node_20[96], node_21[96], node_22[96], node_23[96], node_24[96];

static const uint8_t *const drum_map[5][5] = {
    {node_10, node_8, node_0, node_9, node_11},
    {node_15, node_7, node_13, node_12, node_6},
    {node_18, node_14, node_4, node_5, node_3},
    {node_23, node_16, node_21, node_1, node_2},
    {node_24, node_19, node_17, node_20, node_22}
};

static uint8_t mix_u8(uint8_t a, uint8_t b, uint8_t balance)
{
    return (uint8_t)(((uint16_t)a * (uint8_t)(255u - balance) +
                      (uint16_t)b * balance) >> 8);
}

static uint8_t mul_u8_shift8(uint8_t a, uint8_t b)
{
    return (uint8_t)(((uint16_t)a * b) >> 8);
}

static void random_update(mi_grids_t *g)
{
    g->random_state = (uint16_t)((g->random_state >> 1) ^
        (uint16_t)(-(int16_t)(g->random_state & 1u) & 0xB400u));
}

static uint8_t random_get_byte(mi_grids_t *g)
{
    random_update(g);
    return (uint8_t)(g->random_state >> 8);
}

static uint8_t read_drum_map(uint8_t step, uint8_t instrument, uint8_t x, uint8_t y)
{
    uint8_t i = (uint8_t)(x >> 6);
    uint8_t j = (uint8_t)(y >> 6);
    uint8_t offset = (uint8_t)(instrument * MI_GRIDS_STEPS + step);
    uint8_t a = drum_map[i][j][offset];
    uint8_t b = drum_map[i + 1u][j][offset];
    uint8_t c = drum_map[i][j + 1u][offset];
    uint8_t d = drum_map[i + 1u][j + 1u][offset];
    uint8_t xf = (uint8_t)(x << 2);
    uint8_t yf = (uint8_t)(y << 2);
    return mix_u8(mix_u8(a, b, xf), mix_u8(c, d, xf), yf);
}

static void evaluate_drums(mi_grids_t *g)
{
    uint8_t instrument_mask = 1u;
    uint8_t accent_bits = 0u;
    uint8_t i;

    if (g->step == 0u) {
        for (i = 0; i < MI_GRIDS_PARTS; ++i) {
            uint8_t randomness = g->settings.swing ? 0u : (uint8_t)(g->settings.randomness >> 2);
            g->part_perturbation[i] = mul_u8_shift8(random_get_byte(g), randomness);
        }
    }

    for (i = 0; i < MI_GRIDS_PARTS; ++i) {
        uint8_t level = read_drum_map(g->step, i, g->settings.x, g->settings.y);
        uint8_t perturbation = g->part_perturbation[i];
        uint8_t threshold = (uint8_t)~g->settings.density[i];
        if (level < (uint8_t)(255u - perturbation))
            level = (uint8_t)(level + perturbation);
        else
            level = 255u;
        if (level > threshold) {
            if (level > 192u)
                accent_bits |= instrument_mask;
            g->state |= instrument_mask;
        }
        instrument_mask <<= 1;
    }

    if (g->settings.output_clock) {
        if (accent_bits)
            g->state |= MI_GRIDS_BIT_COMMON;
        if (g->step == 0u)
            g->state |= MI_GRIDS_BIT_RESET;
    } else {
        g->state |= (uint8_t)(accent_bits << 3);
    }
}

static void evaluate_euclidean(mi_grids_t *g)
{
    uint8_t instrument_mask = 1u;
    uint8_t reset_bits = 0u;
    uint8_t i;

    /* Original PatternGenerator::EvaluateEuclidean refreshes on 16th notes. */
    if (g->step & 1u)
        return;

    for (i = 0; i < MI_GRIDS_PARTS; ++i) {
        uint8_t length = (uint8_t)((g->settings.euclidean_length[i] >> 3) + 1u);
        uint8_t density = (uint8_t)(g->settings.density[i] >> 3);
        uint16_t address = (uint16_t)((uint16_t)(length - 1u) * 32u + density);
        uint32_t step_mask;
        uint32_t pattern_bits;

        while (g->euclidean_step[i] >= length)
            g->euclidean_step[i] = (uint8_t)(g->euclidean_step[i] - length);
        step_mask = 1UL << g->euclidean_step[i];
        pattern_bits = mi_grids_euclidean_lut[address];
        if (pattern_bits & step_mask)
            g->state |= instrument_mask;
        if (g->euclidean_step[i] == 0u)
            reset_bits |= instrument_mask;
        instrument_mask <<= 1;
    }

    if (g->settings.output_clock) {
        if (reset_bits)
            g->state |= MI_GRIDS_BIT_COMMON;
        if (reset_bits == 0x07u)
            g->state |= MI_GRIDS_BIT_RESET;
    } else {
        g->state |= (uint8_t)(reset_bits << 3);
    }
}

static void evaluate(mi_grids_t *g)
{
    g->state = 0u;
    g->pulse_duration_counter = 0u;
    random_update(g);
    g->state |= 0x40u;
    g->state |= (uint8_t)(g->random_state & 0x80u);
    if (g->settings.output_clock)
        g->state |= MI_GRIDS_BIT_CLOCK;
    if (g->pulse != 0u)
        return;
    if (g->settings.output_mode == MI_GRIDS_OUTPUT_EUCLIDEAN)
        evaluate_euclidean(g);
    else
        evaluate_drums(g);
}

void mi_grids_init(mi_grids_t *g, uint16_t seed)
{
    uint8_t i;
    if (!g)
        return;
    g->settings.x = 128u;
    g->settings.y = 128u;
    g->settings.randomness = 0u;
    g->settings.output_mode = MI_GRIDS_OUTPUT_DRUMS;
    for (i = 0; i < MI_GRIDS_PARTS; ++i) {
        g->settings.density[i] = 128u;
        g->settings.euclidean_length[i] = 127u;
        g->euclidean_step[i] = 0u;
    }
    g->settings.output_clock = 0u;
    g->settings.gate_mode = 1u;
    g->settings.swing = 0u;
    g->random_state = seed ? seed : 0xACE1u;
    g->pulse = 0u;
    g->step = 0u;
    g->state = 0u;
    g->pulse_duration_counter = 0u;
    g->first_beat = 0u;
    g->beat = 0u;
    for (i = 0; i < MI_GRIDS_PARTS; ++i) {
        g->part_perturbation[i] = 0u;
    }
}

void mi_grids_reset(mi_grids_t *g)
{
    if (!g)
        return;
    uint8_t i;
    g->step = 0u;
    g->pulse = 0u;
    for (i = 0; i < MI_GRIDS_PARTS; ++i)
        g->euclidean_step[i] = 0u;
}

void mi_grids_retrigger(mi_grids_t *g)
{
    if (g)
        evaluate(g);
}

void mi_grids_tick_clock(mi_grids_t *g, uint8_t num_pulses)
{
    uint8_t i;
    if (!g)
        return;
    evaluate(g);
    g->beat = (uint8_t)((g->step & 7u) == 0u);
    g->first_beat = (uint8_t)(g->step == 0u);
    g->pulse = (uint8_t)(g->pulse + num_pulses);
    while (g->pulse >= MI_GRIDS_PULSES_PER_STEP) {
        g->pulse = (uint8_t)(g->pulse - MI_GRIDS_PULSES_PER_STEP);
        if (!(g->step & 1u))
            for (i = 0; i < MI_GRIDS_PARTS; ++i)
                ++g->euclidean_step[i];
        ++g->step;
    }
    if (g->step >= MI_GRIDS_STEPS)
        g->step = (uint8_t)(g->step - MI_GRIDS_STEPS);
}

void mi_grids_increment_pulse_counter(mi_grids_t *g)
{
    if (!g)
        return;
    ++g->pulse_duration_counter;
    if (g->pulse_duration_counter >= MI_GRIDS_PULSE_DURATION && !g->settings.gate_mode)
        g->state = 0u;
}

/* Advance the sample-timed gate in one operation. This is equivalent to
 * repeated mi_grids_increment_pulse_counter() calls, including uint8 wrap
 * while gate mode is enabled. The audio block uses this to avoid a per-sample
 * loop just to age the 1 ms trigger pulse. */
void mi_grids_advance_pulse_counter(mi_grids_t *g, uint32_t samples)
{
    uint8_t before;
    uint32_t until_clear;
    if (!g || !samples)
        return;
    before = g->pulse_duration_counter;
    g->pulse_duration_counter = (uint8_t)(before + samples);
    if (g->settings.gate_mode || !g->state)
        return;
    if (before < MI_GRIDS_PULSE_DURATION)
        until_clear = MI_GRIDS_PULSE_DURATION - before;
    else
        until_clear = before == UINT8_MAX ? (uint32_t)MI_GRIDS_PULSE_DURATION + 1u : 1u;
    if (samples >= until_clear)
        g->state = 0u;
}

void mi_grids_clock_falling_edge(mi_grids_t *g)
{
    if (g && g->settings.gate_mode)
        g->state = 0u;
}

void mi_grids_set_drum_settings(mi_grids_t *g, uint8_t x, uint8_t y,
                                uint8_t randomness, const uint8_t density[MI_GRIDS_PARTS])
{
    uint8_t i;
    if (!g || !density)
        return;
    g->settings.x = x;
    g->settings.y = y;
    g->settings.randomness = randomness;
    for (i = 0; i < MI_GRIDS_PARTS; ++i)
        g->settings.density[i] = density[i];
}

void mi_grids_set_euclidean_lengths(mi_grids_t *g, const uint8_t length[MI_GRIDS_PARTS])
{
    uint8_t i;
    if (!g || !length)
        return;
    for (i = 0; i < MI_GRIDS_PARTS; ++i)
        g->settings.euclidean_length[i] = length[i];
}

void mi_grids_set_output_mode(mi_grids_t *g, uint8_t output_mode)
{
    if (g)
        g->settings.output_mode = (uint8_t)(output_mode <= MI_GRIDS_OUTPUT_DRUMS
                                             ? output_mode : MI_GRIDS_OUTPUT_DRUMS);
}

void mi_grids_set_options(mi_grids_t *g, uint8_t output_clock,
                          uint8_t gate_mode, uint8_t swing)
{
    if (!g)
        return;
    g->settings.output_clock = (uint8_t)(output_clock != 0u);
    g->settings.gate_mode = (uint8_t)(gate_mode != 0u);
    g->settings.swing = (uint8_t)(swing != 0u);
}

uint8_t mi_grids_state(const mi_grids_t *g) { return g ? g->state : 0u; }
uint8_t mi_grids_step(const mi_grids_t *g) { return g ? g->step : 0u; }
uint8_t mi_grids_on_first_beat(const mi_grids_t *g) { return g ? g->first_beat : 0u; }
uint8_t mi_grids_on_beat(const mi_grids_t *g) { return g ? g->beat : 0u; }

int8_t mi_grids_swing_amount(const mi_grids_t *g)
{
    int8_t value;
    if (!g || !g->settings.swing || g->settings.output_mode != MI_GRIDS_OUTPUT_DRUMS)
        return 0;
    value = (int8_t)mul_u8_shift8(g->settings.randomness, 43u);
    return (g->step & 2u) ? (int8_t)-value : value;
}

/* Original Mutable Instruments Grids Euclidean lookup table.
 * Source: pichenettes/eurorack f4cfa7697095a28d292bff758beb51deb49b5a86. */
const uint32_t mi_grids_euclidean_lut[1024] = {
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u,
    0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00000003u, 0x00000003u, 0x00000003u, 0x00000003u, 0x00000003u, 0x00000003u, 0x00000003u, 0x00000003u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u,
    0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00000005u, 0x00000005u, 0x00000005u, 0x00000005u, 0x00000005u, 0x00000005u, 0x00000005u, 0x00000005u,
    0x00000005u, 0x00000005u, 0x00000007u, 0x00000007u, 0x00000007u, 0x00000007u, 0x00000007u, 0x00000007u,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000005u, 0x00000005u, 0x00000005u, 0x00000005u,
    0x00000005u, 0x00000005u, 0x00000005u, 0x00000005u, 0x0000000du, 0x0000000du, 0x0000000du, 0x0000000du,
    0x0000000du, 0x0000000du, 0x0000000du, 0x0000000du, 0x0000000fu, 0x0000000fu, 0x0000000fu, 0x0000000fu,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00000001u, 0x00000001u, 0x00000009u, 0x00000009u, 0x00000009u, 0x00000009u, 0x00000009u, 0x00000009u,
    0x0000000du, 0x0000000du, 0x0000000du, 0x0000000du, 0x0000000du, 0x0000000du, 0x0000001du, 0x0000001du,
    0x0000001du, 0x0000001du, 0x0000001du, 0x0000001du, 0x0000001fu, 0x0000001fu, 0x0000001fu, 0x0000001fu,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u,
    0x00000009u, 0x00000009u, 0x00000009u, 0x00000009u, 0x00000009u, 0x00000015u, 0x00000015u, 0x00000015u,
    0x00000015u, 0x00000015u, 0x00000015u, 0x0000002du, 0x0000002du, 0x0000002du, 0x0000002du, 0x0000002du,
    0x0000003du, 0x0000003du, 0x0000003du, 0x0000003du, 0x0000003du, 0x0000003fu, 0x0000003fu, 0x0000003fu,
    0x00000000u, 0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000011u,
    0x00000011u, 0x00000011u, 0x00000011u, 0x00000011u, 0x00000029u, 0x00000029u, 0x00000029u, 0x00000029u,
    0x0000002du, 0x0000002du, 0x0000002du, 0x0000002du, 0x0000005du, 0x0000005du, 0x0000005du, 0x0000005du,
    0x0000005du, 0x0000007du, 0x0000007du, 0x0000007du, 0x0000007du, 0x0000007fu, 0x0000007fu, 0x0000007fu,
    0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000011u, 0x00000011u,
    0x00000011u, 0x00000011u, 0x00000029u, 0x00000029u, 0x00000029u, 0x00000029u, 0x00000055u, 0x00000055u,
    0x00000055u, 0x00000055u, 0x000000adu, 0x000000adu, 0x000000adu, 0x000000adu, 0x000000ddu, 0x000000ddu,
    0x000000ddu, 0x000000ddu, 0x000000fdu, 0x000000fdu, 0x000000fdu, 0x000000fdu, 0x000000ffu, 0x000000ffu,
    0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000021u, 0x00000021u,
    0x00000021u, 0x00000049u, 0x00000049u, 0x00000049u, 0x00000049u, 0x000000a9u, 0x000000a9u, 0x000000a9u,
    0x000000adu, 0x000000adu, 0x000000adu, 0x0000016du, 0x0000016du, 0x0000016du, 0x0000016du, 0x000001bdu,
    0x000001bdu, 0x000001bdu, 0x000001fdu, 0x000001fdu, 0x000001fdu, 0x000001fdu, 0x000001ffu, 0x000001ffu,
    0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000021u, 0x00000021u, 0x00000021u,
    0x00000091u, 0x00000091u, 0x00000091u, 0x00000129u, 0x00000129u, 0x00000129u, 0x00000155u, 0x00000155u,
    0x00000155u, 0x00000155u, 0x000001adu, 0x000001adu, 0x000001adu, 0x000002ddu, 0x000002ddu, 0x000002ddu,
    0x000003bdu, 0x000003bdu, 0x000003bdu, 0x000003fdu, 0x000003fdu, 0x000003fdu, 0x000003ffu, 0x000003ffu,
    0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000001u, 0x00000041u, 0x00000041u, 0x00000041u,
    0x00000091u, 0x00000091u, 0x00000129u, 0x00000129u, 0x00000129u, 0x000002a9u, 0x000002a9u, 0x000002a9u,
    0x000002adu, 0x000002adu, 0x000002adu, 0x000005adu, 0x000005adu, 0x000005adu, 0x000006ddu, 0x000006ddu,
    0x0000077du, 0x0000077du, 0x0000077du, 0x000007fdu, 0x000007fdu, 0x000007fdu, 0x000007ffu, 0x000007ffu,
    0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000041u, 0x00000041u, 0x00000041u, 0x00000111u,
    0x00000111u, 0x00000111u, 0x00000249u, 0x00000249u, 0x000004a9u, 0x000004a9u, 0x000004a9u, 0x00000555u,
    0x00000555u, 0x000006adu, 0x000006adu, 0x000006adu, 0x00000b6du, 0x00000b6du, 0x00000dddu, 0x00000dddu,
    0x00000dddu, 0x00000f7du, 0x00000f7du, 0x00000f7du, 0x00000ffdu, 0x00000ffdu, 0x00000fffu, 0x00000fffu,
    0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000081u, 0x00000081u, 0x00000221u, 0x00000221u,
    0x00000221u, 0x00000491u, 0x00000491u, 0x00000929u, 0x00000929u, 0x00000929u, 0x00000aa9u, 0x00000aa9u,
    0x00000aadu, 0x00000aadu, 0x00000dadu, 0x00000dadu, 0x00000dadu, 0x000016ddu, 0x000016ddu, 0x00001bbdu,
    0x00001bbdu, 0x00001bbdu, 0x00001efdu, 0x00001efdu, 0x00001ffdu, 0x00001ffdu, 0x00001fffu, 0x00001fffu,
    0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000081u, 0x00000081u, 0x00000221u, 0x00000221u,
    0x00000891u, 0x00000891u, 0x00000929u, 0x00000929u, 0x00000929u, 0x000014a9u, 0x000014a9u, 0x00001555u,
    0x00001555u, 0x000016adu, 0x000016adu, 0x00002dadu, 0x00002dadu, 0x00002dadu, 0x00002eddu, 0x00002eddu,
    0x00003bbdu, 0x00003bbdu, 0x00003efdu, 0x00003efdu, 0x00003ffdu, 0x00003ffdu, 0x00003fffu, 0x00003fffu,
    0x00000000u, 0x00000000u, 0x00000001u, 0x00000001u, 0x00000101u, 0x00000101u, 0x00000421u, 0x00000421u,
    0x00000891u, 0x00000891u, 0x00001249u, 0x00001249u, 0x00002529u, 0x00002529u, 0x00002aa9u, 0x00002aa9u,
    0x00002aadu, 0x00002aadu, 0x000035adu, 0x000035adu, 0x00005b6du, 0x00005b6du, 0x00006eddu, 0x00006eddu,
    0x000077bdu, 0x000077bdu, 0x00007dfdu, 0x00007dfdu, 0x00007ffdu, 0x00007ffdu, 0x00007fffu, 0x00007fffu,
    0x00000000u, 0x00000001u, 0x00000001u, 0x00000101u, 0x00000101u, 0x00000841u, 0x00000841u, 0x00001111u,
    0x00001111u, 0x00002491u, 0x00002491u, 0x00002929u, 0x00002929u, 0x000052a9u, 0x000052a9u, 0x00005555u,
    0x00005555u, 0x00005aadu, 0x00005aadu, 0x0000adadu, 0x0000adadu, 0x0000b6ddu, 0x0000b6ddu, 0x0000ddddu,
    0x0000ddddu, 0x0000ef7du, 0x0000ef7du, 0x0000fdfdu, 0x0000fdfdu, 0x0000fffdu, 0x0000fffdu, 0x0000ffffu,
    0x00000000u, 0x00000001u, 0x00000001u, 0x00000201u, 0x00000201u, 0x00000841u, 0x00000841u, 0x00002221u,
    0x00002221u, 0x00004491u, 0x00004491u, 0x00004929u, 0x000094a9u, 0x000094a9u, 0x0000aaa9u, 0x0000aaa9u,
    0x0000aaadu, 0x0000aaadu, 0x0000d6adu, 0x0000d6adu, 0x00016dadu, 0x000176ddu, 0x000176ddu, 0x0001bbbdu,
    0x0001bbbdu, 0x0001ef7du, 0x0001ef7du, 0x0001fbfdu, 0x0001fbfdu, 0x0001fffdu, 0x0001fffdu, 0x0001ffffu,
    0x00000000u, 0x00000001u, 0x00000001u, 0x00000201u, 0x00000201u, 0x00001041u, 0x00001041u, 0x00004221u,
    0x00008891u, 0x00008891u, 0x00009249u, 0x00009249u, 0x00012929u, 0x000152a9u, 0x000152a9u, 0x00015555u,
    0x00015555u, 0x00015aadu, 0x00015aadu, 0x0001adadu, 0x0002db6du, 0x0002db6du, 0x0002eeddu, 0x0002eeddu,
    0x00037bbdu, 0x0003df7du, 0x0003df7du, 0x0003fbfdu, 0x0003fbfdu, 0x0003fffdu, 0x0003fffdu, 0x0003ffffu,
    0x00000000u, 0x00000001u, 0x00000001u, 0x00000401u, 0x00000401u, 0x00002081u, 0x00004221u, 0x00004221u,
    0x00008891u, 0x00012491u, 0x00012491u, 0x00014929u, 0x00014929u, 0x000294a9u, 0x0002aaa9u, 0x0002aaa9u,
    0x0002aaadu, 0x0002aaadu, 0x0002d6adu, 0x00056dadu, 0x00056dadu, 0x0005b6ddu, 0x0005b6ddu, 0x0006eeddu,
    0x00077bbdu, 0x00077bbdu, 0x0007befdu, 0x0007f7fdu, 0x0007f7fdu, 0x0007fffdu, 0x0007fffdu, 0x0007ffffu,
    0x00000000u, 0x00000001u, 0x00000001u, 0x00000401u, 0x00002081u, 0x00002081u, 0x00008421u, 0x00011111u,
    0x00011111u, 0x00024491u, 0x00024491u, 0x00024929u, 0x0004a529u, 0x0004a529u, 0x00054aa9u, 0x00055555u,
    0x00055555u, 0x00056aadu, 0x0006b5adu, 0x0006b5adu, 0x000b6dadu, 0x000b76ddu, 0x000b76ddu, 0x000dddddu,
    0x000dddddu, 0x000ef7bdu, 0x000fbefdu, 0x000fbefdu, 0x000ff7fdu, 0x000ffffdu, 0x000ffffdu, 0x000fffffu,
    0x00000000u, 0x00000001u, 0x00000001u, 0x00000801u, 0x00004081u, 0x00004081u, 0x00010841u, 0x00022221u,
    0x00022221u, 0x00044891u, 0x00049249u, 0x00049249u, 0x00052929u, 0x000a54a9u, 0x000a54a9u, 0x000aaaa9u,
    0x000aaaadu, 0x000b56adu, 0x000b56adu, 0x0015adadu, 0x0016db6du, 0x0016db6du, 0x00176eddu, 0x001bbbbdu,
    0x001bbbbdu, 0x001def7du, 0x001f7efdu, 0x001f7efdu, 0x001feffdu, 0x001ffffdu, 0x001ffffdu, 0x001fffffu,
    0x00000000u, 0x00000001u, 0x00000001u, 0x00000801u, 0x00008101u, 0x00020841u, 0x00020841u, 0x00042221u,
    0x00048891u, 0x00048891u, 0x00092491u, 0x00094929u, 0x001294a9u, 0x001294a9u, 0x00154aa9u, 0x00155555u,
    0x00155555u, 0x00156aadu, 0x001ad6adu, 0x001ad6adu, 0x002d6dadu, 0x002db6ddu, 0x0036eeddu, 0x0036eeddu,
    0x0037bbbdu, 0x003bef7du, 0x003bef7du, 0x003efdfdu, 0x003feffdu, 0x003ffffdu, 0x003ffffdu, 0x003fffffu,
    0x00000000u, 0x00000001u, 0x00000001u, 0x00001001u, 0x00008101u, 0x00020841u, 0x00020841u, 0x00084221u,
    0x00088891u, 0x00122491u, 0x00122491u, 0x00124929u, 0x00252929u, 0x002952a9u, 0x002952a9u, 0x002aaaa9u,
    0x002aaaadu, 0x002d5aadu, 0x002d5aadu, 0x0035adadu, 0x005b6dadu, 0x005bb6ddu, 0x005bb6ddu, 0x006eeeddu,
    0x006f7bbdu, 0x007bef7du, 0x007bef7du, 0x007efdfdu, 0x007fdffdu, 0x007ffffdu, 0x007ffffdu, 0x007fffffu,
    0x00000000u, 0x00000001u, 0x00001001u, 0x00001001u, 0x00010101u, 0x00041041u, 0x00084221u, 0x00084221u,
    0x00111111u, 0x00224491u, 0x00249249u, 0x00292929u, 0x00292929u, 0x004a94a9u, 0x00552aa9u, 0x00555555u,
    0x00555555u, 0x0055aaadu, 0x006ad6adu, 0x00adadadu, 0x00adadadu, 0x00b6db6du, 0x00bb76ddu, 0x00ddddddu,
    0x00ef7bbdu, 0x00ef7bbdu, 0x00f7df7du, 0x00fdfdfdu, 0x00ffdffdu, 0x00ffdffdu, 0x00fffffdu, 0x00ffffffu,
    0x00000000u, 0x00000001u, 0x00002001u, 0x00002001u, 0x00020201u, 0x00082081u, 0x00108421u, 0x00222221u,
    0x00222221u, 0x00448891u, 0x00492491u, 0x004a4929u, 0x0094a529u, 0x0094a529u, 0x00a952a9u, 0x00aaaaa9u,
    0x00aaaaadu, 0x00ad5aadu, 0x00d6b5adu, 0x00d6b5adu, 0x016b6dadu, 0x016db6ddu, 0x0176eeddu, 0x01bbbbbdu,
    0x01bbbbbdu, 0x01def7bdu, 0x01efbefdu, 0x01fbfbfdu, 0x01ffbffdu, 0x01ffbffdu, 0x01fffffdu, 0x01ffffffu,
    0x00000000u, 0x00000001u, 0x00002001u, 0x00020201u, 0x00020201u, 0x00102081u, 0x00210841u, 0x00442221u,
    0x00488891u, 0x00922491u, 0x00922491u, 0x00924929u, 0x01252929u, 0x014a94a9u, 0x01552aa9u, 0x01555555u,
    0x01555555u, 0x0155aaadu, 0x016ad6adu, 0x01b5adadu, 0x02db6dadu, 0x02dbb6ddu, 0x02dbb6ddu, 0x036eeeddu,
    0x0377bbbdu, 0x03bdef7du, 0x03dfbefdu, 0x03fbfbfdu, 0x03fbfbfdu, 0x03ffbffdu, 0x03fffffdu, 0x03ffffffu,
    0x00000000u, 0x00000001u, 0x00004001u, 0x00040201u, 0x00040201u, 0x00102081u, 0x00410841u, 0x00844221u,
    0x00888891u, 0x01224491u, 0x01249249u, 0x01494929u, 0x01494929u, 0x025294a9u, 0x02a552a9u, 0x02aaaaa9u,
    0x02aaaaadu, 0x02b55aadu, 0x035ad6adu, 0x056d6dadu, 0x056d6dadu, 0x05b6db6du, 0x05bb76ddu, 0x06eeeeddu,
    0x06f77bbdu, 0x077def7du, 0x07dfbefdu, 0x07f7fbfdu, 0x07f7fbfdu, 0x07ff7ffdu, 0x07fffffdu, 0x07ffffffu,
    0x00000000u, 0x00000001u, 0x00004001u, 0x00080401u, 0x00204081u, 0x00820841u, 0x00820841u, 0x00884221u,
    0x01111111u, 0x02244891u, 0x02492491u, 0x024a4929u, 0x04a52929u, 0x052a54a9u, 0x0554aaa9u, 0x05555555u,
    0x05555555u, 0x0556aaadu, 0x05ab56adu, 0x06b5adadu, 0x0b6b6dadu, 0x0b6db6ddu, 0x0bb76eddu, 0x0dddddddu,
    0x0eef7bbdu, 0x0efbef7du, 0x0efbef7du, 0x0fbf7efdu, 0x0feff7fdu, 0x0fff7ffdu, 0x0ffffffdu, 0x0fffffffu,
    0x00000000u, 0x00000001u, 0x00008001u, 0x00080401u, 0x00408101u, 0x00820841u, 0x01084221u, 0x02222221u,
    0x02222221u, 0x02448891u, 0x04912491u, 0x04924929u, 0x05252929u, 0x095294a9u, 0x0a954aa9u, 0x0aaaaaa9u,
    0x0aaaaaadu, 0x0ad56aadu, 0x0d5ad6adu, 0x15b5adadu, 0x16db6dadu, 0x16ddb6ddu, 0x1b76eeddu, 0x1bbbbbbdu,
    0x1bbbbbbdu, 0x1def7bbdu, 0x1efbef7du, 0x1f7efdfdu, 0x1feff7fdu, 0x1ffefffdu, 0x1ffffffdu, 0x1fffffffu,
    0x00000000u, 0x00000001u, 0x00008001u, 0x00100401u, 0x00808101u, 0x01041041u, 0x02108421u, 0x04422221u,
    0x04488891u, 0x09124491u, 0x09249249u, 0x09494929u, 0x1294a529u, 0x14a952a9u, 0x1554aaa9u, 0x15555555u,
    0x15555555u, 0x1556aaadu, 0x16ad5aadu, 0x1ad6b5adu, 0x2d6d6dadu, 0x2db6db6du, 0x2ddb76ddu, 0x376eeeddu,
    0x377bbbbdu, 0x3bdef7bdu, 0x3df7df7du, 0x3efefdfdu, 0x3fdff7fdu, 0x3ffefffdu, 0x3ffffffdu, 0x3fffffffu,
    0x00000000u, 0x00000001u, 0x00010001u, 0x00200801u, 0x00808101u, 0x02082081u, 0x04210841u, 0x08442221u,
    0x08888891u, 0x11224491u, 0x12492491u, 0x12524929u, 0x24a52929u, 0x254a94a9u, 0x2a954aa9u, 0x2aaaaaa9u,
    0x2aaaaaadu, 0x2ad56aadu, 0x356ad6adu, 0x36b5adadu, 0x5b5b6dadu, 0x5b6db6ddu, 0x5dbb76ddu, 0x6eeeeeddu,
    0x6f77bbbdu, 0x77bdef7du, 0x7befbefdu, 0x7efefdfdu, 0x7fbfeffdu, 0x7ffdfffdu, 0x7ffffffdu, 0x7fffffffu,
    0x00000000u, 0x00000001u, 0x00010001u, 0x00200801u, 0x01010101u, 0x04082081u, 0x08410841u, 0x10884221u,
    0x11111111u, 0x22448891u, 0x24912491u, 0x24924929u, 0x29292929u, 0x4a5294a9u, 0x52a952a9u, 0x5552aaa9u,
    0x555aaaadu, 0x5aad5aadu, 0x6b5ad6adu, 0xadadadadu, 0xb6db6dadu, 0xb6ddb6ddu, 0xbb76eeddu, 0xddddddddu,
    0xdeef7bbdu, 0xef7def7du, 0xf7efbefdu, 0xfdfdfdfdu, 0xffbfeffdu, 0xfffdfffdu, 0xfffffffdu, 0xffffffffu
};
