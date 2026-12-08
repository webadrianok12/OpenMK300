#include "dsp_amp_nam.h"
#include "dsp_nam_ref_model.h"

static inline float nam_fast_tanh(float x) {
    float x2;
    if (x >= 3.0f) {
        return 1.0f;
    }
    if (x <= -3.0f) {
        return -1.0f;
    }
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

static inline float nam_fast_sigmoid(float x) {
    return 0.5f * (1.0f + nam_fast_tanh(0.5f * x));
}

static void nam_biquad_set_lowshelf(DspBiquad *bq, float freq_hz, float db) {
    float a = dsp_exp2f(db * 0.08304820f); /* 10^(db/40) */
    float w0 = DSP_TWO_PI * dsp_clampf(freq_hz, 30.0f, 500.0f) / DSP_SAMPLE_RATE;
    float cosw = dsp_cosf(w0);
    float sinw = dsp_sinf(w0);
    float alpha = sinw * 0.70710678f;
    float two_sqrt_a_alpha = 2.0f * dsp_sqrtf(a) * alpha;
    float a_plus_1 = a + 1.0f;
    float a_minus_1 = a - 1.0f;
    float a0 = a_plus_1 + a_minus_1 * cosw + two_sqrt_a_alpha;
    float inv_a0 = 1.0f / (a0 + 1.0e-12f);

    bq->b0 = (a * (a_plus_1 - a_minus_1 * cosw + two_sqrt_a_alpha)) * inv_a0;
    bq->b1 = (2.0f * a * (a_minus_1 - a_plus_1 * cosw)) * inv_a0;
    bq->b2 = (a * (a_plus_1 - a_minus_1 * cosw - two_sqrt_a_alpha)) * inv_a0;
    bq->a1 = (-2.0f * (a_minus_1 + a_plus_1 * cosw)) * inv_a0;
    bq->a2 = (a_plus_1 + a_minus_1 * cosw - two_sqrt_a_alpha) * inv_a0;
    dsp_biquad_reset(bq);
}

static void nam_biquad_set_highshelf(DspBiquad *bq, float freq_hz, float db) {
    float a = dsp_exp2f(db * 0.08304820f);
    float w0 = DSP_TWO_PI * dsp_clampf(freq_hz, 1000.0f, 12000.0f) / DSP_SAMPLE_RATE;
    float cosw = dsp_cosf(w0);
    float sinw = dsp_sinf(w0);
    float alpha = sinw * 0.70710678f;
    float two_sqrt_a_alpha = 2.0f * dsp_sqrtf(a) * alpha;
    float a_plus_1 = a + 1.0f;
    float a_minus_1 = a - 1.0f;
    float a0 = a_plus_1 - a_minus_1 * cosw + two_sqrt_a_alpha;
    float inv_a0 = 1.0f / (a0 + 1.0e-12f);

    bq->b0 = (a * (a_plus_1 + a_minus_1 * cosw + two_sqrt_a_alpha)) * inv_a0;
    bq->b1 = (-2.0f * a * (a_minus_1 + a_plus_1 * cosw)) * inv_a0;
    bq->b2 = (a * (a_plus_1 + a_minus_1 * cosw - two_sqrt_a_alpha)) * inv_a0;
    bq->a1 = (2.0f * (a_minus_1 - a_plus_1 * cosw)) * inv_a0;
    bq->a2 = (a_plus_1 - a_minus_1 * cosw - two_sqrt_a_alpha) * inv_a0;
    dsp_biquad_reset(bq);
}

static void nam_biquad_set_peaking(DspBiquad *bq, float freq_hz, float q, float db) {
    float a = dsp_exp2f(db * 0.08304820f);
    float w0 = DSP_TWO_PI * dsp_clampf(freq_hz, 100.0f, 4000.0f) / DSP_SAMPLE_RATE;
    float cosw = dsp_cosf(w0);
    float alpha = dsp_sinf(w0) / (2.0f * q);
    float a0 = 1.0f + alpha / a;
    float inv_a0 = 1.0f / (a0 + 1.0e-12f);

    bq->b0 = (1.0f + alpha * a) * inv_a0;
    bq->b1 = (-2.0f * cosw) * inv_a0;
    bq->b2 = (1.0f - alpha * a) * inv_a0;
    bq->a1 = (-2.0f * cosw) * inv_a0;
    bq->a2 = (1.0f - alpha / a) * inv_a0;
    dsp_biquad_reset(bq);
}

static float nam_process_wavenet_sample(DspAmpNam *nam, float x_in) {
    uint32_t c_num = nam->channels_or_hidden;
    uint32_t k_sz = nam->kernel_size;
    uint32_t n_layers = nam->num_layers;
    uint32_t w_idx = 0u;
    float z[DSP_NAM_WN_MAX_CHANNELS];
    float skip_acc = 0.0f;
    uint32_t c;
    uint32_t l;

    /* 1. Input rechannel (1 -> C) */
    for (c = 0u; c < c_num; ++c) {
        z[c] = nam->weights[w_idx++] * x_in;
    }

    /* 2. Dilated WaveNet layers */
    for (l = 0u; l < n_layers; ++l) {
        uint32_t d = nam->dilations[l];
        uint32_t act_ch = nam->gated ? (2u * c_num) : c_num;
        float act_buf[2u * DSP_NAM_WN_MAX_CHANNELS];
        float res_buf[DSP_NAM_WN_MAX_CHANNELS];
        uint32_t tap;
        uint32_t oc;

        /* Write current z to ring at wn_ring_pos */
        for (c = 0u; c < c_num; ++c) {
            nam->wn_ring[l][nam->wn_ring_pos * c_num + c] = z[c];
        }

        /* Dilated 1D Conv: [K x C -> act_ch] */
        for (oc = 0u; oc < act_ch; ++oc) {
            act_buf[oc] = 0.0f;
        }
        for (tap = 0u; tap < k_sz; ++tap) {
            uint32_t offset = (k_sz - 1u - tap) * d;
            uint32_t rpos = (nam->wn_ring_pos + DSP_NAM_WN_RING_LEN - offset) & DSP_NAM_WN_RING_MASK;
            const float *xin_tap = &nam->wn_ring[l][rpos * c_num];
            for (oc = 0u; oc < act_ch; ++oc) {
                float sum = 0.0f;
                for (c = 0u; c < c_num; ++c) {
                    sum += nam->weights[w_idx++] * xin_tap[c];
                }
                act_buf[oc] += sum;
            }
        }
        /* Conv bias */
        for (oc = 0u; oc < act_ch; ++oc) {
            act_buf[oc] += nam->weights[w_idx++];
        }
        /* Condition 1x1 (1 -> act_ch) */
        for (oc = 0u; oc < act_ch; ++oc) {
            act_buf[oc] += nam->weights[w_idx++] * x_in;
        }

        /* Activation */
        if (nam->gated) {
            for (c = 0u; c < c_num; ++c) {
                act_buf[c] = nam_fast_tanh(act_buf[c]) * nam_fast_sigmoid(act_buf[c_num + c]);
            }
        } else {
            for (c = 0u; c < c_num; ++c) {
                act_buf[c] = nam_fast_tanh(act_buf[c]);
            }
        }

        /* 1x1 Residual + Skip (C -> C) + Skip (C -> 1) */
        for (oc = 0u; oc < c_num; ++oc) {
            float sum = 0.0f;
            for (c = 0u; c < c_num; ++c) {
                sum += nam->weights[w_idx++] * act_buf[c];
            }
            res_buf[oc] = sum;
        }
        for (oc = 0u; oc < c_num; ++oc) {
            z[oc] += res_buf[oc] + nam->weights[w_idx++];
        }

        /* Skip projection to scalar head */
        {
            float sk = 0.0f;
            for (c = 0u; c < c_num; ++c) {
                sk += nam->weights[w_idx++] * act_buf[c];
            }
            sk += nam->weights[w_idx++];
            skip_acc += sk;
        }
    }

    nam->wn_ring_pos = (nam->wn_ring_pos + 1u) & DSP_NAM_WN_RING_MASK;

    /* Head scale + bias */
    {
        float head_scale = nam->weights[w_idx++];
        float head_bias = nam->weights[w_idx++];
        return dsp_sanitize(skip_acc * head_scale + head_bias);
    }
}

static float nam_process_lstm_sample(DspAmpNam *nam, float x_in) {
    uint32_t h_sz = nam->channels_or_hidden;
    uint32_t n_layers = nam->num_layers;
    uint32_t w_idx = 0u;
    float layer_in[DSP_NAM_LSTM_MAX_HIDDEN];
    uint32_t in_dim = 1u;
    uint32_t l;
    uint32_t i;
    uint32_t j;
    float out = 0.0f;

    layer_in[0] = x_in;

    for (l = 0u; l < n_layers; ++l) {
        float gates[4u * DSP_NAM_LSTM_MAX_HIDDEN];
        uint32_t g_total = 4u * h_sz;

        /* W_ih * x */
        for (i = 0u; i < g_total; ++i) {
            float sum = 0.0f;
            for (j = 0u; j < in_dim; ++j) {
                sum += nam->weights[w_idx++] * layer_in[j];
            }
            gates[i] = sum;
        }
        /* W_hh * h_prev */
        for (i = 0u; i < g_total; ++i) {
            float sum = 0.0f;
            for (j = 0u; j < h_sz; ++j) {
                sum += nam->weights[w_idx++] * nam->lstm_h[l][j];
            }
            gates[i] += sum;
        }
        /* Combined bias (bias_ih + bias_hh) */
        for (i = 0u; i < g_total; ++i) {
            gates[i] += nam->weights[w_idx++];
        }

        /* PyTorch LSTM gate order: i (0), f (1), g (2), o (3) */
        for (i = 0u; i < h_sz; ++i) {
            float gi = nam_fast_sigmoid(gates[i]);
            float gf = nam_fast_sigmoid(gates[h_sz + i]);
            float gg = nam_fast_tanh(gates[2u * h_sz + i]);
            float go = nam_fast_sigmoid(gates[3u * h_sz + i]);
            float c_new = dsp_sanitize(gf * nam->lstm_c[l][i] + gi * gg);
            float h_new = dsp_sanitize(go * nam_fast_tanh(c_new));
            nam->lstm_c[l][i] = c_new;
            nam->lstm_h[l][i] = h_new;
            layer_in[i] = h_new;
        }
        in_dim = h_sz;
    }

    /* Linear head: H -> 1 + bias */
    for (i = 0u; i < h_sz; ++i) {
        out += nam->weights[w_idx++] * nam->lstm_h[n_layers - 1u][i];
    }
    out += nam->weights[w_idx++];
    return dsp_sanitize(out);
}

void dsp_amp_nam_default_params(dsp_amp_nam_params_t *p) {
    p->input_gain_db = 0.0f;
    p->bass_db = 0.0f;
    p->mid_db = 0.0f;
    p->treble_db = 0.0f;
    p->output_db = 0.0f;
    p->mix = 1.0f;
}

void dsp_amp_nam_set_params(DspAmpNam *nam, const dsp_amp_nam_params_t *params) {
    nam->params.input_gain_db = dsp_clampf(params->input_gain_db, -18.0f, 18.0f);
    nam->params.bass_db = dsp_clampf(params->bass_db, -12.0f, 12.0f);
    nam->params.mid_db = dsp_clampf(params->mid_db, -12.0f, 12.0f);
    nam->params.treble_db = dsp_clampf(params->treble_db, -12.0f, 12.0f);
    nam->params.output_db = dsp_clampf(params->output_db, -18.0f, 18.0f);
    nam->params.mix = dsp_clampf(params->mix, 0.0f, 1.0f);

    nam->in_gain_lin = dsp_db_to_lin(nam->params.input_gain_db);
    nam->out_gain_lin = dsp_db_to_lin(nam->params.output_db);

    if (dsp_fabsf(nam->params.bass_db) > 0.05f ||
        dsp_fabsf(nam->params.mid_db) > 0.05f ||
        dsp_fabsf(nam->params.treble_db) > 0.05f) {
        nam->use_tonestack = true;
        nam_biquad_set_lowshelf(&nam->eq_bass, 100.0f, nam->params.bass_db);
        nam_biquad_set_peaking(&nam->eq_mid, 500.0f, 0.8f, nam->params.mid_db);
        nam_biquad_set_highshelf(&nam->eq_treble, 2800.0f, nam->params.treble_db);
    } else {
        nam->use_tonestack = false;
        dsp_biquad_set_unity(&nam->eq_bass);
        dsp_biquad_set_unity(&nam->eq_mid);
        dsp_biquad_set_unity(&nam->eq_treble);
    }
}

void dsp_amp_nam_reset(DspAmpNam *nam) {
    uint32_t l;
    uint32_t i;
    for (l = 0u; l < DSP_NAM_WN_MAX_LAYERS; ++l) {
        for (i = 0u; i < (DSP_NAM_WN_RING_LEN * DSP_NAM_WN_MAX_CHANNELS); ++i) {
            nam->wn_ring[l][i] = 0.0f;
        }
    }
    nam->wn_ring_pos = 0u;
    for (l = 0u; l < DSP_NAM_LSTM_MAX_LAYERS; ++l) {
        for (i = 0u; i < DSP_NAM_LSTM_MAX_HIDDEN; ++i) {
            nam->lstm_h[l][i] = 0.0f;
            nam->lstm_c[l][i] = 0.0f;
        }
    }
    dsp_biquad_reset(&nam->eq_bass);
    dsp_biquad_reset(&nam->eq_mid);
    dsp_biquad_reset(&nam->eq_treble);
}

bool dsp_amp_nam_load_model(DspAmpNam *nam, const dsp_nam_model_t *model) {
    uint32_t i;
    if (model == NULL || model->num_weights == 0u || model->num_weights > DSP_NAM_MAX_WEIGHTS) {
        return false;
    }
    if (model->arch == DSP_NAM_ARCH_WAVENET) {
        if (model->num_layers == 0u || model->num_layers > DSP_NAM_WN_MAX_LAYERS ||
            model->channels_or_hidden == 0u || model->channels_or_hidden > DSP_NAM_WN_MAX_CHANNELS ||
            model->kernel_size == 0u || model->kernel_size > DSP_NAM_WN_MAX_KERNEL) {
            return false;
        }
        for (i = 0u; i < model->num_layers; ++i) {
            if (model->dilations[i] == 0u || model->dilations[i] * (model->kernel_size - 1u) >= DSP_NAM_WN_RING_LEN) {
                return false;
            }
            nam->dilations[i] = model->dilations[i];
        }
    } else if (model->arch == DSP_NAM_ARCH_LSTM) {
        if (model->num_layers == 0u || model->num_layers > DSP_NAM_LSTM_MAX_LAYERS ||
            model->channels_or_hidden == 0u || model->channels_or_hidden > DSP_NAM_LSTM_MAX_HIDDEN) {
            return false;
        }
    } else {
        return false;
    }

    nam->arch = model->arch;
    nam->num_layers = model->num_layers;
    nam->channels_or_hidden = model->channels_or_hidden;
    nam->kernel_size = model->kernel_size;
    nam->gated = model->gated;
    nam->num_weights = model->num_weights;
    for (i = 0u; i < model->num_weights; ++i) {
        nam->weights[i] = dsp_sanitize(model->weights[i]);
    }
    dsp_amp_nam_reset(nam);
    return true;
}

void dsp_amp_nam_load_default_bass_drive(DspAmpNam *nam) {
    dsp_nam_model_t m;
    uint32_t i;
    m.arch = DSP_NAM_ARCH_WAVENET;
    m.num_layers = DSP_NAM_REF_NUM_LAYERS;
    m.channels_or_hidden = DSP_NAM_REF_CHANNELS;
    m.kernel_size = DSP_NAM_REF_KERNEL_SIZE;
    m.gated = DSP_NAM_REF_GATED;
    for (i = 0u; i < m.num_layers; ++i) {
        m.dilations[i] = k_dsp_nam_ref_dilations[i];
    }
    m.num_weights = DSP_NAM_REF_NUM_WEIGHTS;
    for (i = 0u; i < m.num_weights; ++i) {
        m.weights[i] = k_dsp_nam_ref_weights[i];
    }
    dsp_amp_nam_load_model(nam, &m);
}

void dsp_amp_nam_init(DspAmpNam *nam, const dsp_amp_nam_params_t *params) {
    dsp_amp_nam_default_params(&nam->params);
    if (params != NULL) {
        dsp_amp_nam_set_params(nam, params);
    } else {
        dsp_amp_nam_set_params(nam, &nam->params);
    }
    dsp_amp_nam_load_default_bass_drive(nam);
}

void dsp_amp_nam_process(DspAmpNam *nam, float *buf, uint32_t num_samples) {
    uint32_t i;
    float in_g = nam->in_gain_lin;
    float out_g = nam->out_gain_lin;
    float mix = nam->params.mix;
    float dry_mix = 1.0f - mix;

    for (i = 0u; i < num_samples; ++i) {
        float dry = dsp_sanitize(buf[i]);
        float x = dsp_clampf(dry * in_g, -4.0f, 4.0f);
        float wet;
        float out;

        if (nam->arch == DSP_NAM_ARCH_WAVENET) {
            wet = nam_process_wavenet_sample(nam, x);
        } else if (nam->arch == DSP_NAM_ARCH_LSTM) {
            wet = nam_process_lstm_sample(nam, x);
        } else {
            wet = x;
        }

        if (nam->use_tonestack) {
            wet = dsp_biquad_process_sample(&nam->eq_bass, wet);
            wet = dsp_biquad_process_sample(&nam->eq_mid, wet);
            wet = dsp_biquad_process_sample(&nam->eq_treble, wet);
        }

        wet = dsp_softclip(wet * out_g);
        out = dry * dry_mix + wet * mix;
        buf[i] = dsp_clampf(dsp_sanitize(out), -0.985f, 0.985f);
    }
}
