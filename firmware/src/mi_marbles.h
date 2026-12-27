#ifndef FELUCCA_MI_MARBLES_H
#define FELUCCA_MI_MARBLES_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MI_MARBLES_MAX_BLOCK 128u
void mi_marbles_init(uint32_t seed, uint32_t sample_rate);
float mi_marbles_deja_vu(float amount);
float mi_marbles_rate_from_normalized(float amount);
int16_t mi_marbles_cv_to_bipolar(float voltage, uint8_t range);
void mi_marbles_process_u7(const uint8_t *clock_flags, uint32_t n, uint8_t reset,
                           uint8_t t_rate, uint8_t t_bias, uint8_t t_jitter,
                           uint8_t t_model, uint8_t t_range, uint8_t t_deja_mode,
                           uint8_t t_length, uint8_t deja_vu,
                           uint8_t t_pulse_width_mean, uint8_t t_pulse_width_std,
                           uint8_t x_spread, uint8_t x_bias, uint8_t x_steps,
                           uint8_t x_mode, uint8_t x_range, uint8_t x_deja_mode,
                           uint8_t x_scale,
                           uint8_t y_spread, uint8_t y_bias, uint8_t y_steps,
                           uint8_t y_divider, uint8_t y_range,
                           uint8_t *gate_out, float *voltage_out);
void mi_marbles_process_raw(const uint8_t *clock_flags, uint32_t n, uint8_t reset,
                            uint8_t t_rate, uint8_t t_bias, uint8_t t_jitter,
                            uint8_t t_model, uint8_t t_range, uint8_t t_deja_mode,
                            uint8_t t_length, uint8_t deja_vu_amount,
                            uint8_t t_pulse_width_mean, uint8_t t_pulse_width_std,
                            uint8_t x_spread, uint8_t x_bias, uint8_t x_steps,
                            uint8_t x_mode, uint8_t x_range, uint8_t x_deja_mode,
                            uint8_t x_scale,
                            uint8_t y_spread, uint8_t y_bias, uint8_t y_steps,
                            uint8_t y_divider, uint8_t y_range,
                            uint8_t *gate_out, float *voltage_out);
void mi_marbles_process(const uint8_t *clock_flags, uint32_t n, uint8_t reset,
                        float t_rate, float t_bias, float t_jitter,
                        uint8_t t_model, uint8_t t_range, uint8_t t_deja_mode,
                        uint8_t t_length, float deja_vu_amount,
                        float t_pulse_width_mean, float t_pulse_width_std,
                        float x_spread, float x_bias, float x_steps,
                        uint8_t x_mode, uint8_t x_range, uint8_t x_deja_mode,
                        uint8_t x_scale,
                        float y_spread, float y_bias, float y_steps,
                        uint8_t y_divider, uint8_t y_range,
                        uint8_t *gate_out, float *voltage_out);
#ifdef __cplusplus
}
#endif
#endif
