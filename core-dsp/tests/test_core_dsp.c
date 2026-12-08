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

static float estimate_autocorr_hz(const float *sig, uint32_t start, uint32_t end, float fmin, float fmax) {
    uint32_t n = end - start;
    uint32_t min_lag = (uint32_t)(DSP_SAMPLE_RATE / fmax);
    uint32_t max_lag = (uint32_t)(DSP_SAMPLE_RATE / fmin);
    uint32_t best_lag = min_lag;
    float best_corr = -1.0e30f;
    uint32_t lag;

    if (min_lag < 1u) {
        min_lag = 1u;
    }
    if (max_lag >= n / 2u) {
        max_lag = (n / 2u) - 1u;
    }
    for (lag = min_lag; lag <= max_lag; ++lag) {
        float acc = 0.0f;
        uint32_t k;
        for (k = 0u; k < n - lag; ++k) {
            acc += sig[start + k] * sig[start + k + lag];
        }
        if (acc > best_corr) {
            best_corr = acc;
            best_lag = lag;
        }
    }
    return DSP_SAMPLE_RATE / (float)best_lag;
}

static void render_harmonic_tone(float *dst, uint32_t n, float f0_hz, float amp) {
    uint32_t k;
    for (k = 0u; k < n; ++k) {
        float t = (float)k / DSP_SAMPLE_RATE;
        dst[k] = amp * (dsp_sinf(DSP_TWO_PI * f0_hz * t) +
                        0.5f * dsp_sinf(DSP_TWO_PI * 2.0f * f0_hz * t) +
                        0.25f * dsp_sinf(DSP_TWO_PI * 3.0f * f0_hz * t));
    }
}

