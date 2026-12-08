#include "dsp_chain.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));  \
            g_failures++;                                                      \
        }                                                                      \
    } while (0)

static void test_dsp_math(void) {
    union {
        uint32_t u;
        float f;
    } nan_v, inf_v, sub_v;
    nan_v.u = 0x7FC00000u;
    inf_v.u = 0x7F800000u;
    sub_v.u = 0x00000001u;

    CHECK(dsp_sanitize(nan_v.f) == 0.0f, "sanitize NaN");
    CHECK(dsp_sanitize(inf_v.f) == 0.0f, "sanitize Inf");
    CHECK(dsp_sanitize(sub_v.f) == 0.0f, "sanitize subnormal");
    CHECK(fabsf(dsp_db_to_lin(0.0f) - 1.0f) < 1e-4f, "0 dB == 1.0");
    CHECK(fabsf(dsp_db_to_lin(-6.0206f) - 0.5f) < 1e-3f, "-6 dB ~= 0.5");
    CHECK(fabsf(dsp_lin_to_db(0.5f) - (-6.0206f)) < 0.05f, "lin_to_db(0.5)");
    CHECK(fabsf(dsp_sinf(1.57079633f) - 1.0f) < 1e-4f, "sin(pi/2) ~= 1.0");
    CHECK(fabsf(dsp_cosf(0.0f) - 1.0f) < 1e-4f, "cos(0) ~= 1.0");
    CHECK(fabsf(dsp_sqrtf(9.0f) - 3.0f) < 1e-4f, "sqrt(9) == 3");
}

static void test_passthrough(void) {
    DspChain chain;
    float buf[DSP_BLOCK_SIZE];
    float orig[DSP_BLOCK_SIZE];
    uint32_t i;

    dsp_chain_init(&chain);
    for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
        buf[i] = 0.25f * dsp_sinf(DSP_TWO_PI * 55.0f * ((float)i / DSP_SAMPLE_RATE));
        orig[i] = buf[i];
    }
    dsp_chain_process(&chain, buf, DSP_BLOCK_SIZE);
    for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
        CHECK(fabsf(buf[i] - orig[i]) < 1e-6f, "passthrough bit-identical");
    }
}

static void test_chain_16_and_split_ab(void) {
    DspChain chain;
    float buf[DSP_BLOCK_SIZE];
    float orig[DSP_BLOCK_SIZE];
    uint32_t i;

    /* 16 serial gain slots: (1.05)^16 ~= 2.1828746, then test split A/B unity */
    dsp_chain_init(&chain);
    for (i = 0; i < DSP_MAX_SLOTS; ++i) {
        chain.slots[i].type = DSP_SLOT_GAIN_EQ;
        dsp_gain_eq_init(&chain.slots[i].params.gain_eq, 1.02f, false, 1000.0f);
    }
    for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
        buf[i] = 0.25f * dsp_sinf(DSP_TWO_PI * 55.0f * ((float)i / DSP_SAMPLE_RATE));
        orig[i] = buf[i];
    }
    dsp_chain_process(&chain, buf, DSP_BLOCK_SIZE);
    CHECK(fabsf(buf[16] - orig[16] * powf(1.02f, 16.0f)) < 1e-5f, "16 serial slots gain");

    /* Parallel A/B identical branches -> unity */
    dsp_chain_init(&chain);
    chain.slots[0].type = DSP_SLOT_SPLIT;
    chain.slots[1].type = DSP_SLOT_GAIN_EQ;
    dsp_gain_eq_init(&chain.slots[1].params.gain_eq, 1.0f, false, 1000.0f);
    chain.slots[2].type = DSP_SLOT_BRANCH_B;
    chain.slots[3].type = DSP_SLOT_GAIN_EQ;
    dsp_gain_eq_init(&chain.slots[3].params.gain_eq, 1.0f, false, 1000.0f);
    chain.slots[4].type = DSP_SLOT_MERGE;
    chain.slots[4].params.merge.mix_b = 0.5f;
    chain.slots[4].params.merge.invert_phase_b = 0u;
    memcpy(buf, orig, sizeof(buf));
    dsp_chain_process(&chain, buf, DSP_BLOCK_SIZE);
    for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
        CHECK(fabsf(buf[i] - orig[i]) < 1e-6f, "parallel A/B unity sum");
    }

    /* Phase cancellation: invert_phase_b = 1 with mix_b = 0.5 */
    chain.slots[4].params.merge.invert_phase_b = 1u;
    memcpy(buf, orig, sizeof(buf));
    dsp_chain_process(&chain, buf, DSP_BLOCK_SIZE);
    for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
        CHECK(fabsf(buf[i]) < 1e-6f, "parallel A/B phase cancellation");
    }
}

int main(void) {
    test_dsp_math();
    test_passthrough();
    test_chain_16_and_split_ab();
    if (g_failures > 0) {
        fprintf(stderr, "Tests failed: %d\n", g_failures);
        return 1;
    }
    printf("All core-dsp unit tests passed.\n");
    return 0;
}
