#include "dsp_gate.h"

static float ms_to_coeff(float ms) {
    float safe_ms = (ms > 0.2f) ? ms : 0.2f;
    float samples = safe_ms * 0.001f * DSP_SAMPLE_RATE;
    return dsp_expf(-1.0f / samples);
}

void dsp_gate_init(DspNoiseGate *g,
                   float open_db,
                   float close_db,
                   float attack_ms,
                   float hold_ms,
                   float release_ms,
                   float floor_db) {
    float open_c = dsp_clampf(open_db, -90.0f, 0.0f);
    float close_c = dsp_clampf(close_db, -96.0f, open_c - 1.0f);
    float floor_c = dsp_clampf(floor_db, -96.0f, 0.0f);

    g->open_lin = dsp_db_to_lin(open_c);
    g->close_lin = dsp_db_to_lin(close_c);
    g->floor_lin = dsp_db_to_lin(floor_c);
    g->env_attack_coeff = ms_to_coeff(1.0f);
    g->env_release_coeff = ms_to_coeff(15.0f);
    g->gain_attack_coeff = ms_to_coeff(attack_ms);
    g->gain_release_coeff = ms_to_coeff(release_ms);
    g->hold_samples = (uint32_t)(dsp_clampf(hold_ms, 0.0f, 2000.0f) * 0.001f * DSP_SAMPLE_RATE);
    dsp_gate_reset(g);
}

void dsp_gate_reset(DspNoiseGate *g) {
    g->env = 0.0f;
    g->gain = g->floor_lin;
    g->hold_remaining = 0u;
    g->state = DSP_GATE_CLOSED;
}

void dsp_gate_process(DspNoiseGate *g, float *buf, uint32_t num_samples) {
    uint32_t i;
    for (i = 0; i < num_samples; ++i) {
        float x = dsp_sanitize(buf[i]);
        float abs_x = dsp_fabsf(x);
        float target_gain;
        float coeff;

        if (abs_x > g->env) {
            g->env = g->env_attack_coeff * g->env + (1.0f - g->env_attack_coeff) * abs_x;
        } else {
            g->env = g->env_release_coeff * g->env + (1.0f - g->env_release_coeff) * abs_x;
        }
        g->env = dsp_sanitize(g->env);

        switch (g->state) {
            case DSP_GATE_CLOSED:
                if (g->env >= g->open_lin) {
                    g->state = DSP_GATE_OPEN;
                    g->hold_remaining = g->hold_samples;
                }
                break;
            case DSP_GATE_OPEN:
                if (g->env >= g->close_lin) {
                    g->hold_remaining = g->hold_samples;
                } else {
                    g->state = DSP_GATE_HOLD;
                }
                break;
            case DSP_GATE_HOLD:
                if (g->env >= g->close_lin) {
                    g->state = DSP_GATE_OPEN;
                    g->hold_remaining = g->hold_samples;
                } else if (g->hold_remaining > 0u) {
                    g->hold_remaining--;
                } else {
                    g->state = DSP_GATE_CLOSED;
                }
                break;
        }

        target_gain = (g->state == DSP_GATE_CLOSED) ? g->floor_lin : 1.0f;
        coeff = (target_gain > g->gain) ? g->gain_attack_coeff : g->gain_release_coeff;
        g->gain = coeff * g->gain + (1.0f - coeff) * target_gain;
        g->gain = dsp_clampf(dsp_sanitize(g->gain), g->floor_lin, 1.0f);

        buf[i] = dsp_sanitize(x * g->gain);
    }
}
