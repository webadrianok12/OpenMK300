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

static void test_noise_gate(void) {
    DspNoiseGate gate;
    float buf[DSP_BLOCK_SIZE];
    uint32_t i;
    uint32_t blk;
    float max_step = 0.0f;
    float prev_gain;

    dsp_gate_init(&gate, -30.0f, -40.0f, 2.0f, 30.0f, 50.0f, -60.0f);

    /* 1. Low noise (-54 dBFS) stays closed */
    for (blk = 0; blk < 10; ++blk) {
        for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = 0.002f * ((i & 1u) ? 1.0f : -1.0f);
        }
        dsp_gate_process(&gate, buf, DSP_BLOCK_SIZE);
    }
    CHECK(gate.state == DSP_GATE_CLOSED, "gate stays closed on -54 dBFS noise");
    CHECK(fabsf(buf[DSP_BLOCK_SIZE - 1]) < 0.0001f, "gate attenuates noise floor");

    /* 2. Mid signal (-35 dBFS) stays closed due to hysteresis (< -30 dB open) */
    for (blk = 0; blk < 10; ++blk) {
        for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = 0.0178f;
        }
        dsp_gate_process(&gate, buf, DSP_BLOCK_SIZE);
    }
    CHECK(gate.state == DSP_GATE_CLOSED, "gate hysteresis keeps closed below open_db");

    /* 3. Loud signal (-12 dBFS) opens smoothly without clicks */
    prev_gain = gate.gain;
    for (blk = 0; blk < 12; ++blk) {
        for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = 0.25f;
        }
        dsp_gate_process(&gate, buf, DSP_BLOCK_SIZE);
        if (fabsf(gate.gain - prev_gain) > max_step) {
            max_step = fabsf(gate.gain - prev_gain);
        }
        prev_gain = gate.gain;
    }
    CHECK(gate.state == DSP_GATE_OPEN, "gate opens on loud note");
    CHECK(gate.gain > 0.9f, "gate gain approaches unity when open");
    CHECK(max_step < 0.7f, "gate attack ramp is smooth across blocks");

    /* 4. Mid signal (-35 dBFS) stays open due to hysteresis (> -40 dB close) */
    for (blk = 0; blk < 15; ++blk) {
        for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = 0.0178f;
        }
        dsp_gate_process(&gate, buf, DSP_BLOCK_SIZE);
    }
    CHECK(gate.state == DSP_GATE_OPEN, "gate hysteresis keeps open above close_db");

    /* 5. Silence enters HOLD for hold_samples before closing */
    {
        uint32_t hold_samples_seen = 0u;
        for (blk = 0; blk < 80; ++blk) {
            for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
                float s = 0.0f;
                dsp_gate_process(&gate, &s, 1u);
                if (gate.state == DSP_GATE_HOLD) {
                    hold_samples_seen++;
                }
            }
        }
        CHECK(hold_samples_seen >= gate.hold_samples, "gate holds for full hold_ms before closing");
        CHECK(gate.state == DSP_GATE_CLOSED, "gate closes after hold expires");
    }
}