static void test_sub_octaver(void) {
    DspSubOctaver oct;
    dsp_octaver_params_t p;
    static float dry_all[48000];
    static float out_all[48000];
    uint32_t i;
    float f0_meas;
    float peak;

    /* 1. CLEAN Sub -1 on 55 Hz (A1) -> ~27.5 Hz */
    dsp_octaver_default_params(&p);
    p.dry_level = 0.0f;
    p.sub1_level = 1.0f;
    p.sub2_level = 0.0f;
    p.oct_up_level = 0.0f;
    p.mode = (uint8_t)DSP_OCTAVER_MODE_CLEAN;
    dsp_octaver_init(&oct, &p);
    render_harmonic_tone(dry_all, 48000u, 55.0f, 0.5f);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_octaver_process(&oct, out_all + i, DSP_BLOCK_SIZE);
    }
    peak = 0.0f;
    for (i = 0u; i < 48000u; ++i) {
        CHECK(isfinite(out_all[i]), "octaver CLEAN A1 finite");
        if (fabsf(out_all[i]) > peak) {
            peak = fabsf(out_all[i]);
        }
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 15.0f, 200.0f);
    CHECK(f0_meas >= 26.0f && f0_meas <= 29.0f, "octaver CLEAN A1 Sub -1 near 27.5 Hz");
    CHECK(peak <= 0.99f, "octaver CLEAN A1 peak <= 0.99");

    /* 2. VINTAGE Sub -1 on 55 Hz (A1) -> ~27.5 Hz */
    p.mode = (uint8_t)DSP_OCTAVER_MODE_VINTAGE;
    dsp_octaver_init(&oct, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_octaver_process(&oct, out_all + i, DSP_BLOCK_SIZE);
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 15.0f, 200.0f);
    CHECK(f0_meas >= 26.0f && f0_meas <= 29.0f, "octaver VINTAGE A1 Sub -1 near 27.5 Hz");

    /* 3. CLEAN & VINTAGE Sub -1 on 41.2 Hz (E1) -> ~20.6 Hz */
    render_harmonic_tone(dry_all, 48000u, 41.2f, 0.5f);
    p.mode = (uint8_t)DSP_OCTAVER_MODE_CLEAN;
    dsp_octaver_init(&oct, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_octaver_process(&oct, out_all + i, DSP_BLOCK_SIZE);
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 12.0f, 200.0f);
    CHECK(f0_meas >= 19.0f && f0_meas <= 22.0f, "octaver CLEAN E1 Sub -1 near 20.6 Hz");

    p.mode = (uint8_t)DSP_OCTAVER_MODE_VINTAGE;
    dsp_octaver_init(&oct, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_octaver_process(&oct, out_all + i, DSP_BLOCK_SIZE);
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 12.0f, 200.0f);
    CHECK(f0_meas >= 19.0f && f0_meas <= 22.0f, "octaver VINTAGE E1 Sub -1 near 20.6 Hz");

    /* 4. Oct +1 solo (WSOLA) on 55 Hz (A1) -> ~110.0 Hz */
    render_harmonic_tone(dry_all, 48000u, 55.0f, 0.5f);
    dsp_octaver_default_params(&p);
    p.dry_level = 0.0f;
    p.sub1_level = 0.0f;
    p.sub2_level = 0.0f;
    p.oct_up_level = 1.0f;
    p.mode = (uint8_t)DSP_OCTAVER_MODE_CLEAN;
    p.tone_hz = 5500.0f;
    dsp_octaver_init(&oct, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_octaver_process(&oct, out_all + i, DSP_BLOCK_SIZE);
    }
    peak = 0.0f;
    for (i = 0u; i < 48000u; ++i) {
        CHECK(isfinite(out_all[i]), "octaver Oct +1 finite");
        if (fabsf(out_all[i]) > peak) {
            peak = fabsf(out_all[i]);
        }
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 30.0f, 300.0f);
    CHECK(f0_meas >= 105.0f && f0_meas <= 115.0f, "octaver Oct +1 A1 tracks near 110 Hz");
    CHECK(peak <= 0.99f, "octaver Oct +1 peak <= 0.99");

    /* 5. Sub -2 on 55 Hz (A1) -> ~13.75 Hz */
    dsp_octaver_default_params(&p);
    p.dry_level = 0.0f;
    p.sub1_level = 0.0f;
    p.sub2_level = 1.0f;
    p.oct_up_level = 0.0f;
    p.mode = (uint8_t)DSP_OCTAVER_MODE_VINTAGE;
    dsp_octaver_init(&oct, &p);
    for (i = 0u; i < 48000u; ++i) {
        dry_all[i] = 0.5f * dsp_sinf(DSP_TWO_PI * 55.0f * ((float)i / DSP_SAMPLE_RATE));
    }
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_octaver_process(&oct, out_all + i, DSP_BLOCK_SIZE);
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 10.0f, 100.0f);
    CHECK(f0_meas >= 12.5f && f0_meas <= 15.0f, "octaver A1 Sub -2 near 13.75 Hz");

    /* 6. NaN/Inf safety across all voices */
    {
        union {
            uint32_t u;
            float f;
        } nan_v, inf_v;
        float buf[DSP_BLOCK_SIZE];
        nan_v.u = 0x7FC00000u;
        inf_v.u = 0x7F800000u;
        p.dry_level = 0.75f;
        p.sub1_level = 0.55f;
        p.sub2_level = 0.35f;
        p.oct_up_level = 0.55f;
        p.mode = (uint8_t)DSP_OCTAVER_MODE_VINTAGE;
        dsp_octaver_init(&oct, &p);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = (i & 1u) ? nan_v.f : inf_v.f;
        }
        dsp_octaver_process(&oct, buf, DSP_BLOCK_SIZE);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            CHECK(isfinite(buf[i]), "octaver sanitizes NaN/Inf across all voices");
        }
    }
}

