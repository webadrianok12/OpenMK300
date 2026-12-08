#include "dsp_octaver.h"

static float oct_read_hermite4(const float *ring, float idx_f) {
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
        idx_f += (float)DSP_OCT_RING_SIZE;
    }
    i0 = (int32_t)idx_f;
    f = idx_f - (float)i0;

    ym1 = ring[(uint32_t)(i0 - 1) & DSP_OCT_RING_MASK];
    y0 = ring[(uint32_t)i0 & DSP_OCT_RING_MASK];
    y1 = ring[(uint32_t)(i0 + 1) & DSP_OCT_RING_MASK];
    y2 = ring[(uint32_t)(i0 + 2) & DSP_OCT_RING_MASK];

    c0 = y0;
    c1 = 0.5f * (y1 - ym1);
    c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * f + c2) * f + c1) * f + c0;
}

static float oct_estimate_period_yin(const DspSubOctaver *o) {
    /* 8x decimated @ 6000 Hz: W=160 (~26.7ms), tau=15..158 (400..38 Hz) */
    const uint32_t W = 160u;
    const uint32_t tau_min = 15u;
    const uint32_t tau_max = 158u;
    const uint32_t total = 320u; /* W + tau_max + 2 */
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
        uint32_t idx = (o->ds_write_idx - total + i) & DSP_OCT_DS_MASK;
        x[i] = o->ds_ring[idx];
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

    /* Full-rate local refinement around best*8 +/- 8 using strided difference */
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
            uint32_t i_cur = (o->write_idx - 1u - j) & DSP_OCT_RING_MASK;
            uint32_t i_del = (o->write_idx - 1u - j - (uint32_t)lag) & DSP_OCT_RING_MASK;
            float diff = o->ring[i_cur] - o->ring[i_del];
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

void dsp_octaver_default_params(dsp_octaver_params_t *p) {
    p->dry_level = 0.8f;
    p->sub1_level = 0.7f;
    p->sub2_level = 0.0f;
    p->oct_up_level = 0.0f;
    p->mode = (uint8_t)DSP_OCTAVER_MODE_CLEAN;
    p->tone_hz = 5500.0f;
}

void dsp_octaver_set_params(DspSubOctaver *o, const dsp_octaver_params_t *params) {
    float new_tone;
    o->params.dry_level = dsp_clampf(params->dry_level, 0.0f, 1.0f);
    o->params.sub1_level = dsp_clampf(params->sub1_level, 0.0f, 1.0f);
    o->params.sub2_level = dsp_clampf(params->sub2_level, 0.0f, 1.0f);
    o->params.oct_up_level = dsp_clampf(params->oct_up_level, 0.0f, 1.0f);
    o->params.mode = (params->mode == (uint8_t)DSP_OCTAVER_MODE_VINTAGE)
                         ? (uint8_t)DSP_OCTAVER_MODE_VINTAGE
                         : (uint8_t)DSP_OCTAVER_MODE_CLEAN;
    new_tone = dsp_clampf(params->tone_hz, 800.0f, 16000.0f);
    if (dsp_fabsf(new_tone - o->params.tone_hz) > 1.0f) {
        o->params.tone_hz = new_tone;
        dsp_biquad_update_lpf(&o->oct_up_lpf, o->params.tone_hz, 0.70710678f);
    }
}

void dsp_octaver_init(DspSubOctaver *o, const dsp_octaver_params_t *params) {
    dsp_octaver_params_t p;
    if (params) {
        p = *params;
    } else {
        dsp_octaver_default_params(&p);
    }

    o->params.tone_hz = dsp_clampf(p.tone_hz, 800.0f, 16000.0f);
    o->params.dry_level = dsp_clampf(p.dry_level, 0.0f, 1.0f);
    o->params.sub1_level = dsp_clampf(p.sub1_level, 0.0f, 1.0f);
    o->params.sub2_level = dsp_clampf(p.sub2_level, 0.0f, 1.0f);
    o->params.oct_up_level = dsp_clampf(p.oct_up_level, 0.0f, 1.0f);
    o->params.mode = (p.mode == (uint8_t)DSP_OCTAVER_MODE_VINTAGE)
                         ? (uint8_t)DSP_OCTAVER_MODE_VINTAGE
                         : (uint8_t)DSP_OCTAVER_MODE_CLEAN;

    dsp_biquad_set_lpf(&o->aa_lpf, 650.0f, 0.70710678f);
    dsp_biquad_set_lpf(&o->oct_up_lpf, o->params.tone_hz, 0.70710678f);

    /* Vintage analog divider & smoothed envelope constants */
    o->det_alpha = 1.0f - dsp_expf(-DSP_TWO_PI * 170.0f / DSP_SAMPLE_RATE);
    o->dc_r = 1.0f - (DSP_TWO_PI * 15.0f / DSP_SAMPLE_RATE);
    o->min_period_samples = 160u;

    o->env_fast_atk = dsp_expf(-1.0f / (0.0005f * DSP_SAMPLE_RATE));
    o->env_fast_rel = dsp_expf(-1.0f / (0.015f * DSP_SAMPLE_RATE));
    o->env_sub_atk = dsp_expf(-1.0f / (0.005f * DSP_SAMPLE_RATE));
    o->env_sub_rel = dsp_expf(-1.0f / (0.070f * DSP_SAMPLE_RATE));

    dsp_octaver_reset(o);
}

void dsp_octaver_reset(DspSubOctaver *o) {
    uint32_t i;
    volatile float *vr = o->ring;
    volatile float *vd = o->ds_ring;

    for (i = 0u; i < DSP_OCT_RING_SIZE; ++i) {
        vr[i] = 0.0f;
    }
    for (i = 0u; i < DSP_OCT_DS_SIZE; ++i) {
        vd[i] = 0.0f;
    }

    o->write_idx = 0u;
    o->ds_write_idx = 0u;
    o->ds_decim_cnt = 0u;
    o->yin_hop_cnt = 0u;
    o->period_t0 = 872.7273f; /* Default A1 (55 Hz) before first detection */

    dsp_biquad_reset(&o->aa_lpf);
    dsp_biquad_reset(&o->oct_up_lpf);

    /* Oct +1 WSOLA initial state */
    o->up_delay_a = 4.0f + o->period_t0;
    o->up_delay_b = 4.0f + 2.0f * o->period_t0;
    o->up_pos = 0u;
    o->up_hop = (uint32_t)(o->period_t0 + 0.5f);
    o->up_a_fading_out = true;

    /* CLEAN Sub -1 WSOLA initial state */
    o->dn_delay_a = 4.0f + o->period_t0;
    o->dn_delay_b = 4.0f;
    o->dn_pos = 0u;
    o->dn_hop = (uint32_t)(2.0f * o->period_t0 + 0.5f);
    o->dn_a_fading_out = true;

    /* Vintage Sub -1 / Sub -2 state */
    o->dc_x_prev = 0.0f;
    o->dc_y_prev = 0.0f;
    o->det_s1 = 0.0f;
    o->det_s2 = 0.0f;
    o->since_trig = o->min_period_samples;
    o->schmitt_high = false;
    o->sub1_sign = 1.0f;
    o->sub2_sign = 1.0f;
    o->env_fast = 0.0f;
    o->env_sub = 0.0f;

    o->tracked_fc1 = 120.0f;
    o->tracked_fc2 = 90.0f;
    dsp_biquad_set_lpf(&o->v_sub1_lpf1, o->tracked_fc1, 0.70710678f);
    dsp_biquad_set_lpf(&o->v_sub1_lpf2, o->tracked_fc1, 0.70710678f);
    dsp_biquad_set_lpf(&o->v_sub2_lpf1, o->tracked_fc2, 0.70710678f);
    dsp_biquad_set_lpf(&o->v_sub2_lpf2, o->tracked_fc2, 0.70710678f);
}

void dsp_octaver_process(DspSubOctaver *o, float *buf, uint32_t num_samples) {
    uint32_t i;
    const float d_min = 4.0f;
    bool run_up = (o->params.oct_up_level > 1.0e-4f);
    bool run_sub1_clean = (o->params.mode == (uint8_t)DSP_OCTAVER_MODE_CLEAN) && (o->params.sub1_level > 1.0e-4f);
    bool run_sub1_vint = (o->params.mode == (uint8_t)DSP_OCTAVER_MODE_VINTAGE) && (o->params.sub1_level > 1.0e-4f);
    bool run_sub2 = (o->params.sub2_level > 1.0e-4f);
    bool run_vintage_det = run_sub1_vint || run_sub2;

    for (i = 0u; i < num_samples; ++i) {
        float dry = dsp_sanitize(buf[i]);
        float aa_sample;
        float span_s;
        float oct_up = 0.0f;
        float sub1 = 0.0f;
        float sub2 = 0.0f;
        float mixed;

        /* 1. Write ring buffer and 8x decimated YIN buffer */
        o->ring[o->write_idx] = dry;
        aa_sample = dsp_biquad_process_sample(&o->aa_lpf, dry);
        o->ds_decim_cnt++;
        if (o->ds_decim_cnt >= 8u) {
            o->ds_decim_cnt = 0u;
            o->ds_ring[o->ds_write_idx] = aa_sample;
            o->ds_write_idx = (o->ds_write_idx + 1u) & DSP_OCT_DS_MASK;
        }

        o->yin_hop_cnt++;
        if (o->yin_hop_cnt >= 256u) {
            float est = oct_estimate_period_yin(o);
            o->yin_hop_cnt = 0u;
            if (est >= 120.0f && est <= 1264.0f) {
                float f0 = DSP_SAMPLE_RATE / est;
                float fc1 = dsp_clampf(2.2f * (0.5f * f0), 90.0f, 380.0f);
                float fc2 = dsp_clampf(2.2f * (0.25f * f0), 90.0f, 380.0f);
                o->period_t0 = est;
                if (dsp_fabsf(fc1 - o->tracked_fc1) > 1.5f) {
                    o->tracked_fc1 = fc1;
                    dsp_biquad_update_lpf(&o->v_sub1_lpf1, fc1, 0.70710678f);
                    dsp_biquad_update_lpf(&o->v_sub1_lpf2, fc1, 0.70710678f);
                }
                if (dsp_fabsf(fc2 - o->tracked_fc2) > 1.5f) {
                    o->tracked_fc2 = fc2;
                    dsp_biquad_update_lpf(&o->v_sub2_lpf1, fc2, 0.70710678f);
                    dsp_biquad_update_lpf(&o->v_sub2_lpf2, fc2, 0.70710678f);
                }
            }
        }

        /* Integer multiple of fundamental period T0 in [400, 1264] samples */
        span_s = o->period_t0;
        while (span_s < 400.0f) {
            span_s += o->period_t0;
        }

        /* 2. Oct +1 pitch-synchronous WSOLA with 4-pt Hermite + 2nd-order Tone LPF */
        if (run_up) {
            float u = (float)o->up_pos / (float)o->up_hop;
            float wa = 0.5f * (1.0f + dsp_cosf(DSP_PI * u));
            float wb = 1.0f - wa;
            float sa = oct_read_hermite4(o->ring, (float)o->write_idx - o->up_delay_a);
            float sb = oct_read_hermite4(o->ring, (float)o->write_idx - o->up_delay_b);
            float raw_up = o->up_a_fading_out ? (wa * sa + wb * sb) : (wb * sa + wa * sb);

            oct_up = dsp_biquad_process_sample(&o->oct_up_lpf, raw_up);

            o->up_delay_a -= 1.0f;
            o->up_delay_b -= 1.0f;
            o->up_pos++;
            if (o->up_pos >= o->up_hop) {
                float rem;
                uint32_t next_hop;
                o->up_pos = 0u;
                if (o->up_a_fading_out) {
                    o->up_a_fading_out = false;
                    rem = o->up_delay_b - d_min;
                    o->up_delay_a = dsp_clampf(o->up_delay_b + span_s, d_min, 3800.0f);
                } else {
                    o->up_a_fading_out = true;
                    rem = o->up_delay_a - d_min;
                    o->up_delay_b = dsp_clampf(o->up_delay_a + span_s, d_min, 3800.0f);
                }
                if (rem < 120.0f) {
                    rem = 120.0f;
                }
                next_hop = (uint32_t)(rem + 0.5f);
                if (next_hop < 120u) {
                    next_hop = 120u;
                } else if (next_hop > 1400u) {
                    next_hop = 1400u;
                }
                o->up_hop = next_hop;
            }
        }

        /* 3. CLEAN Sub -1 pitch-synchronous WSOLA (rate = 0.5, Hermite 4-pt) */
        if (run_sub1_clean) {
            float u = (float)o->dn_pos / (float)o->dn_hop;
            float wa = 0.5f * (1.0f + dsp_cosf(DSP_PI * u));
            float wb = 1.0f - wa;
            float sa = oct_read_hermite4(o->ring, (float)o->write_idx - o->dn_delay_a);
            float sb = oct_read_hermite4(o->ring, (float)o->write_idx - o->dn_delay_b);

            sub1 = o->dn_a_fading_out ? (wa * sa + wb * sb) : (wb * sa + wa * sb);

            o->dn_delay_a += 0.5f;
            o->dn_delay_b += 0.5f;
            o->dn_pos++;
            if (o->dn_pos >= o->dn_hop) {
                uint32_t next_hop;
                o->dn_pos = 0u;
                if (o->dn_a_fading_out) {
                    o->dn_a_fading_out = false;
                    o->dn_delay_a = dsp_clampf(o->dn_delay_b - span_s, d_min, 3800.0f);
                } else {
                    o->dn_a_fading_out = true;
                    o->dn_delay_b = dsp_clampf(o->dn_delay_a - span_s, d_min, 3800.0f);
                }
                next_hop = (uint32_t)(2.0f * span_s + 0.5f);
                if (next_hop < 240u) {
                    next_hop = 240u;
                } else if (next_hop > 2600u) {
                    next_hop = 2600u;
                }
                o->dn_hop = next_hop;
            }
        }

        /* 4. VINTAGE Sub -1 / Sub -2 with tracked 4th-order LPF + smooth 5ms/70ms envelope */
        if (run_vintage_det) {
            float abs_dry = dsp_fabsf(dry);
            float c_fast = (abs_dry > o->env_fast) ? o->env_fast_atk : o->env_fast_rel;
            float c_sub = (abs_dry > o->env_sub) ? o->env_sub_atk : o->env_sub_rel;
            float dc_y;
            float hyst;

            o->env_fast = dsp_sanitize(c_fast * o->env_fast + (1.0f - c_fast) * abs_dry);
            o->env_sub = dsp_sanitize(c_sub * o->env_sub + (1.0f - c_sub) * abs_dry);

            dc_y = dsp_sanitize(dry - o->dc_x_prev + o->dc_r * o->dc_y_prev);
            o->dc_x_prev = dry;
            o->dc_y_prev = dc_y;

            o->det_s1 = dsp_sanitize(o->det_s1 + o->det_alpha * (dc_y - o->det_s1));
            o->det_s2 = dsp_sanitize(o->det_s2 + o->det_alpha * (o->det_s1 - o->det_s2));

            hyst = 0.12f * o->env_fast;
            if (hyst < 0.003f) {
                hyst = 0.003f;
            }

            if (o->since_trig < 48000u) {
                o->since_trig++;
            }

            if (!o->schmitt_high && o->det_s2 > hyst) {
                o->schmitt_high = true;
                if (o->since_trig >= o->min_period_samples) {
                    o->since_trig = 0u;
                    o->sub1_sign = -o->sub1_sign;
                    if (o->sub1_sign > 0.0f) {
                        o->sub2_sign = -o->sub2_sign;
                    }
                }
            } else if (o->schmitt_high && o->det_s2 < -hyst) {
                o->schmitt_high = false;
            }

            if (run_sub1_vint) {
                float f1 = dsp_biquad_process_sample(&o->v_sub1_lpf1, o->sub1_sign);
                sub1 = dsp_biquad_process_sample(&o->v_sub1_lpf2, f1) * o->env_sub * 1.15f;
            }
            if (run_sub2) {
                float f2 = dsp_biquad_process_sample(&o->v_sub2_lpf1, o->sub2_sign);
                sub2 = dsp_biquad_process_sample(&o->v_sub2_lpf2, f2) * o->env_sub * 1.15f;
            }
        }

        mixed = o->params.dry_level * dry +
                o->params.sub1_level * sub1 +
                o->params.sub2_level * sub2 +
                o->params.oct_up_level * oct_up;
        buf[i] = dsp_softclip(mixed);

        o->write_idx = (o->write_idx + 1u) & DSP_OCT_RING_MASK;
    }
}
