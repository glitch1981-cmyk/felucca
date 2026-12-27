#ifndef FELUCCA_MI_MARBLES_H
#define FELUCCA_MI_MARBLES_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MI_MARBLES_MAX_BLOCK 128u
void mi_marbles_init(uint32_t seed, uint32_t sample_rate);
void mi_marbles_process(const uint8_t *clock_flags, uint32_t n, uint8_t reset,
                        float t_rate, float t_bias, float t_jitter,
                        uint8_t t_model, uint8_t t_range, float t_deja_vu,
                        uint8_t t_length, float t_pulse_width_mean, float t_pulse_width_std,
                        float x_spread, float x_bias, float x_steps,
                        uint8_t *gate_out, float *voltage_out);
#ifdef __cplusplus
}
#endif
#endif