static void test_pitch_shifter(void) {
    DspPitchShifter sh;
    dsp_pitch_params_t p;
    static float dry_all[48000];
    static float out_all[48000];
    uint32_t i;
    float f0_meas;
    float peak;

    render_harmonic_tone(dry_all, 48000u, 55.0f, 0.5f);

    /* 1. Drop -2 semitones on 55 Hz (A1) -> ~49.00 Hz */
    dsp_pitch_default_params(&p);
    p.semitones = -2;
    p.cents = 0.0f;
    p.mix = 1.0f;
    p.tone_hz = 5500.0f;
    dsp_pitch_init(&sh, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_pitch_process(&sh, out_all + i, DSP_BLOCK_SIZE);
    }
    peak = 0.0f;
    for (i = 0u; i < 48000u; ++i) {
        CHECK(isfinite(out_all[i]), "pitch -2 finite");
        if (fabsf(out_all[i]) > peak) {
            peak = fabsf(out_all[i]);
        }
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 25.0f, 200.0f);
    CHECK(f0_meas >= 46.5f && f0_meas <= 51.5f, "pitch -2 A1 near 49.0 Hz");
    CHECK(peak <= 0.99f, "pitch -2 peak <= 0.99");

    /* 2. +7 semitones (5th) on 55 Hz -> ~82.41 Hz */
    p.semitones = 7;
    p.mix = 1.0f;
    dsp_pitch_init(&sh, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_pitch_process(&sh, out_all + i, DSP_BLOCK_SIZE);
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 30.0f, 250.0f);
    CHECK(f0_meas >= 78.5f && f0_meas <= 86.5f, "pitch +7 A1 near 82.4 Hz");

    /* 3. +12 semitones (+1 octave) on 55 Hz -> ~110.0 Hz */
    p.semitones = 12;
    p.mix = 1.0f;
    dsp_pitch_init(&sh, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_pitch_process(&sh, out_all + i, DSP_BLOCK_SIZE);
    }
    peak = 0.0f;
    for (i = 0u; i < 48000u; ++i) {
        CHECK(isfinite(out_all[i]), "pitch +12 finite");
        if (fabsf(out_all[i]) > peak) {
            peak = fabsf(out_all[i]);
        }
    }
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 30.0f, 300.0f);
    CHECK(f0_meas >= 105.0f && f0_meas <= 115.0f, "pitch +12 A1 near 110.0 Hz");
    CHECK(peak <= 0.99f, "pitch +12 peak <= 0.99");

    /* 4. NaN/Inf safety */
    {
        union {
            uint32_t u;
            float f;
        } nan_v, inf_v;
        float buf[DSP_BLOCK_SIZE];
        nan_v.u = 0x7FC00000u;
        inf_v.u = 0x7F800000u;
        p.semitones = -2;
        p.mix = 0.5f;
        dsp_pitch_init(&sh, &p);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = (i & 1u) ? nan_v.f : inf_v.f;
        }
        dsp_pitch_process(&sh, buf, DSP_BLOCK_SIZE);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            CHECK(isfinite(buf[i]), "pitch sanitizes NaN/Inf input");
        }
    }
}

