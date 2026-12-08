#include "dsp_synth.h"

static float synth_polyblep(float t, float dt) {
    if (t < dt) {
        float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt) {
        float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

static float synth_estimate_f0_yin(const DspBassSynth *s) {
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
        uint32_t idx = (s->ds_write_idx - total + i) & DSP_SYNTH_DS_MASK;
        x[i] = s->ds_ring[idx];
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
            uint32_t i_cur = (s->write_idx - 1u - j) & DSP_SYNTH_RING_MASK;
            uint32_t i_del = (s->write_idx - 1u - j - (uint32_t)lag) & DSP_SYNTH_RING_MASK;
            float diff = s->ring[i_cur] - s->ring[i_del];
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

    t_best = dsp_clampf(t_best, 120.0f, 1264.0f);
    return DSP_SAMPLE_RATE / t_best;
}

static float synth_ladder_process(DspBassSynth *s, float in, float cutoff_hz, float res) {
    /* 4-pole Moog Ladder (24 dB/oct), 2x oversampled for stability at high Q */
    float fc = dsp_clampf(cutoff_hz, 30.0f, 12000.0f);
    float wc = DSP_PI * fc / (DSP_SAMPLE_RATE * 2.0f);
    float wc2 = wc * wc;
    float g = 0.9892f * wc - 0.4342f * wc2 + 0.1381f * wc2 * wc - 0.0202f * wc2 * wc2;
    float g_comp = 0.5f;
    float res_drive = dsp_clampf(res, 0.0f, 0.95f) * 3.85f;
    float out = 0.0f;
    uint32_t os;

    g = dsp_clampf(g, 0.001f, 0.65f);

    for (os = 0u; os < 2u; ++os) {
        float fb = res_drive * (s->ladder_stage[3] - g_comp * in);
        float x = dsp_softclip(in - fb);
        uint32_t st;
        for (st = 0u; st < 4u; ++st) {
            float prev = s->ladder_stage[st];
            float dly = s->ladder_delay[st];
            float y = prev + g * (x * 0.30f + dly * 0.70f - prev);
            /* Soft saturation per pole prevents limit-cycle blowup */
            y = dsp_softclip(y);
            s->ladder_delay[st] = x;
            s->ladder_stage[st] = dsp_sanitize(y);
            x = s->ladder_stage[st];
        }
        out = s->ladder_stage[3];
    }

    return dsp_sanitize(out);
}

void dsp_synth_default_params(dsp_synth_params_t *p) {
    p->saw_level = 0.75f;
    p->square_level = 0.0f;
    p->sub_level = 0.65f;
    p->dry_level = 0.15f;
    p->cutoff_hz = 220.0f;
    p->resonance = 0.55f;
    p->env_amount = 0.75f;
    p->env_decay_ms = 180.0f;
}

void dsp_synth_set_params(DspBassSynth *s, const dsp_synth_params_t *params) {
    float decay_ms;
    s->params.saw_level = dsp_clampf(params->saw_level, 0.0f, 1.0f);
    s->params.square_level = dsp_clampf(params->square_level, 0.0f, 1.0f);
    s->params.sub_level = dsp_clampf(params->sub_level, 0.0f, 1.0f);
    s->params.dry_level = dsp_clampf(params->dry_level, 0.0f, 1.0f);
    s->params.cutoff_hz = dsp_clampf(params->cutoff_hz, 40.0f, 8000.0f);
    s->params.resonance = dsp_clampf(params->resonance, 0.0f, 0.95f);
    s->params.env_amount = dsp_clampf(params->env_amount, 0.0f, 1.0f);
    decay_ms = dsp_clampf(params->env_decay_ms, 20.0f, 1000.0f);
    s->params.env_decay_ms = decay_ms;

    /* Attack ~4 ms, Release = env_decay_ms */
    s->env_atk_coeff = 1.0f - dsp_expf(-1.0f / (0.004f * DSP_SAMPLE_RATE));
    s->env_rel_coeff = 1.0f - dsp_expf(-1.0f / (decay_ms * 0.001f * DSP_SAMPLE_RATE));
}

void dsp_synth_reset(DspBassSynth *s) {
    uint32_t i;
    for (i = 0u; i < DSP_SYNTH_RING_SIZE; ++i) {
        s->ring[i] = 0.0f;
    }
    for (i = 0u; i < DSP_SYNTH_DS_SIZE; ++i) {
        s->ds_ring[i] = 0.0f;
    }
    s->write_idx = 0u;
    s->ds_write_idx = 0u;
    s->ds_decim_cnt = 0u;
    s->yin_hop_cnt = 0u;
    dsp_biquad_set_lpf(&s->aa_lpf, 1800.0f, 0.70710678f);

    s->f0_hz = 55.0f;
    s->target_f0_hz = 55.0f;
    s->has_pitch = false;

    s->env = 0.0f;
    s->phase = 0.0f;
    s->sub_phase = 0.0f;
    s->sub_lpf_state = 0.0f;

    for (i = 0u; i < 4u; ++i) {
        s->ladder_stage[i] = 0.0f;
        s->ladder_delay[i] = 0.0f;
    }
}

void dsp_synth_init(DspBassSynth *s, const dsp_synth_params_t *params) {
    dsp_synth_default_params(&s->params);
    dsp_synth_reset(s);
    if (params != NULL) {
        dsp_synth_set_params(s, params);
    } else {
        dsp_synth_set_params(s, &s->params);
    }
}

void dsp_synth_process(DspBassSynth *s, float *buf, uint32_t num_samples) {
    uint32_t i;
    float saw_lvl = s->params.saw_level;
    float sq_lvl = s->params.square_level;
    float sub_lvl = s->params.sub_level;
    float dry_lvl = s->params.dry_level;
    float base_cut = s->params.cutoff_hz;
    float res = s->params.resonance;
    float env_amt = s->params.env_amount;

    for (i = 0u; i < num_samples; ++i) {
        float dry = dsp_sanitize(buf[i]);
        float abs_in = dsp_fabsf(dry);
        float aa;
        float dt;
        float sub_dt;
        float saw_val;
        float sq_val;
        float sub_raw;
        float osc_sum;
        float vca;
        float mod_cutoff;
        float vcf_out;
        float out;

        /* 1. Feed pitch ring & 8x decimated YIN ring */
        s->ring[s->write_idx] = dry;
        s->write_idx = (s->write_idx + 1u) & DSP_SYNTH_RING_MASK;

        aa = dsp_biquad_process_sample(&s->aa_lpf, dry);
        s->ds_decim_cnt++;
        if (s->ds_decim_cnt >= 8u) {
            s->ds_decim_cnt = 0u;
            s->ds_ring[s->ds_write_idx] = aa;
            s->ds_write_idx = (s->ds_write_idx + 1u) & DSP_SYNTH_DS_MASK;
        }

        s->yin_hop_cnt++;
        if (s->yin_hop_cnt >= 128u) {
            float est = synth_estimate_f0_yin(s);
            s->yin_hop_cnt = 0u;
            if (est > 0.0f) {
                s->target_f0_hz = est;
                if (!s->has_pitch) {
                    s->f0_hz = est;
                    s->has_pitch = true;
                }
            }
        }

        /* Smooth f0 glide to avoid zipper/step clicks */
        s->f0_hz += 0.02f * (s->target_f0_hz - s->f0_hz);

        /* 2. Envelope follower (fast attack, adjustable release) */
        if (abs_in > s->env) {
            s->env += s->env_atk_coeff * (abs_in - s->env);
        } else {
            s->env += s->env_rel_coeff * (abs_in - s->env);
        }
        s->env = dsp_clampf(dsp_sanitize(s->env), 0.0f, 1.5f);

        /* 3. Band-limited PolyBLEP oscillators + Sub -1 octave */
        dt = dsp_clampf(s->f0_hz / DSP_SAMPLE_RATE, 0.0005f, 0.1f);
        sub_dt = 0.5f * dt;

        /* Sawtooth PolyBLEP */
        saw_val = (2.0f * s->phase - 1.0f) - synth_polyblep(s->phase, dt);

        /* Square PolyBLEP */
        {
            float p2 = s->phase + 0.5f;
            if (p2 >= 1.0f) {
                p2 -= 1.0f;
            }
            sq_val = (s->phase < 0.5f) ? 1.0f : -1.0f;
            sq_val += synth_polyblep(s->phase, dt);
            sq_val -= synth_polyblep(p2, dt);
        }

        /* Sub -1 octave (filtered PolyBLEP square at f0/2) */
        {
            float sp2 = s->sub_phase + 0.5f;
            if (sp2 >= 1.0f) {
                sp2 -= 1.0f;
            }
            sub_raw = (s->sub_phase < 0.5f) ? 1.0f : -1.0f;
            sub_raw += synth_polyblep(s->sub_phase, sub_dt);
            sub_raw -= synth_polyblep(sp2, sub_dt);
            /* Gentle 1-pole LPF on sub for round analog bottom */
            s->sub_lpf_state += 0.08f * (sub_raw - s->sub_lpf_state);
            s->sub_lpf_state = dsp_sanitize(s->sub_lpf_state);
        }

        s->phase += dt;
        if (s->phase >= 1.0f) {
            s->phase -= 1.0f;
        }
        s->sub_phase += sub_dt;
        if (s->sub_phase >= 1.0f) {
            s->sub_phase -= 1.0f;
        }

        /* 4. Mix oscillators + VCA + Ladder VCF */
        osc_sum = (saw_val * saw_lvl + sq_val * sq_lvl + s->sub_lpf_state * sub_lvl) * 0.45f;

        /* VCA gate + dynamic envelope tracking */
        vca = dsp_clampf((s->env - 0.003f) * 4.5f, 0.0f, 1.0f);
        if (!s->has_pitch) {
            vca = 0.0f;
        }

        /* Exponential envelope modulation of VCF cutoff */
        mod_cutoff = base_cut * dsp_exp2f(dsp_clampf(s->env * 3.5f, 0.0f, 1.0f) * env_amt * 4.2f);
        vcf_out = synth_ladder_process(s, osc_sum * vca, mod_cutoff, res);

        out = dsp_softclip(vcf_out * 1.35f + dry * dry_lvl);
        buf[i] = dsp_clampf(dsp_sanitize(out), -0.985f, 0.985f);
    }
}
