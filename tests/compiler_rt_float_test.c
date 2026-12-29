#include <stdint.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>

float __floatsisf(int32_t value);
float __floatunsisf(uint32_t value);

static uint32_t bits(float value) {
    uint32_t out;
    memcpy(&out, &value, sizeof out);
    return out;
}

static uint32_t rng = 0x6d2b79f5u;
static uint32_t next_u32(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

int main(void) {
    static const int32_t signed_cases[] = {
        0, 1, -1, 2, -2, 3, -3, 127, -127, 255, -255,
        65535, -65535, 16777215, 16777216, 16777217,
        -16777215, -16777216, -16777217, INT_MAX, INT_MIN
    };
    for (unsigned i = 0; i < sizeof signed_cases / sizeof signed_cases[0]; ++i) {
        volatile int32_t v = signed_cases[i];
        if (bits(__floatsisf(v)) != bits((float)v)) {
            fprintf(stderr, "__floatsisf mismatch for %ld\n", (long)v);
            return 1;
        }
    }
    for (unsigned i = 0; i < 200000; ++i) {
        volatile uint32_t u = next_u32();
        volatile int32_t s = (int32_t)u;
        if (bits(__floatunsisf(u)) != bits((float)u)) {
            fprintf(stderr, "__floatunsisf mismatch at %lu\n", (unsigned long)u);
            return 1;
        }
        if (bits(__floatsisf(s)) != bits((float)s)) {
            fprintf(stderr, "__floatsisf mismatch at %ld\n", (long)s);
            return 1;
        }
    }
    puts("compiler-rt integer/float conversions: edge cases and 200000 randomized pairs ok");
    return 0;
}
