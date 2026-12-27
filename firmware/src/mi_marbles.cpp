#include "mi_marbles.h"
#include <new>
#include <stdint.h>
#include <math.h>

#include "marbles/random/random_generator.h"
#include "marbles/random/random_stream.h"
#include "marbles/random/t_generator.h"
#include "marbles/random/x_y_generator.h"
#include "marbles/random/quantizer.h"

namespace {
alignas(marbles::RandomGenerator) uint8_t random_generator_storage[sizeof(marbles::RandomGenerator)] __attribute__((section(".pool")));
alignas(marbles::RandomStream) uint8_t random_stream_storage[sizeof(marbles::RandomStream)] __attribute__((section(".pool")));
alignas(marbles::TGenerator) uint8_t t_generator_storage[sizeof(marbles::TGenerator)] __attribute__((section(".pool")));
alignas(marbles::XYGenerator) uint8_t xy_generator_storage[sizeof(marbles::XYGenerator)] __attribute__((section(".pool")));

marbles::RandomGenerator* random_generator;
marbles::RandomStream* random_stream;
marbles::TGenerator* t_generator;
marbles::XYGenerator* xy_generator;

float ramp_external[MI_MARBLES_MAX_BLOCK] __attribute__((section(".pool")));
float ramp_master[MI_MARBLES_MAX_BLOCK] __attribute__((section(".pool")));
float ramp_slave_1[MI_MARBLES_MAX_BLOCK] __attribute__((section(".pool")));
float ramp_slave_2[MI_MARBLES_MAX_BLOCK] __attribute__((section(".pool")));
bool gate_buffer[MI_MARBLES_MAX_BLOCK * 2u] __attribute__((section(".pool")));
const marbles::Ratio y_divider_ratios[12] = {
    {1, 64}, {1, 48}, {1, 32}, {1, 24}, {1, 16}, {1, 12},
    {1, 8}, {1, 6}, {1, 4}, {1, 3}, {1, 2}, {1, 1}
};

}

extern "C" double fabs(double x) { return x < 0.0 ? -x : x; }
extern "C" float fabsf(float x) { return x < 0.0f ? -x : x; }
extern "C" float sqrtf(float x) {
    if (x <= 0.0f)
        return 0.0f;
    union { float f; uint32_t u; } v;
    v.f = x;
    v.u = (v.u >> 1) + 0x1fc00000u;
    float y = v.f;
    for (uint32_t i = 0; i < 5u; ++i)
        y = 0.5f * (y + x / y);
    return y;
}


extern "C" float mi_marbles_rate_from_normalized(float amount) {
    if (amount < 0.0f) amount = 0.0f;
    if (amount > 1.0f) amount = 1.0f;
    /* Original Marbles T RATE pot spans -60..+60 semitones, with 0 at noon. */
    return amount * 120.0f - 60.0f;
}

extern "C" float mi_marbles_deja_vu(float amount) {
    if (amount < 0.47f)
        amount *= 1.06382978723f;
    else if (amount > 0.53f)
        amount = 0.5f + (amount - 0.53f) * 1.06382978723f;
    else
        amount = 0.5f;
    if (amount < 0.0f) amount = 0.0f;
    if (amount > 1.0f) amount = 1.0f;
    return amount;
}

extern "C" int16_t mi_marbles_cv_to_bipolar(float voltage, uint8_t range) {
    float bipolar;
    if (range == 0u)          /* +2 V: 0..2 V -> -1..+1 */
        bipolar = voltage - 1.0f;
    else if (range == 1u)     /* +5 V: 0..5 V -> -1..+1 */
        bipolar = voltage * 0.4f - 1.0f;
    else                      /* +/-5 V: -5..+5 V -> -1..+1 */
        bipolar = voltage * 0.2f;
    if (bipolar < -1.0f) bipolar = -1.0f;
    if (bipolar > 1.0f) bipolar = 1.0f;
    bipolar *= 32767.0f;
    return static_cast<int16_t>(bipolar >= 0.0f ? bipolar + 0.5f : bipolar - 0.5f);
}

