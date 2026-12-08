#include "dsp_cab_ir.h"

/* Pure C99 freestanding KissFFT-style radix-2 complex FFT (N = 128, static buffers only). */
static void cab_fft_init_twiddles(dsp_cpx_t *tw) {
    uint32_t k;
    for (k = 0u; k < (DSP_CAB_IR_FFT_SIZE / 2u); ++k) {
        float angle = -DSP_TWO_PI * (float)k / (float)DSP_CAB_IR_FFT_SIZE;
        tw[k].re = dsp_cosf(angle);
        tw[k].im = dsp_sinf(angle);
    }
}

static void cab_fft_exec(const dsp_cpx_t *tw, dsp_cpx_t *buf, bool inverse) {
    uint32_t n = DSP_CAB_IR_FFT_SIZE;
    uint32_t i;
    uint32_t j = 0u;
    uint32_t len;

    /* Bit-reversal permutation */
    for (i = 1u; i < n; ++i) {
        uint32_t bit = n >> 1u;
        while (j & bit) {
            j ^= bit;
            bit >>= 1u;
        }
        j ^= bit;
        if (i < j) {
            dsp_cpx_t tmp = buf[i];
            buf[i] = buf[j];
            buf[j] = tmp;
        }
    }

    /* Iterative Cooley-Tukey radix-2 stages */
    for (len = 2u; len <= n; len <<= 1u) {
        uint32_t half = len >> 1u;
        uint32_t step = n / len;
        uint32_t start;
        for (start = 0u; start < n; start += len) {
            uint32_t k;
            for (k = 0u; k < half; ++k) {
                dsp_cpx_t w = tw[k * step];
                float wr = w.re;
                float wi = inverse ? -w.im : w.im;
                dsp_cpx_t u = buf[start + k];
                dsp_cpx_t v = buf[start + k + half];
                float tr = v.re * wr - v.im * wi;
                float ti = v.re * wi + v.im * wr;
                buf[start + k].re = u.re + tr;
                buf[start + k].im = u.im + ti;
                buf[start + k + half].re = u.re - tr;
                buf[start + k + half].im = u.im - ti;
            }
        }
    }

    if (inverse) {
        float inv_n = 1.0f / (float)n;
        for (i = 0u; i < n; ++i) {
            buf[i].re = dsp_sanitize(buf[i].re * inv_n);
            buf[i].im = dsp_sanitize(buf[i].im * inv_n);
        }
    }
}

void dsp_cab_ir_default_params(dsp_cab_ir_params_t *p) {
    p->hpf_hz = 35.0f;
    p->lpf_hz = 6500.0f;
    p->mix = 1.0f;
    p->level_db = 0.0f;
}

void dsp_cab_ir_set_params(DspCabIR *cab, const dsp_cab_ir_params_t *params) {
    cab->params.mix = dsp_clampf(params->mix, 0.0f, 1.0f);
    cab->params.level_db = dsp_clampf(params->level_db, -12.0f, 12.0f);
    cab->level_lin = dsp_db_to_lin(cab->params.level_db);

    if (params->hpf_hz > 0.0f) {
        cab->params.hpf_hz = dsp_clampf(params->hpf_hz, 20.0f, 200.0f);
        cab->use_hpf = true;
        dsp_biquad_set_hpf(&cab->hpf, cab->params.hpf_hz, 0.70710678f);
    } else {
        cab->params.hpf_hz = 0.0f;
        cab->use_hpf = false;
        dsp_biquad_set_unity(&cab->hpf);
    }

    if (params->lpf_hz > 0.0f) {
        cab->params.lpf_hz = dsp_clampf(params->lpf_hz, 2000.0f, 16000.0f);
        cab->use_lpf = true;
        dsp_biquad_set_lpf(&cab->lpf, cab->params.lpf_hz, 0.70710678f);
    } else {
        cab->params.lpf_hz = 0.0f;
        cab->use_lpf = false;
        dsp_biquad_set_unity(&cab->lpf);
    }
}

