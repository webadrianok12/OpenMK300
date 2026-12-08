#include "dsp_tuner.h"

static void tuner_format_note(int32_t midi, char out_name[4]) {
    static const char *const k_names[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    int32_t note_idx;
    int32_t octave;
    const char *n;

    if (midi < 0 || midi > 127) {
        out_name[0] = '-';
        out_name[1] = '-';
        out_name[2] = '\0';
        out_name[3] = '\0';
        return;
    }

    note_idx = midi % 12;
    octave = (midi / 12) - 1;
    n = k_names[note_idx];

    out_name[0] = n[0];
    if (n[1] != '\0') {
        out_name[1] = n[1];
        out_name[2] = (char)('0' + octave);
        out_name[3] = '\0';
    } else {
        out_name[1] = (char)('0' + octave);
        out_name[2] = '\0';
        out_name[3] = '\0';
    }
}

static float tuner_estimate_yin(const DspTuner *t, float *out_conf) {
    /* 8x decimated @ 6000 Hz: W=240 (40 ms), tau=6..215 (1000..27.9 Hz) */
    const uint32_t W = 240u;
    const uint32_t tau_min = 6u;
    const uint32_t tau_max = 215u;
    const uint32_t total = 480u;
    float x[480];
    float cmnd[216];
    float energy = 0.0f;
    float running = 0.0f;
    int32_t best = -1;
    float best_cmnd = 1.0f;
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
        uint32_t idx = (t->ds_write_idx - total + i) & DSP_TUNER_DS_MASK;
        x[i] = t->ds_ring[idx];
    }

    for (i = W; i < total; ++i) {
        energy += x[i] * x[i];
    }
    if (energy < (5.0e-6f * (float)(total - W))) {
        *out_conf = 0.0f;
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
        if (cmnd[tau] < 0.16f) {
            while ((tau + 1u) < tau_max && cmnd[tau + 1u] < cmnd[tau]) {
                tau++;
            }
            best = (int32_t)tau;
            best_cmnd = cmnd[tau];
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
        if (min_val > 0.38f) {
            *out_conf = 0.0f;
            return 0.0f;
        }
        best = (int32_t)min_tau;
        best_cmnd = min_val;
    }

    *out_conf = dsp_clampf(1.0f - best_cmnd, 0.0f, 1.0f);

    /* Full-rate @ 48000 Hz refinement for < +-1 cent precision (28..1000 Hz) */
    center_lag = best * 8;
    lo = center_lag - 8;
    if (lo < 48) {
        lo = 48;
    }
    hi = center_lag + 8;
    if (hi > 1715) {
        hi = 1715;
    }
    n_lags = (hi - lo) + 1;
    if (n_lags > 17) {
        n_lags = 17;
    }

    for (k = 0; k < n_lags; ++k) {
        int32_t lag = lo + k;
        float e = 0.0f;
        uint32_t j;
        for (j = 0u; j < 1024u; j += 2u) {
            uint32_t i_cur = (t->write_idx - 1u - j) & DSP_TUNER_RING_MASK;
            uint32_t i_del = (t->write_idx - 1u - j - (uint32_t)lag) & DSP_TUNER_RING_MASK;
            float diff = t->ring[i_cur] - t->ring[i_del];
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

    t_best = dsp_clampf(t_best, 48.0f, 1715.0f);
    return DSP_SAMPLE_RATE / t_best;
}

void dsp_tuner_default_params(dsp_tuner_params_t *p) {
    p->a4_hz = 440.0f;
    p->mute_when_active = false;
}

void dsp_tuner_set_params(DspTuner *t, const dsp_tuner_params_t *params) {
    t->params.a4_hz = dsp_clampf(params->a4_hz, 432.0f, 445.0f);
    t->params.mute_when_active = params->mute_when_active;
}

void dsp_tuner_reset(DspTuner *t) {
    uint32_t i;
    for (i = 0u; i < DSP_TUNER_RING_SIZE; ++i) {
        t->ring[i] = 0.0f;
    }
    for (i = 0u; i < DSP_TUNER_DS_SIZE; ++i) {
        t->ds_ring[i] = 0.0f;
    }
    t->write_idx = 0u;
    t->ds_write_idx = 0u;
    t->ds_decim_cnt = 0u;
    t->yin_hop_cnt = 0u;
    dsp_biquad_set_lpf(&t->aa_lpf, 1600.0f, 0.70710678f);
    t->smoothed_freq_hz = 0.0f;

    t->result.freq_hz = 0.0f;
    t->result.midi_note = -1;
    tuner_format_note(-1, t->result.note_name);
    t->result.cents = 0.0f;
    t->result.confidence = 0.0f;
    t->result.active = false;
}

void dsp_tuner_init(DspTuner *t, const dsp_tuner_params_t *params) {
    dsp_tuner_default_params(&t->params);
    dsp_tuner_reset(t);
    if (params != NULL) {
        dsp_tuner_set_params(t, params);
    } else {
        dsp_tuner_set_params(t, &t->params);
    }
}

void dsp_tuner_process(DspTuner *t, float *buf, uint32_t num_samples) {
    uint32_t i;
    bool mute = t->params.mute_when_active;

    for (i = 0u; i < num_samples; ++i) {
        float x = dsp_sanitize(buf[i]);
        float aa;

        t->ring[t->write_idx] = x;
        t->write_idx = (t->write_idx + 1u) & DSP_TUNER_RING_MASK;

        aa = dsp_biquad_process_sample(&t->aa_lpf, x);
        t->ds_decim_cnt++;
        if (t->ds_decim_cnt >= 8u) {
            t->ds_decim_cnt = 0u;
            t->ds_ring[t->ds_write_idx] = aa;
            t->ds_write_idx = (t->ds_write_idx + 1u) & DSP_TUNER_DS_MASK;
        }

        t->yin_hop_cnt++;
        if (t->yin_hop_cnt >= 256u) {
            float conf = 0.0f;
            float f0 = tuner_estimate_yin(t, &conf);
            t->yin_hop_cnt = 0u;
            if (f0 >= 28.0f && f0 <= 1000.0f && conf > 0.5f) {
                float midi_f;
                int32_t midi;
                if (t->smoothed_freq_hz <= 0.0f ||
                    dsp_fabsf(f0 - t->smoothed_freq_hz) > 0.04f * t->smoothed_freq_hz) {
                    t->smoothed_freq_hz = f0;
                } else {
                    t->smoothed_freq_hz += 0.35f * (f0 - t->smoothed_freq_hz);
                }

                midi_f = 69.0f + 12.0f * dsp_log2f(t->smoothed_freq_hz / t->params.a4_hz);
                midi = (int32_t)(midi_f + (midi_f >= 0.0f ? 0.5f : -0.5f));
                if (midi < 0) {
                    midi = 0;
                } else if (midi > 127) {
                    midi = 127;
                }

                t->result.freq_hz = t->smoothed_freq_hz;
                t->result.midi_note = midi;
                tuner_format_note(midi, t->result.note_name);
                t->result.cents = dsp_clampf((midi_f - (float)midi) * 100.0f, -50.0f, 50.0f);
                t->result.confidence = conf;
                t->result.active = true;
            } else {
                t->result.confidence = conf;
                t->result.active = false;
            }
        }

        if (mute) {
            buf[i] = 0.0f;
        } else {
            buf[i] = x;
        }
    }
}

void dsp_tuner_get_result(const DspTuner *t, dsp_tuner_result_t *out) {
    if (out != NULL) {
        out->freq_hz = t->result.freq_hz;
        out->midi_note = t->result.midi_note;
        out->note_name[0] = t->result.note_name[0];
        out->note_name[1] = t->result.note_name[1];
        out->note_name[2] = t->result.note_name[2];
        out->note_name[3] = t->result.note_name[3];
        out->cents = t->result.cents;
        out->confidence = t->result.confidence;
        out->active = t->result.active;
    }
}