extern "C" void mi_marbles_init(uint32_t seed, uint32_t sample_rate) {
    random_generator = new (random_generator_storage) marbles::RandomGenerator();
    random_stream = new (random_stream_storage) marbles::RandomStream();
    t_generator = new (t_generator_storage) marbles::TGenerator();
    xy_generator = new (xy_generator_storage) marbles::XYGenerator();

    random_generator->Init(seed ? seed : 1u);
    random_stream->Init(random_generator);
    t_generator->Init(random_stream, static_cast<float>(sample_rate));
    xy_generator->Init(random_stream, static_cast<float>(sample_rate));

    /* Match the six factory scales stored by the original Marbles Settings.
     * The FM-1 has no CV scale-recorder input, but all six stock presets remain selectable. */
    static const uint8_t degree_count[6] = {12u, 12u, 12u, 7u, 12u, 12u};
    static const float degree_voltage[6][12] = {
        {0.0000f,0.0833f,0.1667f,0.2500f,0.3333f,0.4167f,0.5000f,0.5833f,0.6667f,0.7500f,0.8333f,0.9167f},
        {0.0000f,0.0833f,0.1667f,0.2500f,0.3333f,0.4167f,0.5000f,0.5833f,0.6667f,0.7500f,0.8333f,0.9167f},
        {0.0000f,0.0833f,0.1667f,0.2500f,0.3333f,0.4167f,0.5000f,0.5833f,0.6667f,0.7500f,0.8333f,0.9167f},
        {0.0000f,0.1275f,0.2625f,0.4600f,0.5883f,0.7067f,0.8817f,0.0f,0.0f,0.0f,0.0f,0.0f},
        {0.0000f,0.0752f,0.1699f,0.2630f,0.3219f,0.4150f,0.4918f,0.5850f,0.6601f,0.7549f,0.8479f,0.9069f},
        {0.0000f,0.0752f,0.1699f,0.2630f,0.3219f,0.4150f,0.4918f,0.5850f,0.6601f,0.7549f,0.8479f,0.9069f}
    };
    static const uint8_t degree_weight[6][12] = {
        {255u,16u,96u,24u,128u,64u,8u,192u,16u,96u,24u,128u},
        {255u,16u,96u,128u,8u,64u,4u,192u,96u,16u,128u,16u},
        {255u,4u,96u,4u,4u,140u,4u,192u,4u,96u,4u,4u},
        {255u,128u,32u,8u,192u,64u,16u,0u,0u,0u,0u,0u},
        {255u,128u,4u,4u,128u,64u,4u,192u,64u,4u,4u,64u},
        {255u,4u,128u,64u,4u,128u,4u,192u,4u,64u,128u,4u}
    };
    for (int channel = 0; channel < 4; ++channel) {
        for (int index = 0; index < 6; ++index) {
            marbles::Scale scale;
            scale.base_interval = 1.0f;
            scale.num_degrees = degree_count[index];
            for (int degree = 0; degree < 16; ++degree) {
                scale.degree[degree].voltage = degree < degree_count[index] ? degree_voltage[index][degree] : 0.0f;
                scale.degree[degree].weight = degree < degree_count[index] ? degree_weight[index][degree] : 0u;
            }
            xy_generator->LoadScale(channel, index, scale);
        }
    }
}

static float mi_marbles_normalize(uint8_t value) {
    return static_cast<float>(value) * (1.0f / 127.0f);
}

static uint8_t mi_marbles_denormalize(float value) {
    if (value <= 0.0f) return 0u;
    if (value >= 1.0f) return 127u;
    return static_cast<uint8_t>(value * 127.0f + 0.5f);
}

