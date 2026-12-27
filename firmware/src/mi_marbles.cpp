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

extern "C" double fabs(double x) {
    union { double d; uint64_t u; } bits;
    bits.d = x;
    bits.u &= 0x7FFFFFFFFFFFFFFFULL;
    return bits.d;
}
extern "C" float fabsf(float x) {
    union { float f; uint32_t u; } bits;
    bits.f = x;
    bits.u &= 0x7FFFFFFFu;
    return bits.f;
}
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


/* The FM-1 target has no soft-float comparison/multiply runtime. Convert
 * normalized CV controls to Q16.16 through IEEE-754 bits, do the small
 * parameter transforms as integer arithmetic, then construct the float bits. */
static int32_t mi_marbles_float_to_q16(float value) {
    union { float f; uint32_t u; } bits;
    uint32_t exponent, mantissa, shift;
    int32_t result;
    bits.f = value;
    exponent = (bits.u >> 23) & 0xFFu;
    if (exponent == 0u) return 0;
    if (exponent == 0xFFu || exponent >= 131u)
        result = 16 * 65536;
    else {
        mantissa = (bits.u & 0x7FFFFFu) | 0x800000u;
        shift = 134u - exponent;
        result = shift >= 32u ? 0 :
                 (int32_t)((mantissa + (1u << (shift - 1u))) >> shift);
    }
    return (bits.u & 0x80000000u) ? -result : result;
}

static float mi_marbles_q16_to_float(int32_t value) {
    union { float f; uint32_t u; } bits;
    uint32_t magnitude, msb = 0u, significand;
    if (!value) {
        bits.u = 0u;
        return bits.f;
    }
    magnitude = value < 0 ? (uint32_t)-value : (uint32_t)value;
    while (magnitude >> (msb + 1u)) ++msb;
    significand = magnitude << (23u - msb);
    bits.u = (value < 0 ? 0x80000000u : 0u) |
             ((msb + 111u) << 23) | (significand & 0x7FFFFFu);
    return bits.f;
}

extern "C" float mi_marbles_rate_from_normalized(float amount) {
    int32_t q16 = mi_marbles_float_to_q16(amount);
    if (q16 < 0) q16 = 0;
    if (q16 > 65536) q16 = 65536;
    /* Original Marbles T RATE pot spans -60..+60 semitones, with 0 at noon. */
    return mi_marbles_q16_to_float(q16 * 120 - 60 * 65536);
}

extern "C" float mi_marbles_deja_vu(float amount) {
    int32_t q16 = mi_marbles_float_to_q16(amount);
    int32_t result;
    if (q16 < 0) q16 = 0;
    if (q16 > 65536) q16 = 65536;
    if (q16 < 30802)
        result = (q16 * 17430 + 8192) >> 14;
    else if (q16 > 34734)
        result = 32768 + ((q16 - 34734) * 17430 + 8192) / 16384;
    else
        result = 32768;
    if (result < 0) result = 0;
    if (result > 65536) result = 65536;
    return mi_marbles_q16_to_float(result);
}

extern "C" int16_t mi_marbles_cv_to_bipolar(float voltage, uint8_t range) {
    int32_t q16 = mi_marbles_float_to_q16(voltage);
    int32_t bipolar_q16;
    int32_t scaled, result;
    if (range == 0u)          /* +2 V: 0..2 V -> -1..+1 */
        bipolar_q16 = q16 - 65536;
    else if (range == 1u)     /* +5 V: 0..5 V -> -1..+1 */
        bipolar_q16 = (q16 * 2 + 2) / 5 - 65536;
    else                      /* +/-5 V: -5..+5 V -> -1..+1 */
        bipolar_q16 = q16 >= 0 ? (q16 + 2) / 5 : -(((-q16) + 2) / 5);
    if (bipolar_q16 < -65536) bipolar_q16 = -65536;
    if (bipolar_q16 > 65536) bipolar_q16 = 65536;
    scaled = bipolar_q16 * 32767;
    result = scaled >= 0 ? (scaled + 32768) >> 16 :
                           -(((-scaled) + 32768) >> 16);
    return (int16_t)result;
}

