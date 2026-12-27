/* Copyright 2011 Emilie Gillet.
 * SPDX-License-Identifier: GPL-3.0-or-later
 * C adaptation of Mutable Instruments Grids pattern_generator.cc,
 * pinned to pichenettes/eurorack f4cfa7697095a28d292bff758beb51deb49b5a86.
 * The algorithmic ordering, map interpolation, perturbation, thresholds,
 * accents, Euclidean lookup and 24-PPQN pulse behavior follow upstream. */
#include "mi_grids.h"

#define MI_GRIDS_PULSES_PER_STEP 3u
#define MI_GRIDS_PULSE_DURATION 44u /* upstream ISR: 8 ticks at 8 kHz = 1 ms; FM-1 at 44.1 kHz */
#define MI_GRIDS_BIT_COMMON 0x08u
#define MI_GRIDS_BIT_CLOCK  0x10u
#define MI_GRIDS_BIT_RESET  0x20u

extern const uint32_t lut_res_euclidean[1024];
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

    if (g->step & 1u)
        return;

    for (i = 0; i < MI_GRIDS_PARTS; ++i) {
        uint8_t length = (uint8_t)((g->settings.euclidean_length[i] >> 3) + 1u);
        uint8_t density = (uint8_t)(g->settings.density[i] >> 3);
        uint16_t address = (uint16_t)((length - 1u) * 32u + density);
        uint32_t step_mask;
        while (g->euclidean_step[i] >= length)
            g->euclidean_step[i] -= length;
        step_mask = (uint32_t)1u << g->euclidean_step[i];
        if (lut_res_euclidean[address] & step_mask)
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
    if (g->settings.output_mode == MI_GRIDS_EUCLIDEAN)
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
    for (i = 0; i < MI_GRIDS_PARTS; ++i) {
        g->settings.density[i] = 128u;
        g->settings.euclidean_length[i] = 128u;
    }
    g->settings.output_mode = MI_GRIDS_DRUMS;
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
        g->euclidean_step[i] = 0u;
        g->part_perturbation[i] = 0u;
    }
}

void mi_grids_reset(mi_grids_t *g)
{
    uint8_t i;
    if (!g)
        return;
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
        if (!(g->step & 1u)) {
            for (i = 0; i < MI_GRIDS_PARTS; ++i)
                ++g->euclidean_step[i];
        }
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

void mi_grids_set_euclidean_settings(mi_grids_t *g,
                                     const uint8_t length[MI_GRIDS_PARTS],
                                     const uint8_t density[MI_GRIDS_PARTS])
{
    uint8_t i;
    if (!g || !length || !density)
        return;
    for (i = 0; i < MI_GRIDS_PARTS; ++i) {
        g->settings.euclidean_length[i] = length[i];
        g->settings.density[i] = density[i];
    }
}

void mi_grids_set_options(mi_grids_t *g, uint8_t output_mode,
                          uint8_t output_clock, uint8_t gate_mode, uint8_t swing)
{
    if (!g)
        return;
    g->settings.output_mode = output_mode == MI_GRIDS_EUCLIDEAN ? MI_GRIDS_EUCLIDEAN : MI_GRIDS_DRUMS;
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
    if (!g || !g->settings.swing || g->settings.output_mode != MI_GRIDS_DRUMS)
        return 0;
    value = (int8_t)mul_u8_shift8(g->settings.randomness, 43u);
    return (g->step & 2u) ? (int8_t)-value : value;
}
