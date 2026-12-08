#include "dsp_comp.h"

static float comp_ms_to_coeff(float ms) {
    float safe_ms = (ms > 0.2f) ? ms : 0.2f;
    float samples = safe_ms * 0.001f * DSP_SAMPLE_RATE;
    return dsp_expf(-1.0f / samples);
}

void dsp_comp_init(DspCompressor *c,
                   float threshold_db,
                   float ratio,
                   float attack_ms,
                   float release_ms,
                   float makeup_db,
                   float sc_hpf_hz,
                   float mix) {
    c->threshold_db = dsp_clampf(threshold_db, -60.0f, 0.0f);
    c->ratio = dsp_clampf(ratio, 1.0f, 20.0f);
    c->makeup_lin = dsp_db_to_lin(dsp_clampf(makeup_db, -12.0f, 24.0f));
    c->mix = dsp_clampf(mix, 0.0f, 1.0f);
    c->attack_coeff = comp_ms_to_coeff(attack_ms);
    c->release_coeff = comp_ms_to_coeff(release_ms);

    if (sc_hpf_hz > 5.0f) {
        float fc = dsp_clampf(sc_hpf_hz, 5.0f, 500.0f);
        float rc = 1.0f / (DSP_TWO_PI * fc);
        float dt = 1.0f / DSP_SAMPLE_RATE;
        c->sc_hpf_alpha = rc / (rc + dt);
        c->sc_hpf_enabled = true;
    } else {
        c->sc_hpf_alpha = 0.0f;
        c->sc_hpf_enabled = false;
    }

    dsp_comp_reset(c);
}

void dsp_comp_reset(DspCompressor *c) {
    c->sc_x_prev = 0.0f;
    c->sc_y_prev = 0.0f;
    c->env = 0.0f;
}

void dsp_comp_process(DspCompressor *c, float *buf, uint32_t num_samples) {
    uint32_t i;
    const float knee_db = 6.0f;
    const float half_knee = 3.0f;
    float slope = 1.0f - (1.0f / c->ratio);

    for (i = 0; i < num_samples; ++i) {
        float dry = dsp_sanitize(buf[i]);
        float sc_abs;
        float coeff;
        float env_db;
        float over_db;
        float gr_db = 0.0f;
        float wet;

        if (c->sc_hpf_enabled) {
            float hp = c->sc_hpf_alpha * (c->sc_y_prev + dry - c->sc_x_prev);
            float hp_abs;
            float dry_floor;
            c->sc_x_prev = dry;
            c->sc_y_prev = dsp_sanitize(hp);
            hp_abs = dsp_fabsf(c->sc_y_prev);
            dry_floor = 0.65f * dsp_fabsf(dry);
            sc_abs = (hp_abs > dry_floor) ? hp_abs : dry_floor;
        } else {
            sc_abs = dsp_fabsf(dry);
        }

        coeff = (sc_abs > c->env) ? c->attack_coeff : c->release_coeff;
        c->env = dsp_sanitize(coeff * c->env + (1.0f - coeff) * sc_abs);

        env_db = dsp_lin_to_db(c->env);
        over_db = env_db - c->threshold_db;

        if (over_db > half_knee) {
            gr_db = -slope * over_db;
        } else if (over_db > -half_knee) {
            float d = over_db + half_knee;
            gr_db = -slope * (d * d) / (2.0f * knee_db);
        }

        wet = dry * dsp_db_to_lin(gr_db) * c->makeup_lin;
        wet = dry * (1.0f - c->mix) + wet * c->mix;
        buf[i] = dsp_softclip(wet);
    }
}