extern "C" void mi_marbles_process_raw(const uint8_t *clock_flags, uint32_t n, uint8_t reset,
                                       uint8_t t_rate, uint8_t t_bias, uint8_t t_jitter,
                                       uint8_t t_model, uint8_t t_range, uint8_t t_deja_mode,
                                       uint8_t t_length, uint8_t deja_vu_amount,
                                       uint8_t t_pulse_width_mean, uint8_t t_pulse_width_std,
                                       uint8_t x_spread, uint8_t x_bias, uint8_t x_steps,
                                       uint8_t x_mode, uint8_t x_range, uint8_t x_deja_mode,
                                       uint8_t x_scale,
                                       uint8_t y_spread, uint8_t y_bias, uint8_t y_steps,
                                       uint8_t y_divider, uint8_t y_range,
                                       uint8_t *gate_out, float *voltage_out) {
    if (!t_generator || !xy_generator || !clock_flags || !gate_out || !voltage_out ||
        n == 0u || n > MI_MARBLES_MAX_BLOCK)
        return;

    t_generator->set_model(static_cast<marbles::TGeneratorModel>(t_model <= 6u ? t_model : 0u));
    t_generator->set_range(static_cast<marbles::TGeneratorRange>(t_range <= marbles::T_GENERATOR_RANGE_4X ? t_range : marbles::T_GENERATOR_RANGE_1X));
    t_generator->set_rate(mi_marbles_rate_from_normalized(mi_marbles_normalize(t_rate)));
    t_generator->set_bias(mi_marbles_normalize(t_bias));
    t_generator->set_jitter(mi_marbles_normalize(t_jitter));
    float deja_vu = mi_marbles_deja_vu(mi_marbles_normalize(deja_vu_amount));
    t_generator->set_deja_vu(t_deja_mode == 2u ? 0.5f : (t_deja_mode == 1u ? deja_vu : 0.0f));
    t_generator->set_length(t_length < 1u ? 1 : t_length > 16u ? 16 : t_length);
    t_generator->set_pulse_width_mean(mi_marbles_normalize(t_pulse_width_mean));
    t_generator->set_pulse_width_std(mi_marbles_normalize(t_pulse_width_std));

    marbles::GroupSettings x;
    x.control_mode = static_cast<marbles::ControlMode>(x_mode <= 2u ? x_mode : 0u);
    x.voltage_range = static_cast<marbles::VoltageRange>(x_range <= 2u ? x_range : 2u);
    x.register_mode = false;
    x.register_value = 0.0f;
    x.spread = mi_marbles_normalize(x_spread);
    x.bias = mi_marbles_normalize(x_bias);
    x.steps = mi_marbles_normalize(x_steps);
    x.deja_vu = x_deja_mode == 2u ? 0.5f : (x_deja_mode == 1u ? deja_vu : 0.0f);
    x.scale_index = x_scale <= 5u ? x_scale : 0u;
    x.length = t_length < 1u ? 1 : t_length > 16u ? 16 : t_length;
    x.ratio.p = 1;
    x.ratio.q = 1;

    marbles::GroupSettings y;
    y.control_mode = marbles::CONTROL_MODE_IDENTICAL;
    y.voltage_range = static_cast<marbles::VoltageRange>(y_range <= 2u ? y_range : 2u);
    y.register_mode = false;
    y.register_value = 0.0f;
    y.spread = mi_marbles_normalize(y_spread);
    y.bias = mi_marbles_normalize(y_bias);
    y.steps = mi_marbles_normalize(y_steps);
    y.deja_vu = 0.0f;
    y.scale_index = x.scale_index;
    y.length = 1;
    y.ratio = y_divider_ratios[y_divider <= 11u ? y_divider : 6u];

    marbles::Ramps ramps = {
        ramp_external,
        ramp_master,
        {ramp_slave_1, ramp_slave_2}
    };
    /* T's ramp extractor can detect a stopped/restarted clock and raise reset
     * while processing this block. Pass the same flag into XY so both halves
     * of Marbles resynchronize on that edge, as they do in the original module. */
    bool reset_all = reset != 0u;
    const stmlib::GateFlags* clock = reinterpret_cast<const stmlib::GateFlags*>(clock_flags);
    t_generator->Process(true, &reset_all, clock, ramps, gate_buffer, n);
    for (uint32_t i = 0; i < n * 2u; ++i)
        gate_out[i] = gate_buffer[i] ? 1u : 0u;
    xy_generator->Process(marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3, x, y,
                          &reset_all, clock, ramps, voltage_out, n);
}

