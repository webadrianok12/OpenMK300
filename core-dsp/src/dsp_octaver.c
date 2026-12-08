#include "dsp_octaver.h"

void dsp_octaver_init(DspSubOctaver *o,
                      float dry_level,
                      float sub1_level,
                      float sub2_level,
                      float tone_hz) {
    o->dry_level = dsp_clampf(dry_level, 0.0f, 2.0f);
    o->sub1_level = dsp_clampf(sub1_level, 0.0f, 2.0f);
    o->sub2_level = dsp_clampf(sub2_level, 0.0f, 2.0f);
    o->tone_hz = dsp_clampf(tone_hz, 120.0f, 500.0f);

    /* 2-pole cascaded LPF @ 170 Hz isolates bass fundamental for OC-2 tracking */
    o->det_alpha = 1.0f - dsp_expf(-DSP_TWO_PI * 170.0f / DSP_SAMPLE_RATE);
    /* 2-pole cascaded tone LPF rounds Sub -1 / Sub -2 square waves */
    o->out_alpha = 1.0f - dsp_expf(-DSP_TWO_PI * o->tone_hz / DSP_SAMPLE_RATE);
    /* Fast envelope follower (0.4 ms attack, 10 ms release) preserves low latency */
    o->env_atk = dsp_expf(-1.0f / (0.0004f * DSP_SAMPLE_RATE));
    o->env_rel = dsp_expf(-1.0f / (0.010f * DSP_SAMPLE_RATE));
    /* 15 Hz DC blocker removes offset before zero-crossing detector */
    o->dc_r = 1.0f - (DSP_TWO_PI * 15.0f / DSP_SAMPLE_RATE);
    /* Locks out harmonics > 300 Hz while tracking 41..250 Hz fundamentals */
    o->min_period_samples = 160u;

    dsp_octaver_reset(o);
}

void dsp_octaver_reset(DspSubOctaver *o) {
    o->dc_x_prev = 0.0f;
    o->dc_y_prev = 0.0f;
    o->det_s1 = 0.0f;
    o->det_s2 = 0.0f;
    o->out1_s1 = 0.0f;
    o->out1_s2 = 0.0f;
    o->out2_s1 = 0.0f;
    o->out2_s2 = 0.0f;
    o->env = 0.0f;
    o->sub1_sign = 1.0f;
    o->sub2_sign = 1.0f;
    o->since_trig = o->min_period_samples;
    o->schmitt_high = false;
}

void dsp_octaver_process(DspSubOctaver *o, float *buf, uint32_t num_samples) {
    uint32_t i;

    for (i = 0; i < num_samples; ++i) {
        float dry = dsp_sanitize(buf[i]);
        float abs_dry = dsp_fabsf(dry);
        float env_coeff = (abs_dry > o->env) ? o->env_atk : o->env_rel;
        float dc_y;
        float hyst;
        float wet_sub;

        o->env = dsp_sanitize(env_coeff * o->env + (1.0f - env_coeff) * abs_dry);

        dc_y = dsp_sanitize(dry - o->dc_x_prev + o->dc_r * o->dc_y_prev);
        o->dc_x_prev = dry;
        o->dc_y_prev = dc_y;

        o->det_s1 = dsp_sanitize(o->det_s1 + o->det_alpha * (dc_y - o->det_s1));
        o->det_s2 = dsp_sanitize(o->det_s2 + o->det_alpha * (o->det_s1 - o->det_s2));

        hyst = 0.12f * o->env;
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

        o->out1_s1 = dsp_sanitize(o->out1_s1 + o->out_alpha * (o->sub1_sign - o->out1_s1));
        o->out1_s2 = dsp_sanitize(o->out1_s2 + o->out_alpha * (o->out1_s1 - o->out1_s2));
        o->out2_s1 = dsp_sanitize(o->out2_s1 + o->out_alpha * (o->sub2_sign - o->out2_s1));
        o->out2_s2 = dsp_sanitize(o->out2_s2 + o->out_alpha * (o->out2_s1 - o->out2_s2));

        wet_sub = (o->sub1_level * o->out1_s2 + o->sub2_level * o->out2_s2) * o->env * 1.15f;
        buf[i] = dsp_softclip(o->dry_level * dry + wet_sub);
    }
}