static void test_bass_synth(void) {
    static float dry_all[48000];
    static float out_all[48000];
    DspBassSynth sy;
    dsp_synth_params_t p;
    uint32_t i;
    float peak;
    float f0_meas;

    /* 1. Tracking f0 = 55 Hz (A1), Saw only (no sub/dry) -> output f0 ~ 55 Hz */
    for (i = 0u; i < 48000u; ++i) {
        float t = (float)i / DSP_SAMPLE_RATE;
        dry_all[i] = 0.5f * dsp_sinf(DSP_TWO_PI * 55.0f * t) + 0.15f * dsp_sinf(DSP_TWO_PI * 110.0f * t);
    }
    dsp_synth_default_params(&p);
    p.saw_level = 0.9f;
    p.square_level = 0.0f;
    p.sub_level = 0.0f;
    p.dry_level = 0.0f;
    p.cutoff_hz = 400.0f;
    p.resonance = 0.5f;
    p.env_amount = 0.6f;
    dsp_synth_init(&sy, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_synth_process(&sy, out_all + i, DSP_BLOCK_SIZE);
    }
    peak = 0.0f;
    for (i = 0u; i < 48000u; ++i) {
        CHECK(isfinite(out_all[i]), "synth A1 finite");
        if (fabsf(out_all[i]) > peak) {
            peak = fabsf(out_all[i]);
        }
    }
    CHECK(sy.has_pitch && sy.f0_hz >= 52.0f && sy.f0_hz <= 58.0f, "synth tracks A1 ~55 Hz");
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 30.0f, 200.0f);
    CHECK(f0_meas >= 52.0f && f0_meas <= 58.0f, "synth A1 output f0 near 55.0 Hz");
    CHECK(peak <= 0.99f && peak > 0.05f, "synth A1 peak bounded and audible");

    /* 2. Tracking f0 = 41.2 Hz (E1) */
    for (i = 0u; i < 48000u; ++i) {
        float t = (float)i / DSP_SAMPLE_RATE;
        dry_all[i] = 0.5f * dsp_sinf(DSP_TWO_PI * 41.2f * t) + 0.15f * dsp_sinf(DSP_TWO_PI * 82.4f * t);
    }
    dsp_synth_init(&sy, &p);
    memcpy(out_all, dry_all, sizeof(out_all));
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_synth_process(&sy, out_all + i, DSP_BLOCK_SIZE);
    }
    CHECK(sy.has_pitch && sy.f0_hz >= 39.0f && sy.f0_hz <= 43.5f, "synth tracks E1 ~41.2 Hz");
    f0_meas = estimate_autocorr_hz(out_all, 24000u, 48000u, 25.0f, 150.0f);
    CHECK(f0_meas >= 39.0f && f0_meas <= 43.5f, "synth E1 output f0 near 41.2 Hz");

    /* 3. Ladder stability at high resonance (0.95) and high drive */
    p.saw_level = 1.0f;
    p.square_level = 1.0f;
    p.sub_level = 1.0f;
    p.cutoff_hz = 1200.0f;
    p.resonance = 0.95f;
    p.env_amount = 1.0f;
    dsp_synth_init(&sy, &p);
    for (i = 0u; i < 48000u; ++i) {
        float t = (float)i / DSP_SAMPLE_RATE;
        out_all[i] = 0.95f * dsp_sinf(DSP_TWO_PI * 55.0f * t);
    }
    for (i = 0u; i < 48000u; i += DSP_BLOCK_SIZE) {
        dsp_synth_process(&sy, out_all + i, DSP_BLOCK_SIZE);
    }
    peak = 0.0f;
    for (i = 0u; i < 48000u; ++i) {
        CHECK(isfinite(out_all[i]), "synth high-Q finite");
        if (fabsf(out_all[i]) > peak) {
            peak = fabsf(out_all[i]);
        }
    }
    CHECK(peak <= 0.99f && peak > 0.05f, "synth high-Q Ladder stable <= 0.99");

    /* 4. NaN/Inf safety */
    {
        union {
            uint32_t u;
            float f;
        } nan_v, inf_v;
        float buf[DSP_BLOCK_SIZE];
        nan_v.u = 0x7FC00000u;
        inf_v.u = 0x7F800000u;
        dsp_synth_init(&sy, &p);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = (i & 1u) ? nan_v.f : inf_v.f;
        }
        dsp_synth_process(&sy, buf, DSP_BLOCK_SIZE);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            CHECK(isfinite(buf[i]), "synth sanitizes NaN/Inf input");
        }
    }
}