void dsp_cab_ir_reset(DspCabIR *cab) {
    uint32_t p;
    uint32_t i;
    for (p = 0u; p < DSP_CAB_IR_MAX_PARTITIONS; ++p) {
        for (i = 0u; i < DSP_CAB_IR_FFT_SIZE; ++i) {
            cab->fdl[p][i].re = 0.0f;
            cab->fdl[p][i].im = 0.0f;
        }
    }
    cab->fdl_idx = 0u;
    for (i = 0u; i < DSP_CAB_IR_BLOCK_SIZE; ++i) {
        cab->in_prev[i] = 0.0f;
        cab->out_buf[i] = 0.0f;
        cab->dry_buf[i] = 0.0f;
    }
    cab->block_pos = 0u;
    dsp_biquad_reset(&cab->hpf);
    dsp_biquad_reset(&cab->lpf);
}

void dsp_cab_ir_load(DspCabIR *cab, const float *ir, uint32_t ir_len) {
    uint32_t len = ir_len;
    uint32_t p;
    uint32_t i;
    float energy = 0.0f;
    float abs_sum = 0.0f;
    float denom;
    float scale = 1.0f;

    for (p = 0u; p < DSP_CAB_IR_MAX_PARTITIONS; ++p) {
        for (i = 0u; i < DSP_CAB_IR_FFT_SIZE; ++i) {
            cab->ir_parts[p][i].re = 0.0f;
            cab->ir_parts[p][i].im = 0.0f;
        }
    }

    if (ir == NULL || len == 0u) {
        cab->ir_parts[0][0].re = 1.0f;
        cab->num_partitions = 1u;
        cab_fft_exec(cab->twiddles, cab->ir_parts[0], false);
        dsp_cab_ir_reset(cab);
        return;
    }

    if (len > DSP_CAB_IR_MAX_SAMPLES) {
        len = DSP_CAB_IR_MAX_SAMPLES;
    }

    for (i = 0u; i < len; ++i) {
        float v = dsp_sanitize(ir[i]);
        energy += v * v;
        abs_sum += dsp_fabsf(v);
    }
    denom = dsp_sqrtf(energy);
    if (0.35f * abs_sum > denom) {
        denom = 0.35f * abs_sum;
    }
    if (denom > 1.0e-12f) {
        scale = 1.0f / denom;
    }

    cab->num_partitions = (len + DSP_CAB_IR_BLOCK_SIZE - 1u) / DSP_CAB_IR_BLOCK_SIZE;
    if (cab->num_partitions > DSP_CAB_IR_MAX_PARTITIONS) {
        cab->num_partitions = DSP_CAB_IR_MAX_PARTITIONS;
    }

    for (p = 0u; p < cab->num_partitions; ++p) {
        uint32_t base = p * DSP_CAB_IR_BLOCK_SIZE;
        for (i = 0u; i < DSP_CAB_IR_BLOCK_SIZE; ++i) {
            uint32_t idx = base + i;
            if (idx < len) {
                cab->ir_parts[p][i].re = dsp_sanitize(ir[idx]) * scale;
            } else {
                cab->ir_parts[p][i].re = 0.0f;
            }
            cab->ir_parts[p][i].im = 0.0f;
        }
        for (i = DSP_CAB_IR_BLOCK_SIZE; i < DSP_CAB_IR_FFT_SIZE; ++i) {
            cab->ir_parts[p][i].re = 0.0f;
            cab->ir_parts[p][i].im = 0.0f;
        }
        cab_fft_exec(cab->twiddles, cab->ir_parts[p], false);
    }

    dsp_cab_ir_reset(cab);
}

void dsp_cab_ir_load_default_bass_cab(DspCabIR *cab) {
    /* Synthetic 4x10/8x10 bass cabinet IR (1024 samples @ 48 kHz) */
    float ir[1024];
    uint32_t i;
    for (i = 0u; i < 1024u; ++i) {
        float t = (float)i / DSP_SAMPLE_RATE;
        /* Resonant body (95 Hz & 240 Hz) + tweeter/cone breakup (1.8 kHz) + damped tail */
        float env_low = dsp_expf(-t * 140.0f);
        float env_mid = dsp_expf(-t * 280.0f);
        float env_hi = dsp_expf(-t * 650.0f);
        float s = 0.55f * env_low * dsp_cosf(DSP_TWO_PI * 95.0f * t)
                + 0.30f * env_mid * dsp_sinf(DSP_TWO_PI * 240.0f * t)
                + 0.15f * env_hi * dsp_cosf(DSP_TWO_PI * 1850.0f * t);
        if (i == 0u) {
            s += 0.35f;
        } else if (i == 7u) {
            s -= 0.12f;
        }
        ir[i] = s;
    }
    dsp_cab_ir_load(cab, ir, 1024u);
}

