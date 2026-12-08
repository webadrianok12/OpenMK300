#include "dsp_pitch.h"

static float pitch_read_hermite4(const float *ring, float idx_f) {
    int32_t i0;
    float f;
    float ym1;
    float y0;
    float y1;
    float y2;
    float c0;
    float c1;
    float c2;
    float c3;

    while (idx_f < 0.0f) {
        idx_f += (float)DSP_PITCH_RING_SIZE;
    }
    i0 = (int32_t)idx_f;
    f = idx_f - (float)i0;

    ym1 = ring[(uint32_t)(i0 - 1) & DSP_PITCH_RING_MASK];
    y0 = ring[(uint32_t)i0 & DSP_PITCH_RING_MASK];
    y1 = ring[(uint32_t)(i0 + 1) & DSP_PITCH_RING_MASK];
    y2 = ring[(uint32_t)(i0 + 2) & DSP_PITCH_RING_MASK];

    c0 = y0;
    c1 = 0.5f * (y1 - ym1);
    c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * f + c2) * f + c1) * f + c0;
}

static float pitch_estimate_period_yin(const DspPitchShifter *p) {
    /* 8x decimated @ 6000 Hz: W=160 (~26.7ms), tau=15..158 (400..38 Hz) */
    const uint32_t W = 160u;
    const uint32_t tau_min = 15u;
    const uint32_t tau_max = 158u;
    const uint32_t total = 320u;
    float x[320];
    float cmnd[159];
    float energy = 0.0f;
    float running = 0.0f;
    int32_t best = -1;
    uint32_t i;
    uint32_t tau;
    int32_t center_lag;
    int32_t lo;
    int32_t hi;
    float errs[17];
    int32_t n_lags;
    int32_t k;
    int32_t bi = 0;
    float best_err = 1.0e30f;
    float t_best;

    for (i = 0u; i < total; ++i) {
        uint32_t idx = (p->ds_write_idx - total + i) & DSP_PITCH_DS_MASK;
        x[i] = p->ds_ring[idx];
    }

    for (i = W; i < W + W; ++i) {
        energy += x[i] * x[i];
    }
    if (energy < (1.0e-6f * (float)W)) {
        return 0.0f;
    }

    cmnd[0] = 1.0f;
    for (tau = 1u; tau <= tau_max; ++tau) {
        float diff_sum = 0.0f;
        for (i = 0u; i < W; ++i) {
            float d = x[W + i] - x[W + i - tau];
            diff_sum += d * d;
        }
        running += diff_sum;
        cmnd[tau] = (diff_sum * (float)tau) / (running + 1.0e-12f);
    }

    for (tau = tau_min; tau < tau_max; ++tau) {
        if (cmnd[tau] < 0.18f) {
            while ((tau + 1u) < tau_max && cmnd[tau + 1u] < cmnd[tau]) {
                tau++;
            }
            best = (int32_t)tau;
            break;
        }
    }

    if (best < 0) {
        float min_val = 1.0e30f;
        uint32_t min_tau = tau_min;
        for (tau = tau_min; tau < tau_max; ++tau) {
            if (cmnd[tau] < min_val) {
                min_val = cmnd[tau];
                min_tau = tau;
            }
        }
        if (min_val > 0.45f) {
            return 0.0f;
        }
        best = (int32_t)min_tau;
    }

    center_lag = best * 8;
    lo = center_lag - 8;
    if (lo < 120) {
        lo = 120;
    }
    hi = center_lag + 8;
    if (hi > 1264) {
        hi = 1264;
    }
    n_lags = (hi - lo) + 1;
    if (n_lags > 17) {
        n_lags = 17;
    }

    for (k = 0; k < n_lags; ++k) {
        int32_t lag = lo + k;
        float e = 0.0f;
        uint32_t j;
        for (j = 0u; j < 512u; j += 4u) {
            uint32_t i_cur = (p->write_idx - 1u - j) & DSP_PITCH_RING_MASK;
            uint32_t i_del = (p->write_idx - 1u - j - (uint32_t)lag) & DSP_PITCH_RING_MASK;
            float diff = p->ring[i_cur] - p->ring[i_del];
            e += diff * diff;
        }
        errs[k] = e;
        if (e < best_err) {
            best_err = e;
            bi = k;
        }
    }

    t_best = (float)(lo + bi);
    if (bi > 0 && bi < (n_lags - 1)) {
        float y0 = errs[bi - 1];
        float y1 = errs[bi];
        float y2 = errs[bi + 1];
        float denom = y0 - 2.0f * y1 + y2;
        if (dsp_fabsf(denom) > 1.0e-9f) {
            t_best += 0.5f * (y0 - y2) / denom;
        }
    }

    return dsp_clampf(t_best, 120.0f, 1264.0f);
}