static void test_cab_ir(void) {
    DspCabIR cab;
    dsp_cab_ir_params_t p;
    float delta[1] = {1.0f};
    float in_sig[512];
    float out_sig[512];
    static float ir_2048[2048];
    float ref_sig[512];
    uint32_t i;
    uint32_t j;
    float max_err = 0.0f;

    /* 1. Unit impulse (delta) = exact passthrough (error < 1e-4) */
    dsp_cab_ir_default_params(&p);
    p.hpf_hz = 0.0f;
    p.lpf_hz = 0.0f;
    p.mix = 1.0f;
    p.level_db = 0.0f;
    dsp_cab_ir_init(&cab, &p);
    dsp_cab_ir_load(&cab, delta, 1u);

    for (i = 0u; i < 512u; ++i) {
        float t = (float)i / DSP_SAMPLE_RATE;
        in_sig[i] = 0.5f * dsp_sinf(DSP_TWO_PI * 110.0f * t) + 0.25f * dsp_cosf(DSP_TWO_PI * 440.0f * t);
        out_sig[i] = in_sig[i];
    }
    for (i = 0u; i < 512u; i += DSP_BLOCK_SIZE) {
        dsp_cab_ir_process(&cab, out_sig + i, DSP_BLOCK_SIZE);
    }
    for (i = 0u; i < 512u; ++i) {
        float err = fabsf(out_sig[i] - in_sig[i]);
        CHECK(isfinite(out_sig[i]), "cab_ir delta finite");
        if (err > max_err) {
            max_err = err;
        }
    }
    CHECK(max_err < 1.0e-4f, "cab_ir unit impulse passthrough error < 1e-4");

    /* 2. Convolution with 1024-sample IR (default bass cab): no NaN/Inf, bounded */
    dsp_cab_ir_default_params(&p);
    dsp_cab_ir_init(&cab, &p);
    memcpy(out_sig, in_sig, sizeof(in_sig));
    for (i = 0u; i < 512u; i += DSP_BLOCK_SIZE) {
        dsp_cab_ir_process(&cab, out_sig + i, DSP_BLOCK_SIZE);
    }
    for (i = 0u; i < 512u; ++i) {
        CHECK(isfinite(out_sig[i]), "cab_ir 1024 finite");
        CHECK(fabsf(out_sig[i]) <= 0.99f, "cab_ir 1024 bounded");
    }

    /* 3. Convolution with 2048-sample IR: exact match vs time-domain linear convolution (no block aliasing) */
    {
        float energy = 0.0f;
        float abs_sum = 0.0f;
        float denom;
        float scale = 1.0f;
        for (i = 0u; i < 2048u; ++i) {
            float t = (float)i / DSP_SAMPLE_RATE;
            ir_2048[i] = dsp_expf(-t * 90.0f) * dsp_cosf(DSP_TWO_PI * 180.0f * t);
            energy += ir_2048[i] * ir_2048[i];
            abs_sum += fabsf(ir_2048[i]);
        }
        denom = dsp_sqrtf(energy);
        if (0.35f * abs_sum > denom) {
            denom = 0.35f * abs_sum;
        }
        scale = 1.0f / denom;

        dsp_cab_ir_default_params(&p);
        p.hpf_hz = 0.0f;
        p.lpf_hz = 0.0f;
        p.mix = 1.0f;
        p.level_db = 0.0f;
        dsp_cab_ir_init(&cab, &p);
        dsp_cab_ir_load(&cab, ir_2048, 2048u);

        for (i = 0u; i < 512u; ++i) {
            out_sig[i] = 0.25f * in_sig[i];
        }
        for (i = 0u; i < 512u; i += DSP_BLOCK_SIZE) {
            dsp_cab_ir_process(&cab, out_sig + i, DSP_BLOCK_SIZE);
        }

        max_err = 0.0f;
        for (i = 0u; i < 512u; ++i) {
            float acc = 0.0f;
            float err;
            for (j = 0u; j <= i; ++j) {
                acc += (0.25f * in_sig[i - j]) * (ir_2048[j] * scale);
            }
            ref_sig[i] = acc;
            err = fabsf(out_sig[i] - ref_sig[i]);
            CHECK(isfinite(out_sig[i]), "cab_ir 2048 finite");
            if (err > max_err) {
                max_err = err;
            }
        }
        CHECK(max_err < 1.0e-4f, "cab_ir 2048 matches linear convolution (< 1e-4, zero block aliasing)");
    }
}