extern "C" void mi_marbles_init(uint32_t seed, uint32_t sample_rate) {
    random_generator = new (random_generator_storage) marbles::RandomGenerator();
    random_stream = new (random_stream_storage) marbles::RandomStream();
    t_generator = new (t_generator_storage) marbles::TGenerator();
    xy_generator = new (xy_generator_storage) marbles::XYGenerator();

    random_generator->Init(seed ? seed : 1u);
    random_stream->Init(random_generator);
    /* FM-1 runs at 44.1 kHz by default and can also expose 48 kHz USB audio.
     * Select a float constant so the soft-float target needs no uint32->float helper. */
    const float marbles_sample_rate = sample_rate >= 47000u ? 48000.0f : 44100.0f;
    t_generator->Init(random_stream, marbles_sample_rate);
    xy_generator->Init(random_stream, marbles_sample_rate);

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

static const float mi_marbles_rate_u7[128] = {
    -60.0000000f, -59.0551186f, -58.1102371f, -57.1653557f,
    -56.2204742f, -55.2755890f, -54.3307076f, -53.3858261f,
    -52.4409447f, -51.4960632f, -50.5511818f, -49.6063004f,
    -48.6614151f, -47.7165375f, -46.7716522f, -45.8267708f,
    -44.8818893f, -43.9370079f, -42.9921265f, -42.0472412f,
    -41.1023636f, -40.1574783f, -39.2125969f, -38.2677155f,
    -37.3228340f, -36.3779526f, -35.4330711f, -34.4881897f,
    -33.5433044f, -32.5984268f, -31.6535416f, -30.7086601f,
    -29.7637787f, -28.8188972f, -27.8740158f, -26.9291344f,
    -25.9842529f, -25.0393677f, -24.0944862f, -23.1496048f,
    -22.2047234f, -21.2598419f, -20.3149605f, -19.3700790f,
    -18.4251938f, -17.4803123f, -16.5354309f, -15.5905495f,
    -14.6456680f, -13.7007866f, -12.7559052f, -11.8110237f,
    -10.8661423f, -9.92125702f, -8.97637558f, -8.03149414f,
    -7.08661270f, -6.14173126f, -5.19684982f, -4.25196838f,
    -3.30708313f, -2.36220551f, -1.41732025f, -0.472442627f,
    0.472442627f, 1.41732025f, 2.36220551f, 3.30708313f,
    4.25196838f, 5.19684601f, 6.14173126f, 7.08660889f,
    8.03149414f, 8.97637939f, 9.92126465f, 10.8661423f,
    11.8110275f, 12.7559052f, 13.7007904f, 14.6456680f,
    15.5905533f, 16.5354309f, 17.4803162f, 18.4251938f,
    19.3700790f, 20.3149567f, 21.2598419f, 22.2047195f,
    23.1496124f, 24.0944901f, 25.0393753f, 25.9842529f,
    26.9291382f, 27.8740158f, 28.8189011f, 29.7637787f,
    30.7086639f, 31.6535416f, 32.5984268f, 33.5433044f,
    34.4881897f, 35.4330673f, 36.3779526f, 37.3228302f,
    38.2677155f, 39.2126007f, 40.1574860f, 41.1023636f,
    42.0472488f, 42.9921265f, 43.9370117f, 44.8818893f,
    45.8267746f, 46.7716522f, 47.7165375f, 48.6614151f,
    49.6063004f, 50.5511780f, 51.4960632f, 52.4409409f,
    53.3858337f, 54.3307114f, 55.2755890f, 56.2204742f,
    57.1653595f, 58.1102371f, 59.0551147f, 60.0000000f
};

static float mi_marbles_rate_from_u7(uint8_t value) {
    return mi_marbles_rate_u7[value & 0x7Fu];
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
    t_generator->set_rate(mi_marbles_rate_from_u7(t_rate));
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

/* The FM-1 IRQ already stores every Marbles control as a 7-bit value.
 * Normalize only inside this C++ wrapper; keep the audio ISR integer-only. */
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
    mi_marbles_process_raw(clock_flags, n, reset,
        t_rate, t_bias, t_jitter, t_model, t_range, t_deja_mode, t_length, deja_vu,
        t_pulse_width_mean, t_pulse_width_std, x_spread, x_bias, x_steps,
        x_mode, x_range, x_deja_mode, x_scale,
        y_spread, y_bias, y_steps, y_divider, y_range, gate_out, voltage_out);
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
