/* Copyright 2011 Emilie Gillet.
 * SPDX-License-Identifier: GPL-3.0-or-later
 * C adaptation of Mutable Instruments Grids pattern_generator.{h,cc},
 * pinned to pichenettes/eurorack f4cfa7697095a28d292bff758beb51deb49b5a86.
 * Preserve the original GPL notice when redistributing this adaptation. */
#ifndef FELUCCA_MI_GRIDS_H
#define FELUCCA_MI_GRIDS_H

#include <stdint.h>

#define MI_GRIDS_PARTS 3u
#define MI_GRIDS_STEPS 32u
#define MI_GRIDS_OUTPUT_EUCLIDEAN 0u
#define MI_GRIDS_OUTPUT_DRUMS 1u

typedef struct {
    uint8_t x;
    uint8_t y;
    uint8_t randomness;
    uint8_t density[MI_GRIDS_PARTS];
    uint8_t euclidean_length[MI_GRIDS_PARTS];
    uint8_t output_mode;
    uint8_t output_clock;
    uint8_t gate_mode;
    uint8_t swing;
} mi_grids_settings_t;

typedef struct {
    mi_grids_settings_t settings;
    uint16_t random_state;
    uint8_t pulse;
    uint8_t step;
    uint8_t euclidean_step[MI_GRIDS_PARTS];
    uint8_t state;
    uint8_t part_perturbation[MI_GRIDS_PARTS];
    uint8_t pulse_duration_counter;
    uint8_t first_beat;
    uint8_t beat;
} mi_grids_t;

void mi_grids_init(mi_grids_t *g, uint16_t seed);
void mi_grids_reset(mi_grids_t *g);
void mi_grids_retrigger(mi_grids_t *g);
void mi_grids_tick_clock(mi_grids_t *g, uint8_t num_pulses);
void mi_grids_increment_pulse_counter(mi_grids_t *g);
void mi_grids_advance_pulse_counter(mi_grids_t *g, uint32_t samples);
void mi_grids_clock_falling_edge(mi_grids_t *g);
void mi_grids_set_drum_settings(mi_grids_t *g, uint8_t x, uint8_t y,
                                uint8_t randomness, const uint8_t density[MI_GRIDS_PARTS]);
void mi_grids_set_euclidean_lengths(mi_grids_t *g, const uint8_t length[MI_GRIDS_PARTS]);
void mi_grids_set_output_mode(mi_grids_t *g, uint8_t output_mode);
void mi_grids_set_options(mi_grids_t *g, uint8_t output_clock,
                          uint8_t gate_mode, uint8_t swing);
uint8_t mi_grids_state(const mi_grids_t *g);
uint8_t mi_grids_step(const mi_grids_t *g);
int8_t mi_grids_swing_amount(const mi_grids_t *g);
uint8_t mi_grids_on_first_beat(const mi_grids_t *g);
uint8_t mi_grids_on_beat(const mi_grids_t *g);

#endif