static void test_compressor(void) {
    DspCompressor comp;
    float dry[4096];
    float wet[4096];
    uint32_t i;
    float sum_sq_dry = 0.0f;
    float sum_sq_wet = 0.0f;
    float peak_dry = 0.0f;
    float peak_wet = 0.0f;
    float crest_dry;
    float crest_wet;

    /* Pluck-like 6ms attack burst followed by sustain at 82.4 Hz (E2) */
    for (i = 0; i < 4096u; ++i) {
        float atk = (i < 288u) ? ((float)i / 288.0f) : 1.0f;
        float amp = (i < 800u) ? (0.8f * atk) : 0.2f;
        dry[i] = amp * dsp_sinf(DSP_TWO_PI * 82.4f * ((float)i / DSP_SAMPLE_RATE));
        wet[i] = dry[i];
        if (fabsf(dry[i]) > peak_dry) {
            peak_dry = fabsf(dry[i]);
        }
        sum_sq_dry += dry[i] * dry[i];
    }

    dsp_comp_init(&comp, -24.0f, 4.0f, 0.5f, 80.0f, 4.0f, 65.0f, 1.0f);
    for (i = 0; i < 4096u; i += DSP_BLOCK_SIZE) {
        dsp_comp_process(&comp, wet + i, DSP_BLOCK_SIZE);
    }
    for (i = 0; i < 4096u; ++i) {
        if (fabsf(wet[i]) > peak_wet) {
            peak_wet = fabsf(wet[i]);
        }
        sum_sq_wet += wet[i] * wet[i];
    }

    crest_dry = peak_dry / dsp_sqrtf(sum_sq_dry / 4096.0f);
    crest_wet = peak_wet / dsp_sqrtf(sum_sq_wet / 4096.0f);
    CHECK(crest_wet < crest_dry, "compressor reduces crest factor");
    CHECK(peak_wet <= 0.99f, "compressor output below clipping");

    /* Check sidechain HPF preserves sub-bass 41.2 Hz better than non-HPF */
    {
        DspCompressor comp_no_sc;
        float b1[1024];
        float b2[1024];
        float rms1 = 0.0f;
        float rms2 = 0.0f;
        dsp_comp_init(&comp, -20.0f, 6.0f, 2.0f, 50.0f, 0.0f, 100.0f, 1.0f);
        dsp_comp_init(&comp_no_sc, -20.0f, 6.0f, 2.0f, 50.0f, 0.0f, 0.0f, 1.0f);
        for (i = 0; i < 1024u; ++i) {
            float s = 0.5f * dsp_sinf(DSP_TWO_PI * 41.2f * ((float)i / DSP_SAMPLE_RATE));
            b1[i] = s;
            b2[i] = s;
        }
        dsp_comp_process(&comp, b1, 1024u);
        dsp_comp_process(&comp_no_sc, b2, 1024u);
        for (i = 512u; i < 1024u; ++i) {
            rms1 += b1[i] * b1[i];
            rms2 += b2[i] * b2[i];
        }
        CHECK(rms1 > rms2, "sidechain HPF preserves sub-bass energy");
    }
}

static float count_rising_zc_hz(const float *sig, uint32_t start, uint32_t end) {
    uint32_t i;
    uint32_t crossings = 0u;
    uint32_t first_idx = 0u;
    uint32_t last_idx = 0u;
    for (i = start + 1u; i < end; ++i) {
        if (sig[i - 1u] <= 0.0f && sig[i] > 0.0f) {
            if (crossings == 0u) {
                first_idx = i;
            }
            last_idx = i;
            crossings++;
        }
    }
    if (crossings < 2u || last_idx <= first_idx) {
        return 0.0f;
    }
    return ((float)(crossings - 1u) * DSP_SAMPLE_RATE) / (float)(last_idx - first_idx);
}