/* The FM-1 IRQ uses integer 7-bit controls. Convert them here, in the C++
 * Marbles translation unit, so the C IRQ does not pull in soft-float helpers. */
static float mi_marbles_u7_to_unit(uint8_t value) {
    return static_cast<float>(value) * (1.0f / 127.0f);
}

extern "C" void mi_marbles_process_u7(const uint8_t *clock_flags, uint32_t n, uint8_t reset,
                                      uint8_t t_rate, uint8_t t_bias, uint8_t t_jitter,
                                      uint8_t t_model, uint8_t t_range, uint8_t t_deja_mode,
                                      uint8_t t_length, uint8_t deja_vu,
                                      uint8_t t_pulse_width_mean, uint8_t t_pulse_width_std,
                                      uint8_t x_spread, uint8_t x_bias, uint8_t x_steps,
                                      uint8_t x_mode, uint8_t x_range, uint8_t x_deja_mode,
                                      uint8_t x_scale,
                                      uint8_t y_spread, uint8_t y_bias, uint8_t y_steps,
                                      uint8_t y_divider, uint8_t y_range,
                                      uint8_t *gate_out, float *voltage_out) {
    mi_marbles_process(clock_flags, n, reset,
                       mi_marbles_u7_to_unit(t_rate),
                       mi_marbles_u7_to_unit(t_bias),
                       mi_marbles_u7_to_unit(t_jitter),
                       t_model, t_range, t_deja_mode, t_length,
                       mi_marbles_deja_vu(mi_marbles_u7_to_unit(deja_vu)),
                       mi_marbles_u7_to_unit(t_pulse_width_mean),
                       mi_marbles_u7_to_unit(t_pulse_width_std),
                       mi_marbles_u7_to_unit(x_spread),
                       mi_marbles_u7_to_unit(x_bias),
                       mi_marbles_u7_to_unit(x_steps),
                       x_mode, x_range, x_deja_mode, x_scale,
                       mi_marbles_u7_to_unit(y_spread),
                       mi_marbles_u7_to_unit(y_bias),
                       mi_marbles_u7_to_unit(y_steps),
                       y_divider, y_range, gate_out, voltage_out);
}


extern "C" void mi_marbles_process(const uint8_t *clock_flags, uint32_t n, uint8_t reset,
                                   float t_rate, float t_bias, float t_jitter,
                                   uint8_t t_model, uint8_t t_range, uint8_t t_deja_mode,
                                   uint8_t t_length, float deja_vu_amount,
                                   float t_pulse_width_mean, float t_pulse_width_std,
                                   float x_spread, float x_bias, float x_steps,
                                   uint8_t x_mode, uint8_t x_range, uint8_t x_deja_mode,
                                   uint8_t x_scale,
                                   float y_spread, float y_bias, float y_steps,
                                   uint8_t y_divider, uint8_t y_range,
                                   uint8_t *gate_out, float *voltage_out) {
    mi_marbles_process_raw(clock_flags, n, reset,
        mi_marbles_denormalize(t_rate), mi_marbles_denormalize(t_bias), mi_marbles_denormalize(t_jitter),
        t_model, t_range, t_deja_mode, t_length, mi_marbles_denormalize(deja_vu_amount),
        mi_marbles_denormalize(t_pulse_width_mean), mi_marbles_denormalize(t_pulse_width_std),
        mi_marbles_denormalize(x_spread), mi_marbles_denormalize(x_bias), mi_marbles_denormalize(x_steps),
        x_mode, x_range, x_deja_mode, x_scale,
        mi_marbles_denormalize(y_spread), mi_marbles_denormalize(y_bias), mi_marbles_denormalize(y_steps),
        y_divider, y_range, gate_out, voltage_out);
}
