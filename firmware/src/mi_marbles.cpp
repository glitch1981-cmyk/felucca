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
alignas(marbles::RandomGenerator) uint8_t random_generator_storage[sizeof(marbles::RandomGenerator)];
alignas(marbles::RandomStream) uint8_t random_stream_storage[sizeof(marbles::RandomStream)];
alignas(marbles::TGenerator) uint8_t t_generator_storage[sizeof(marbles::TGenerator)];
alignas(marbles::XYGenerator) uint8_t xy_generator_storage[sizeof(marbles::XYGenerator)];

marbles::RandomGenerator* random_generator;
marbles::RandomStream* random_stream;
marbles::TGenerator* t_generator;
marbles::XYGenerator* xy_generator;

float ramp_external[MI_MARBLES_MAX_BLOCK];
float ramp_master[MI_MARBLES_MAX_BLOCK];
float ramp_slave_1[MI_MARBLES_MAX_BLOCK];
float ramp_slave_2[MI_MARBLES_MAX_BLOCK];
bool gate_buffer[MI_MARBLES_MAX_BLOCK * 2u];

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

extern "C" void mi_marbles_init(uint32_t seed, uint32_t sample_rate) {
    random_generator = new (random_generator_storage) marbles::RandomGenerator();
    random_stream = new (random_stream_storage) marbles::RandomStream();
    t_generator = new (t_generator_storage) marbles::TGenerator();
    xy_generator = new (xy_generator_storage) marbles::XYGenerator();

    random_generator->Init(seed ? seed : 1u);
    random_stream->Init(random_generator);
    t_generator->Init(random_stream, static_cast<float>(sample_rate));
    xy_generator->Init(random_stream, static_cast<float>(sample_rate));

    marbles::Scale major;
    major.InitMajor();
    marbles::Scale tenth;
    tenth.InitTenth();
    /* Original MI quantizer supports multiple scale slots per output channel.
     * Keep both factory scales resident and select them per X/Y group. */
    for (int channel = 0; channel < 4; ++channel) {
        xy_generator->LoadScale(channel, 0, major);
        xy_generator->LoadScale(channel, 1, tenth);
    }
}

extern "C" void mi_marbles_process(const uint8_t *clock_flags, uint32_t n, uint8_t reset,
                                   float t_rate, float t_bias, float t_jitter,
                                   uint8_t t_model, uint8_t t_range, float t_deja_vu,
                                   uint8_t t_length, float t_pulse_width_mean, float t_pulse_width_std,
                                   float x_spread, float x_bias, float x_steps,
                                   uint8_t x_mode, uint8_t x_range, float x_deja_vu,
                                   uint8_t x_length, uint8_t x_scale,
                                   float y_spread, float y_bias, float y_steps,
                                   uint8_t y_mode, uint8_t y_range, float y_deja_vu,
                                   uint8_t y_length, uint8_t y_scale,
                                   uint8_t *gate_out, float *voltage_out) {
    if (!t_generator || !xy_generator || !clock_flags || !gate_out || !voltage_out ||
        n == 0u || n > MI_MARBLES_MAX_BLOCK)
        return;

    t_generator->set_model(static_cast<marbles::TGeneratorModel>(t_model <= marbles::T_GENERATOR_MODEL_MARKOV ? t_model : 0u));
    t_generator->set_range(static_cast<marbles::TGeneratorRange>(t_range <= marbles::T_GENERATOR_RANGE_4X ? t_range : marbles::T_GENERATOR_RANGE_1X));
    /* The original TGenerator rate control is 0..96; the FM-1 page stores 0..127. */
    t_generator->set_rate(t_rate * 96.0f);
    t_generator->set_bias(t_bias);
    t_generator->set_jitter(t_jitter);
    t_generator->set_deja_vu(t_deja_vu);
    t_generator->set_length(t_length < 1u ? 1 : t_length > 16u ? 16 : t_length);
    t_generator->set_pulse_width_mean(t_pulse_width_mean);
    t_generator->set_pulse_width_std(t_pulse_width_std);

    marbles::GroupSettings x;
    x.control_mode = static_cast<marbles::ControlMode>(x_mode <= 2u ? x_mode : 0u);
    x.voltage_range = static_cast<marbles::VoltageRange>(x_range <= 2u ? x_range : 2u);
    x.register_mode = false;
    x.register_value = 0.0f;
    x.spread = x_spread;
    x.bias = x_bias;
    x.steps = x_steps;
    x.deja_vu = x_deja_vu;
    x.scale_index = x_scale <= 1u ? x_scale : 0u;
    x.length = x_length < 1u ? 1 : x_length > 16u ? 16 : x_length;
    x.ratio.p = 1;
    x.ratio.q = 1;

    marbles::GroupSettings y;
    y.control_mode = static_cast<marbles::ControlMode>(y_mode <= 2u ? y_mode : 0u);
    y.voltage_range = static_cast<marbles::VoltageRange>(y_range <= 2u ? y_range : 2u);
    y.register_mode = false;
    y.register_value = 0.0f;
    y.spread = y_spread;
    y.bias = y_bias;
    y.steps = y_steps;
    y.deja_vu = y_deja_vu;
    y.scale_index = y_scale <= 1u ? y_scale : 0u;
    y.length = y_length < 1u ? 1 : y_length > 16u ? 16 : y_length;
    y.ratio.p = 1;
    y.ratio.q = 1;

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