static void test_amp_nam(void) {
    DspAmpNam nam;
    dsp_amp_nam_params_t p;
    float buf[DSP_BLOCK_SIZE];
    uint32_t i;
    uint32_t b;
    float peak;
    float dc_sum;

    /* 1. WaveNet Lite reference model on 55 Hz A1 */
    dsp_amp_nam_default_params(&p);
    p.input_gain_db = 4.0f;
    p.bass_db = 2.0f;
    p.mid_db = 1.0f;
    p.treble_db = 1.0f;
    dsp_amp_nam_init(&nam, &p);

    peak = 0.0f;
    for (b = 0u; b < 32u; ++b) {
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            float t = (float)(b * DSP_BLOCK_SIZE + i) / DSP_SAMPLE_RATE;
            buf[i] = 0.4f * dsp_sinf(DSP_TWO_PI * 55.0f * t);
        }
        dsp_amp_nam_process(&nam, buf, DSP_BLOCK_SIZE);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            CHECK(isfinite(buf[i]), "amp_nam wavenet finite");
            if (fabsf(buf[i]) > peak) {
                peak = fabsf(buf[i]);
            }
        }
    }
    CHECK(peak <= 0.99f && peak > 0.05f, "amp_nam wavenet audible and bounded");

    /* 2. LSTM Lite (1 layer, hidden=8) */
    {
        static dsp_nam_model_t lstm_m;
        uint32_t w_idx = 0u;
        uint32_t H = 8u;
        memset(&lstm_m, 0, sizeof(lstm_m));
        lstm_m.arch = DSP_NAM_ARCH_LSTM;
        lstm_m.num_layers = 1u;
        lstm_m.channels_or_hidden = H;
        lstm_m.kernel_size = 1u;
        /* W_ih (4H x 1) */
        for (i = 0u; i < 4u * H; ++i) {
            lstm_m.weights[w_idx++] = 0.35f * ((i & 1u) ? -1.0f : 1.0f);
        }
        /* W_hh (4H x H) */
        for (i = 0u; i < 4u * H * H; ++i) {
            lstm_m.weights[w_idx++] = ((i % (H + 1u)) == 0u) ? 0.1f : 0.0f;
        }
        /* bias (4H) = 0 */
        for (i = 0u; i < 4u * H; ++i) {
            lstm_m.weights[w_idx++] = 0.0f;
        }
        /* head (H) + bias (1) */
        for (i = 0u; i < H; ++i) {
            lstm_m.weights[w_idx++] = 0.25f;
        }
        lstm_m.weights[w_idx++] = 0.0f;
        lstm_m.num_weights = w_idx;

        dsp_amp_nam_default_params(&p);
        dsp_amp_nam_init(&nam, &p);
        CHECK(dsp_amp_nam_load_model(&nam, &lstm_m), "amp_nam loads LSTM Lite");

        peak = 0.0f;
        for (b = 0u; b < 16u; ++b) {
            for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
                float t = (float)(b * DSP_BLOCK_SIZE + i) / DSP_SAMPLE_RATE;
                buf[i] = 0.5f * dsp_sinf(DSP_TWO_PI * 55.0f * t);
            }
            dsp_amp_nam_process(&nam, buf, DSP_BLOCK_SIZE);
            for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
                CHECK(isfinite(buf[i]), "amp_nam lstm finite");
                if (fabsf(buf[i]) > peak) {
                    peak = fabsf(buf[i]);
                }
            }
        }
        CHECK(peak <= 0.99f && peak > 0.01f, "amp_nam lstm audible and bounded");
    }

    /* 3. Silence response: zero DC offset / no self-oscillation */
    dsp_amp_nam_default_params(&p);
    dsp_amp_nam_init(&nam, &p);
    dc_sum = 0.0f;
    peak = 0.0f;
    for (b = 0u; b < 16u; ++b) {
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = 0.0f;
        }
        dsp_amp_nam_process(&nam, buf, DSP_BLOCK_SIZE);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            dc_sum += buf[i];
            if (fabsf(buf[i]) > peak) {
                peak = fabsf(buf[i]);
            }
        }
    }
    CHECK(fabsf(dc_sum / (16.0f * (float)DSP_BLOCK_SIZE)) < 1.0e-3f, "amp_nam silence DC < 1e-3");
    CHECK(peak < 1.0e-3f, "amp_nam silence no oscillation");

    /* 4. NaN/Inf safety */
    {
        union {
            uint32_t u;
            float f;
        } nan_v, inf_v;
        nan_v.u = 0x7FC00000u;
        inf_v.u = 0x7F800000u;
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = (i & 1u) ? nan_v.f : inf_v.f;
        }
        dsp_amp_nam_process(&nam, buf, DSP_BLOCK_SIZE);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            CHECK(isfinite(buf[i]), "amp_nam sanitizes NaN/Inf");
        }
    }
}

static void run_tuner_tone(DspTuner *t, float freq_hz, uint32_t total_samples) {
    float buf[DSP_BLOCK_SIZE];
    uint32_t pos = 0u;
    while (pos < total_samples) {
        uint32_t i;
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            float tm = (float)(pos + i) / DSP_SAMPLE_RATE;
            buf[i] = 0.5f * dsp_sinf(DSP_TWO_PI * freq_hz * tm)
                   + 0.15f * dsp_sinf(DSP_TWO_PI * 2.0f * freq_hz * tm);
        }
        dsp_tuner_process(t, buf, DSP_BLOCK_SIZE);
        pos += DSP_BLOCK_SIZE;
    }
}