static uint32_t pitch_calc_hop(float span_samples, float abs_delta) {
    float h;
    uint32_t hu;
    if (abs_delta < 1.0e-4f) {
        return 1024u;
    }
    h = span_samples / abs_delta;
    if (h < 64.0f) {
        return 64u;
    }
    if (h > 480000.0f) {
        return 480000u;
    }
    hu = (uint32_t)(h + 0.5f);
    return (hu < 64u) ? 64u : hu;
}

void dsp_pitch_default_params(dsp_pitch_params_t *p) {
    p->semitones = 0;
    p->cents = 0.0f;
    p->mix = 1.0f;
    p->tone_hz = 5500.0f;
}

void dsp_pitch_set_params(DspPitchShifter *p, const dsp_pitch_params_t *params) {
    int32_t st = (int32_t)params->semitones;
    float cents = dsp_clampf(params->cents, -50.0f, 50.0f);
    float total_st;
    float new_tone;
    float prev_delta = p->pitch_ratio - 1.0f;
    float new_delta;

    if (st < -12) {
        st = -12;
    } else if (st > 12) {
        st = 12;
    }
    p->params.semitones = (int8_t)st;
    p->params.cents = cents;
    p->params.mix = dsp_clampf(params->mix, 0.0f, 1.0f);

    total_st = (float)st + cents * 0.01f;
    p->pitch_ratio = dsp_exp2f(total_st / 12.0f);

    new_tone = dsp_clampf(params->tone_hz, 800.0f, 16000.0f);
    if (dsp_fabsf(new_tone - p->params.tone_hz) > 1.0f) {
        p->params.tone_hz = new_tone;
        dsp_biquad_update_lpf(&p->tone_lpf, p->params.tone_hz, 0.70710678f);
    }

    new_delta = p->pitch_ratio - 1.0f;
    if ((prev_delta >= 0.0f && new_delta < 0.0f) || (prev_delta < 0.0f && new_delta >= 0.0f)) {
        float span = p->period_t0;
        while (span < 400.0f) {
            span += p->period_t0;
        }
        p->pos = 0u;
        p->a_fading_out = true;
        if (new_delta >= 0.0f) {
            p->delay_a = 4.0f + span;
            p->delay_b = 4.0f + 2.0f * span;
            p->hop = pitch_calc_hop(span, new_delta);
        } else {
            p->delay_a = 4.0f + span;
            p->delay_b = 4.0f;
            p->hop = pitch_calc_hop(span, -new_delta);
        }
    }
}

void dsp_pitch_init(DspPitchShifter *p, const dsp_pitch_params_t *params) {
    dsp_pitch_params_t cfg;
    int32_t st;
    float total_st;

    if (params) {
        cfg = *params;
    } else {
        dsp_pitch_default_params(&cfg);
    }

    st = (int32_t)cfg.semitones;
    if (st < -12) {
        st = -12;
    } else if (st > 12) {
        st = 12;
    }
    p->params.semitones = (int8_t)st;
    p->params.cents = dsp_clampf(cfg.cents, -50.0f, 50.0f);
    p->params.mix = dsp_clampf(cfg.mix, 0.0f, 1.0f);
    p->params.tone_hz = dsp_clampf(cfg.tone_hz, 800.0f, 16000.0f);

    total_st = (float)st + p->params.cents * 0.01f;
    p->pitch_ratio = dsp_exp2f(total_st / 12.0f);

    dsp_biquad_set_lpf(&p->aa_lpf, 650.0f, 0.70710678f);
    dsp_biquad_set_lpf(&p->tone_lpf, p->params.tone_hz, 0.70710678f);

    dsp_pitch_reset(p);
}

