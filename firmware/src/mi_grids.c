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
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
    3u, 3u, 3u, 3u, 3u, 3u, 3u, 3u,
    0u, 0u, 0u, 0u, 0u, 0u, 1u, 1u,
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u,
    5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u,
    5u, 5u, 7u, 7u, 7u, 7u, 7u, 7u,
    0u, 0u, 0u, 0u, 1u, 1u, 1u, 1u,
    1u, 1u, 1u, 1u, 5u, 5u, 5u, 5u,
    5u, 5u, 5u, 5u, 13u, 13u, 13u, 13u,
    13u, 13u, 13u, 13u, 15u, 15u, 15u, 15u,
    0u, 0u, 0u, 0u, 1u, 1u, 1u, 1u,
    1u, 1u, 9u, 9u, 9u, 9u, 9u, 9u,
    13u, 13u, 13u, 13u, 13u, 13u, 29u, 29u,
    29u, 29u, 29u, 29u, 31u, 31u, 31u, 31u,
    0u, 0u, 0u, 1u, 1u, 1u, 1u, 1u,
    9u, 9u, 9u, 9u, 9u, 21u, 21u, 21u,
    21u, 21u, 21u, 45u, 45u, 45u, 45u, 45u,
    61u, 61u, 61u, 61u, 61u, 63u, 63u, 63u,
    0u, 0u, 0u, 1u, 1u, 1u, 1u, 17u,
    17u, 17u, 17u, 17u, 41u, 41u, 41u, 41u,
    45u, 45u, 45u, 45u, 93u, 93u, 93u, 93u,
    93u, 125u, 125u, 125u, 125u, 127u, 127u, 127u,
    0u, 0u, 1u, 1u, 1u, 1u, 17u, 17u,
    17u, 17u, 41u, 41u, 41u, 41u, 85u, 85u,
    85u, 85u, 173u, 173u, 173u, 173u, 221u, 221u,
    221u, 221u, 253u, 253u, 253u, 253u, 255u, 255u,
    0u, 0u, 1u, 1u, 1u, 1u, 33u, 33u,
    33u, 73u, 73u, 73u, 73u, 169u, 169u, 169u,
    173u, 173u, 173u, 365u, 365u, 365u, 365u, 445u,
    445u, 445u, 509u, 509u, 509u, 509u, 511u, 511u,
    0u, 0u, 1u, 1u, 1u, 33u, 33u, 33u,
    145u, 145u, 145u, 297u, 297u, 297u, 341u, 341u,
    341u, 341u, 429u, 429u, 429u, 733u, 733u, 733u,
    957u, 957u, 957u, 1021u, 1021u, 1021u, 1023u, 1023u,
    0u, 0u, 1u, 1u, 1u, 65u, 65u, 65u,
    145u, 145u, 297u, 297u, 297u, 681u, 681u, 681u,
    685u, 685u, 685u, 1453u, 1453u, 1453u, 1757u, 1757u,
    1917u, 1917u, 1917u, 2045u, 2045u, 2045u, 2047u, 2047u,
    0u, 0u, 1u, 1u, 65u, 65u, 65u, 273u,
    273u, 273u, 585u, 585u, 1193u, 1193u, 1193u, 1365u,
    1365u, 1709u, 1709u, 1709u, 2925u, 2925u, 3549u, 3549u,
    3549u, 3965u, 3965u, 3965u, 4093u, 4093u, 4095u, 4095u,
    0u, 0u, 1u, 1u, 129u, 129u, 545u, 545u,
    545u, 1169u, 1169u, 2345u, 2345u, 2345u, 2729u, 2729u,
    2733u, 2733u, 3501u, 3501u, 3501u, 5853u, 5853u, 7101u,
    7101u, 7101u, 7933u, 7933u, 8189u, 8189u, 8191u, 8191u,
    0u, 0u, 1u, 1u, 129u, 129u, 545u, 545u,
    2193u, 2193u, 2345u, 2345u, 2345u, 5289u, 5289u, 5461u,
    5461u, 5805u, 5805u, 11693u, 11693u, 11693u, 11997u, 11997u,
    15293u, 15293u, 16125u, 16125u, 16381u, 16381u, 16383u, 16383u,
    0u, 0u, 1u, 1u, 257u, 257u, 1057u, 1057u,
    2193u, 2193u, 4681u, 4681u, 9513u, 9513u, 10921u, 10921u,
    10925u, 10925u, 13741u, 13741u, 23405u, 23405u, 28381u, 28381u,
    30653u, 30653u, 32253u, 32253u, 32765u, 32765u, 32767u, 32767u,
    0u, 1u, 1u, 257u, 257u, 2113u, 2113u, 4369u,
    4369u, 9361u, 9361u, 10537u, 10537u, 21161u, 21161u, 21845u,
    21845u, 23213u, 23213u, 44461u, 44461u, 46813u, 46813u, 56797u,
    56797u, 61309u, 61309u, 65021u, 65021u, 65533u, 65533u, 65535u,
    0u, 1u, 1u, 513u, 513u, 2113u, 2113u, 8737u,
    8737u, 17553u, 17553u, 18729u, 38057u, 38057u, 43689u, 43689u,
    43693u, 43693u, 54957u, 54957u, 93613u, 95965u, 95965u, 113597u,
    113597u, 126845u, 126845u, 130045u, 130045u, 131069u, 131069u, 131071u,
    0u, 1u, 1u, 513u, 513u, 4161u, 4161u, 16929u,
    34961u, 34961u, 37449u, 37449u, 76073u, 86697u, 86697u, 87381u,
    87381u, 88749u, 88749u, 109997u, 187245u, 187245u, 192221u, 192221u,
    228285u, 253821u, 253821u, 261117u, 261117u, 262141u, 262141u, 262143u,
    0u, 1u, 1u, 1025u, 1025u, 8321u, 16929u, 16929u,
    34961u, 74897u, 74897u, 84265u, 84265u, 169129u, 174761u, 174761u,
    174765u, 174765u, 186029u, 355757u, 355757u, 374493u, 374493u, 454365u,
    490429u, 490429u, 507645u, 522237u, 522237u, 524285u, 524285u, 524287u,
    0u, 1u, 1u, 1025u, 8321u, 8321u, 33825u, 69905u,
    69905u, 148625u, 148625u, 149801u, 304425u, 304425u, 346793u, 349525u,
    349525u, 354989u, 439725u, 439725u, 748973u, 751325u, 751325u, 908765u,
    908765u, 980925u, 1031933u, 1031933u, 1046525u, 1048573u, 1048573u, 1048575u,
    0u, 1u, 1u, 2049u, 16513u, 16513u, 67649u, 139809u,
    139809u, 280721u, 299593u, 299593u, 338217u, 677033u, 677033u, 699049u,
    699053u, 743085u, 743085u, 1420717u, 1497965u, 1497965u, 1535709u, 1817533u,
    1817533u, 1961853u, 2064125u, 2064125u, 2093053u, 2097149u, 2097149u, 2097151u,
    0u, 1u, 1u, 2049u, 33025u, 133185u, 133185u, 270881u,
    297105u, 297105u, 599185u, 608553u, 1217705u, 1217705u, 1395369u, 1398101u,
    1398101u, 1403565u, 1758893u, 1758893u, 2977197u, 2995933u, 3600093u, 3600093u,
    3652541u, 3927933u, 3927933u, 4128253u, 4190205u, 4194301u, 4194301u, 4194303u,
    0u, 1u, 1u, 4097u, 33025u, 133185u, 133185u, 541217u,
    559249u, 1189009u, 1189009u, 1198377u, 2435369u, 2708137u, 2708137u, 2796201u,
    2796205u, 2972333u, 2972333u, 3517869u, 5991853u, 6010589u, 6010589u, 7270109u,
    7306173u, 8122237u, 8122237u, 8322557u, 8380413u, 8388605u, 8388605u, 8388607u,
    0u, 1u, 4097u, 4097u, 65793u, 266305u, 541217u, 541217u,
    1118481u, 2245777u, 2396745u, 2697513u, 2697513u, 4887721u, 5581481u, 5592405u,
    5592405u, 5614253u, 7001773u, 11382189u, 11382189u, 11983725u, 12285661u, 14540253u,
    15694781u, 15694781u, 16244605u, 16645629u, 16769021u, 16769021u, 16777213u, 16777215u,
    0u, 1u, 8193u, 8193u, 131585u, 532609u, 1082401u, 2236961u,
    2236961u, 4491409u, 4793489u, 4868393u, 9741609u, 9741609u, 11096745u, 11184809u,
    11184813u, 11360941u, 14071213u, 14071213u, 23817645u, 23967453u, 24571613u, 29080509u,
    29080509u, 31389629u, 32489213u, 33291261u, 33538045u, 33538045u, 33554429u, 33554431u,
    0u, 1u, 8193u, 131585u, 131585u, 1056897u, 2164801u, 4465185u,
    4753553u, 9577617u, 9577617u, 9586985u, 19212585u, 21664937u, 22358697u, 22369621u,
    22369621u, 22391469u, 23778989u, 28683693u, 47934893u, 47953629u, 47953629u, 57601757u,
    58178493u, 62779261u, 64995069u, 66845693u, 66845693u, 67092477u, 67108861u, 67108863u,
    0u, 1u, 16385u, 262657u, 262657u, 1056897u, 4261953u, 8667681u,
    8947857u, 19022993u, 19173961u, 21580073u, 21580073u, 38966441u, 44389033u, 44739241u,
    44739245u, 45439661u, 56284845u, 91057581u, 91057581u, 95869805u, 96171741u, 116322013u,
    116882365u, 125693821u, 132103933u, 133692413u, 133692413u, 134184957u, 134217725u, 134217727u,
    0u, 1u, 16385u, 525313u, 2113665u, 8521793u, 8521793u, 8929825u,
    17895697u, 35932305u, 38347921u, 38422825u, 77932841u, 86660265u, 89434793u, 89478485u,
    89478485u, 89565869u, 95114925u, 112569773u, 191589805u, 191739613u, 196570845u, 232644061u,
    250575805u, 251391869u, 251391869u, 264208125u, 267384829u, 268402685u, 268435453u, 268435455u,
    0u, 1u, 32769u, 525313u, 4227329u, 8521793u, 17318433u, 35791393u,
    35791393u, 38045841u, 76620945u, 76695849u, 86321449u, 156406953u, 177556137u, 178956969u,
    178956973u, 181758637u, 224057005u, 364228013u, 383479213u, 383629021u, 460779229u, 465288125u,
    465288125u, 502234045u, 519827325u, 528416253u, 535820285u, 536805373u, 536870909u, 536870911u,
    0u, 1u, 32769u, 1049601u, 8421633u, 17043521u, 34636833u, 71442977u,
    71862417u, 152192145u, 153391689u, 155797801u, 311731497u, 346641065u, 357870249u, 357913941u,
    357913941u, 358001325u, 380459693u, 450278829u, 762146221u, 766958445u, 769357533u, 930016989u,
    930855869u, 1004468157u, 1039654781u, 1056898557u, 1071642621u, 1073676285u, 1073741821u, 1073741823u,
    0u, 1u, 65537u, 2099201u, 8421633u, 34087041u, 69273665u, 138682913u,
    143165585u, 287458449u, 306783377u, 307382569u, 614803753u, 625644713u, 714427049u, 715827881u,
    715827885u, 718629549u, 896194221u, 917876141u, 1532718509u, 1533916893u, 1572566749u, 1861152477u,
    1870117821u, 2008936317u, 2079309565u, 2130640381u, 2143285245u, 2147352573u, 2147483645u, 2147483647u,
    0u, 1u, 65537u, 2099201u, 16843009u, 67641473u, 138479681u, 277365281u,
    286331153u, 574916753u, 613491857u, 613566761u, 690563369u, 1246925993u, 1386828457u, 1431481001u,
    1432005293u, 1521310381u, 1801115309u, 2913840557u, 3067833773u, 3067983581u, 3145133789u, 3722304989u,
    3740236733u, 4018007933u, 4159684349u, 4261281277u, 4290768893u, 4294836221u, 4294967293u, 4294967295u
};