void dsp_cab_ir_init(DspCabIR *cab, const dsp_cab_ir_params_t *params) {
    cab_fft_init_twiddles(cab->twiddles);
    dsp_cab_ir_default_params(&cab->params);
    if (params != NULL) {
        dsp_cab_ir_set_params(cab, params);
    } else {
        dsp_cab_ir_set_params(cab, &cab->params);
    }
    dsp_cab_ir_load_default_bass_cab(cab);
}

static void cab_process_partition_block(DspCabIR *cab, const float *in_block) {
    dsp_cpx_t acc[DSP_CAB_IR_FFT_SIZE];
    uint32_t i;
    uint32_t p;

    /* Overlap-Save: [prev 64 samples | new 64 samples] -> 128-point FFT */
    for (i = 0u; i < DSP_CAB_IR_BLOCK_SIZE; ++i) {
        cab->fdl[cab->fdl_idx][i].re = cab->in_prev[i];
        cab->fdl[cab->fdl_idx][i].im = 0.0f;
        cab->fdl[cab->fdl_idx][DSP_CAB_IR_BLOCK_SIZE + i].re = in_block[i];
        cab->fdl[cab->fdl_idx][DSP_CAB_IR_BLOCK_SIZE + i].im = 0.0f;
        cab->in_prev[i] = in_block[i];
    }

    cab_fft_exec(cab->twiddles, cab->fdl[cab->fdl_idx], false);

    for (i = 0u; i < DSP_CAB_IR_FFT_SIZE; ++i) {
        acc[i].re = 0.0f;
        acc[i].im = 0.0f;
    }

    for (p = 0u; p < cab->num_partitions; ++p) {
        uint32_t idx = (cab->fdl_idx + DSP_CAB_IR_MAX_PARTITIONS - p) % DSP_CAB_IR_MAX_PARTITIONS;
        const dsp_cpx_t *x_spec = cab->fdl[idx];
        const dsp_cpx_t *h_spec = cab->ir_parts[p];
        for (i = 0u; i < DSP_CAB_IR_FFT_SIZE; ++i) {
            float xr = x_spec[i].re;
            float xi = x_spec[i].im;
            float hr = h_spec[i].re;
            float hi = h_spec[i].im;
            acc[i].re += xr * hr - xi * hi;
            acc[i].im += xr * hi + xi * hr;
        }
    }

    cab_fft_exec(cab->twiddles, acc, true);

    /* Overlap-Save keeps the second 64 samples (without circular aliasing) */
    for (i = 0u; i < DSP_CAB_IR_BLOCK_SIZE; ++i) {
        cab->out_buf[i] = dsp_sanitize(acc[DSP_CAB_IR_BLOCK_SIZE + i].re);
    }

    cab->fdl_idx = (cab->fdl_idx + 1u) % DSP_CAB_IR_MAX_PARTITIONS;
}

void dsp_cab_ir_process(DspCabIR *cab, float *buf, uint32_t num_samples) {
    uint32_t pos = 0u;
    float mix = cab->params.mix;
    float dry_mix = 1.0f - mix;
    float lvl = cab->level_lin;

    while (pos < num_samples) {
        uint32_t chunk = num_samples - pos;
        uint32_t i;
        if (chunk > DSP_CAB_IR_BLOCK_SIZE) {
            chunk = DSP_CAB_IR_BLOCK_SIZE;
        }

        for (i = 0u; i < chunk; ++i) {
            cab->dry_buf[i] = dsp_sanitize(buf[pos + i]);
        }
        for (i = chunk; i < DSP_CAB_IR_BLOCK_SIZE; ++i) {
            cab->dry_buf[i] = 0.0f;
        }

        cab_process_partition_block(cab, cab->dry_buf);

        for (i = 0u; i < chunk; ++i) {
            float dry = cab->dry_buf[i];
            float wet = cab->out_buf[i] * lvl;
            float out;

            if (cab->use_hpf) {
                wet = dsp_biquad_process_sample(&cab->hpf, wet);
            }
            if (cab->use_lpf) {
                wet = dsp_biquad_process_sample(&cab->lpf, wet);
            }

            out = dry * dry_mix + wet * mix;
            buf[pos + i] = dsp_clampf(dsp_sanitize(out), -0.985f, 0.985f);
        }

        pos += chunk;
    }
}