void dsp_pitch_reset(DspPitchShifter *p) {
    uint32_t i;
    volatile float *vr = p->ring;
    volatile float *vd = p->ds_ring;
    float span;
    float delta = p->pitch_ratio - 1.0f;

    for (i = 0u; i < DSP_PITCH_RING_SIZE; ++i) {
        vr[i] = 0.0f;
    }
    for (i = 0u; i < DSP_PITCH_DS_SIZE; ++i) {
        vd[i] = 0.0f;
    }

    p->write_idx = 0u;
    p->ds_write_idx = 0u;
    p->ds_decim_cnt = 0u;
    p->yin_hop_cnt = 0u;
    p->period_t0 = 872.7273f;

    dsp_biquad_reset(&p->aa_lpf);
    dsp_biquad_reset(&p->tone_lpf);

    span = p->period_t0;
    p->pos = 0u;
    p->a_fading_out = true;
    if (delta >= 0.0f) {
        p->delay_a = 4.0f + span;
        p->delay_b = 4.0f + 2.0f * span;
        p->hop = pitch_calc_hop(span, delta);
    } else {
        p->delay_a = 4.0f + span;
        p->delay_b = 4.0f;
        p->hop = pitch_calc_hop(span, -delta);
    }
}

void dsp_pitch_process(DspPitchShifter *p, float *buf, uint32_t num_samples) {
    uint32_t i;
    const float d_min = 4.0f;
    float delta = p->pitch_ratio - 1.0f;
    bool unity = (dsp_fabsf(delta) < 1.0e-4f);

    for (i = 0u; i < num_samples; ++i) {
        float dry = dsp_sanitize(buf[i]);
        float aa_sample;
        float span_s;
        float wet;

        p->ring[p->write_idx] = dry;
        aa_sample = dsp_biquad_process_sample(&p->aa_lpf, dry);
        p->ds_decim_cnt++;
        if (p->ds_decim_cnt >= 8u) {
            p->ds_decim_cnt = 0u;
            p->ds_ring[p->ds_write_idx] = aa_sample;
            p->ds_write_idx = (p->ds_write_idx + 1u) & DSP_PITCH_DS_MASK;
        }

        p->yin_hop_cnt++;
        if (p->yin_hop_cnt >= 256u) {
            float est = pitch_estimate_period_yin(p);
            p->yin_hop_cnt = 0u;
            if (est >= 120.0f && est <= 1264.0f) {
                p->period_t0 = est;
            }
        }

        if (unity) {
            wet = dry;
        } else {
            float u = (float)p->pos / (float)p->hop;
            float wa = 0.5f * (1.0f + dsp_cosf(DSP_PI * u));
            float wb = 1.0f - wa;
            float sa = pitch_read_hermite4(p->ring, (float)p->write_idx - p->delay_a);
            float sb = pitch_read_hermite4(p->ring, (float)p->write_idx - p->delay_b);
            float raw = p->a_fading_out ? (wa * sa + wb * sb) : (wb * sa + wa * sb);

            wet = dsp_biquad_process_sample(&p->tone_lpf, raw);

            span_s = p->period_t0;
            while (span_s < 400.0f) {
                span_s += p->period_t0;
            }

            p->delay_a -= delta;
            p->delay_b -= delta;
            p->pos++;

            if (p->pos >= p->hop) {
                p->pos = 0u;
                if (delta > 0.0f) {
                    float rem;
                    if (p->a_fading_out) {
                        p->a_fading_out = false;
                        rem = p->delay_b - d_min;
                        p->delay_a = dsp_clampf(p->delay_b + span_s, d_min, 3800.0f);
                    } else {
                        p->a_fading_out = true;
                        rem = p->delay_a - d_min;
                        p->delay_b = dsp_clampf(p->delay_a + span_s, d_min, 3800.0f);
                    }
                    if (rem < 80.0f) {
                        rem = 80.0f;
                    }
                    p->hop = pitch_calc_hop(rem, delta);
                } else {
                    float abs_d = -delta;
                    if (p->a_fading_out) {
                        p->a_fading_out = false;
                        p->delay_a = dsp_clampf(p->delay_b - span_s, d_min, 3800.0f);
                    } else {
                        p->a_fading_out = true;
                        p->delay_b = dsp_clampf(p->delay_a - span_s, d_min, 3800.0f);
                    }
                    p->hop = pitch_calc_hop(span_s, abs_d);
                }
            }
        }

        buf[i] = dsp_softclip(dry * (1.0f - p->params.mix) + wet * p->params.mix);
        p->write_idx = (p->write_idx + 1u) & DSP_PITCH_RING_MASK;
    }
}