static void test_sub_octaver(void) {
    DspSubOctaver oct;
    float buf[DSP_BLOCK_SIZE];
    float out_all[48000];
    uint32_t i;
    float f0_sub1_a1;
    float f0_sub1_e1;
    float f0_sub2_a1;
    float peak = 0.0f;

    /* 1. 55 Hz (A1) with harmonics -> Sub -1 (~27.5 Hz) */
    dsp_octaver_init(&oct, 0.0f, 1.0f, 0.0f, 280.0f);
    for (i = 0; i < 48000u; i += DSP_BLOCK_SIZE) {
        uint32_t k;
        for (k = 0; k < DSP_BLOCK_SIZE; ++k) {
            float t = (float)(i + k) / DSP_SAMPLE_RATE;
            buf[k] = 0.5f * (dsp_sinf(DSP_TWO_PI * 55.0f * t) +
                             0.5f * dsp_sinf(DSP_TWO_PI * 110.0f * t) +
                             0.25f * dsp_sinf(DSP_TWO_PI * 165.0f * t));
        }
        dsp_octaver_process(&oct, buf, DSP_BLOCK_SIZE);
        for (k = 0; k < DSP_BLOCK_SIZE; ++k) {
            CHECK(isfinite(buf[k]), "octaver A1 finite output");
            if (fabsf(buf[k]) > peak) {
                peak = fabsf(buf[k]);
            }
            out_all[i + k] = buf[k];
        }
    }
    f0_sub1_a1 = count_rising_zc_hz(out_all, 24000u, 48000u);
    CHECK(f0_sub1_a1 >= 26.0f && f0_sub1_a1 <= 29.0f, "octaver A1 Sub -1 near 27.5 Hz");
    CHECK(peak <= 0.99f, "octaver peak below 0.99");

    /* 2. 41.2 Hz (E1) with harmonics -> Sub -1 (~20.6 Hz) */
    dsp_octaver_init(&oct, 0.0f, 1.0f, 0.0f, 280.0f);
    for (i = 0; i < 48000u; i += DSP_BLOCK_SIZE) {
        uint32_t k;
        for (k = 0; k < DSP_BLOCK_SIZE; ++k) {
            float t = (float)(i + k) / DSP_SAMPLE_RATE;
            buf[k] = 0.5f * (dsp_sinf(DSP_TWO_PI * 41.2f * t) +
                             0.5f * dsp_sinf(DSP_TWO_PI * 82.4f * t) +
                             0.25f * dsp_sinf(DSP_TWO_PI * 123.6f * t));
        }
        dsp_octaver_process(&oct, buf, DSP_BLOCK_SIZE);
        memcpy(out_all + i, buf, sizeof(buf));
    }
    f0_sub1_e1 = count_rising_zc_hz(out_all, 24000u, 48000u);
    CHECK(f0_sub1_e1 >= 19.0f && f0_sub1_e1 <= 22.0f, "octaver E1 Sub -1 near 20.6 Hz");

    /* 3. 55 Hz (A1) -> Sub -2 (~13.75 Hz) */
    dsp_octaver_init(&oct, 0.0f, 0.0f, 1.0f, 220.0f);
    for (i = 0; i < 48000u; i += DSP_BLOCK_SIZE) {
        uint32_t k;
        for (k = 0; k < DSP_BLOCK_SIZE; ++k) {
            float t = (float)(i + k) / DSP_SAMPLE_RATE;
            buf[k] = 0.5f * dsp_sinf(DSP_TWO_PI * 55.0f * t);
        }
        dsp_octaver_process(&oct, buf, DSP_BLOCK_SIZE);
        memcpy(out_all + i, buf, sizeof(buf));
    }
    f0_sub2_a1 = count_rising_zc_hz(out_all, 24000u, 48000u);
    CHECK(f0_sub2_a1 >= 12.5f && f0_sub2_a1 <= 15.0f, "octaver A1 Sub -2 near 13.75 Hz");

    /* 4. NaN/Inf safety */
    {
        union {
            uint32_t u;
            float f;
        } nan_v, inf_v;
        nan_v.u = 0x7FC00000u;
        inf_v.u = 0x7F800000u;
        dsp_octaver_init(&oct, 0.5f, 1.0f, 0.5f, 280.0f);
        for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = (i & 1u) ? nan_v.f : inf_v.f;
        }
        dsp_octaver_process(&oct, buf, DSP_BLOCK_SIZE);
        for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
            CHECK(isfinite(buf[i]), "octaver sanitizes NaN/Inf input");
        }
    }
}

int main(void) {
    test_dsp_math();
    test_passthrough();
    test_chain_16_and_split_ab();
    test_noise_gate();
    test_compressor();
    test_sub_octaver();
    if (g_failures > 0) {
        fprintf(stderr, "Tests failed: %d\n", g_failures);
        return 1;
    }
    printf("All core-dsp unit tests passed.\n");
    return 0;
}