static void test_tuner(void) {
    DspTuner t;
    dsp_tuner_params_t p;
    dsp_tuner_result_t r;
    float buf[DSP_BLOCK_SIZE];
    uint32_t i;

    /* 1. B0 (30.8677 Hz) < +-1 cent */
    dsp_tuner_default_params(&p);
    dsp_tuner_init(&t, &p);
    run_tuner_tone(&t, 30.8677f, 24000u);
    dsp_tuner_get_result(&t, &r);
    CHECK(r.active && r.midi_note == 23 && strcmp(r.note_name, "B0") == 0, "tuner detects B0");
    CHECK(fabsf(r.cents) < 1.0f, "tuner B0 precision < +-1 cent");
    CHECK(r.confidence > 0.7f, "tuner B0 high confidence");

    /* 2. E1 (41.2034 Hz) < +-1 cent */
    dsp_tuner_init(&t, &p);
    run_tuner_tone(&t, 41.2034f, 24000u);
    dsp_tuner_get_result(&t, &r);
    CHECK(r.active && r.midi_note == 28 && strcmp(r.note_name, "E1") == 0, "tuner detects E1");
    CHECK(fabsf(r.cents) < 1.0f, "tuner E1 precision < +-1 cent");

    /* 3. A1 (55.0000 Hz) < +-1 cent */
    dsp_tuner_init(&t, &p);
    run_tuner_tone(&t, 55.0000f, 24000u);
    dsp_tuner_get_result(&t, &r);
    CHECK(r.active && r.midi_note == 33 && strcmp(r.note_name, "A1") == 0, "tuner detects A1");
    CHECK(fabsf(r.cents) < 1.0f, "tuner A1 precision < +-1 cent");

    /* 4. High range (880 Hz = A5) */
    dsp_tuner_init(&t, &p);
    run_tuner_tone(&t, 880.0f, 16000u);
    dsp_tuner_get_result(&t, &r);
    CHECK(r.active && r.midi_note == 81 && strcmp(r.note_name, "A5") == 0, "tuner detects A5 (880 Hz)");
    CHECK(fabsf(r.cents) < 2.0f, "tuner A5 precision < +-2 cents");

    /* 5. A4 = 432 Hz calibration */
    p.a4_hz = 432.0f;
    dsp_tuner_init(&t, &p);
    run_tuner_tone(&t, 432.0f, 16000u);
    dsp_tuner_get_result(&t, &r);
    CHECK(r.active && r.midi_note == 69 && strcmp(r.note_name, "A4") == 0, "tuner A4=432Hz detects A4");
    CHECK(fabsf(r.cents) < 1.0f, "tuner A4=432Hz precision < +-1 cent");

    /* 6. Mute mode & NaN/Inf safety */
    p.a4_hz = 440.0f;
    p.mute_when_active = true;
    dsp_tuner_init(&t, &p);
    for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
        buf[i] = 0.5f;
    }
    dsp_tuner_process(&t, buf, DSP_BLOCK_SIZE);
    for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
        CHECK(buf[i] == 0.0f, "tuner mute_when_active outputs zero");
    }

    {
        union {
            uint32_t u;
            float f;
        } nan_v, inf_v;
        nan_v.u = 0x7FC00000u;
        inf_v.u = 0x7F800000u;
        p.mute_when_active = false;
        dsp_tuner_set_params(&t, &p);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            buf[i] = (i & 1u) ? nan_v.f : inf_v.f;
        }
        dsp_tuner_process(&t, buf, DSP_BLOCK_SIZE);
        for (i = 0u; i < DSP_BLOCK_SIZE; ++i) {
            CHECK(isfinite(buf[i]), "tuner sanitizes NaN/Inf");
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
    test_pitch_shifter();
    test_bass_synth();
    test_cab_ir();
    test_amp_nam();
    test_tuner();
    if (g_failures > 0) {
        fprintf(stderr, "Tests failed: %d\n", g_failures);
        return 1;
    }
    printf("All core-dsp unit tests passed.\n");
    return 0;
}
