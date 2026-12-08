#include "dsp_chain.h"

void dsp_gain_eq_init(DspGainEq *ge, float gain_lin, bool enable_eq, float lpf_hz) {
    ge->gain_lin = gain_lin;
    ge->enable_eq = enable_eq;
    if (enable_eq) {
        dsp_biquad_set_lpf(&ge->eq, lpf_hz, 0.70710678f);
    } else {
        dsp_biquad_set_unity(&ge->eq);
    }
}

static void gain_eq_process(DspGainEq *ge, float *buf, uint32_t n) {
    uint32_t i;
    float g = ge->gain_lin;
    if (ge->enable_eq) {
        for (i = 0; i < n; ++i) {
            buf[i] = dsp_biquad_process_sample(&ge->eq, buf[i]) * g;
        }
    } else {
        for (i = 0; i < n; ++i) {
            buf[i] *= g;
        }
    }
}

static void process_block_64(DspChain *chain, float *buf, uint32_t n) {
    uint32_t s;
    uint32_t i;
    bool in_split = false;

    for (i = 0; i < n; ++i) {
        buf[i] = dsp_sanitize(buf[i]);
    }

    for (s = 0; s < DSP_MAX_SLOTS; ++s) {
        DspSlot *slot = &chain->slots[s];
        if (slot->bypassed || slot->type == DSP_SLOT_EMPTY) {
            continue;
        }
        switch (slot->type) {
            case DSP_SLOT_GAIN_EQ:
                gain_eq_process(&slot->params.gain_eq, buf, n);
                break;
            case DSP_SLOT_NOISE_GATE:
                dsp_gate_process(&slot->params.gate, buf, n);
                break;
            case DSP_SLOT_COMPRESSOR:
                dsp_comp_process(&slot->params.comp, buf, n);
                break;
            case DSP_SLOT_SUB_OCTAVER:
                dsp_octaver_process(&slot->params.octaver, buf, n);
                break;
            case DSP_SLOT_PITCH_SHIFTER:
                dsp_pitch_process(&slot->params.pitch, buf, n);
                break;
            case DSP_SLOT_BASS_SYNTH:
                dsp_synth_process(&slot->params.synth, buf, n);
                break;
            case DSP_SLOT_CAB_IR:
                dsp_cab_ir_process(&slot->params.cab_ir, buf, n);
                break;
            case DSP_SLOT_AMP_NAM:
                dsp_amp_nam_process(&slot->params.amp_nam, buf, n);
                break;
            case DSP_SLOT_TUNER:
                dsp_tuner_process(&slot->params.tuner, buf, n);
                break;
            case DSP_SLOT_SPLIT:
                for (i = 0; i < n; ++i) {
                    chain->split_in[i] = buf[i];
                }
                in_split = true;
                break;
            case DSP_SLOT_BRANCH_B:
                if (in_split) {
                    for (i = 0; i < n; ++i) {
                        chain->branch_a[i] = buf[i];
                        buf[i] = chain->split_in[i];
                    }
                }
                break;
            case DSP_SLOT_MERGE:
                if (in_split) {
                    float mix_b = dsp_clampf(slot->params.merge.mix_b, 0.0f, 1.0f);
                    float mix_a = 1.0f - mix_b;
                    float sign_b = slot->params.merge.invert_phase_b ? -1.0f : 1.0f;
                    for (i = 0; i < n; ++i) {
                        buf[i] = dsp_sanitize(chain->branch_a[i] * mix_a + buf[i] * (mix_b * sign_b));
                    }
                    in_split = false;
                }
                break;
            default:
                break;
        }
    }
}

void dsp_chain_init(DspChain *chain) {
    uint32_t i;
    for (i = 0; i < DSP_MAX_SLOTS; ++i) {
        chain->slots[i].type = DSP_SLOT_EMPTY;
        chain->slots[i].bypassed = false;
    }
    for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
        chain->split_in[i] = 0.0f;
        chain->branch_a[i] = 0.0f;
    }
}

void dsp_chain_reset(DspChain *chain) {
    uint32_t i;
    for (i = 0; i < DSP_MAX_SLOTS; ++i) {
        if (chain->slots[i].type == DSP_SLOT_GAIN_EQ) {
            dsp_biquad_reset(&chain->slots[i].params.gain_eq.eq);
        } else if (chain->slots[i].type == DSP_SLOT_NOISE_GATE) {
            dsp_gate_reset(&chain->slots[i].params.gate);
        } else if (chain->slots[i].type == DSP_SLOT_COMPRESSOR) {
            dsp_comp_reset(&chain->slots[i].params.comp);
        } else if (chain->slots[i].type == DSP_SLOT_SUB_OCTAVER) {
            dsp_octaver_reset(&chain->slots[i].params.octaver);
        } else if (chain->slots[i].type == DSP_SLOT_PITCH_SHIFTER) {
            dsp_pitch_reset(&chain->slots[i].params.pitch);
        } else if (chain->slots[i].type == DSP_SLOT_BASS_SYNTH) {
            dsp_synth_reset(&chain->slots[i].params.synth);
        } else if (chain->slots[i].type == DSP_SLOT_CAB_IR) {
            dsp_cab_ir_reset(&chain->slots[i].params.cab_ir);
        } else if (chain->slots[i].type == DSP_SLOT_AMP_NAM) {
            dsp_amp_nam_reset(&chain->slots[i].params.amp_nam);
        } else if (chain->slots[i].type == DSP_SLOT_TUNER) {
            dsp_tuner_reset(&chain->slots[i].params.tuner);
        }
    }
    for (i = 0; i < DSP_BLOCK_SIZE; ++i) {
        chain->split_in[i] = 0.0f;
        chain->branch_a[i] = 0.0f;
    }
}

void dsp_chain_process(DspChain *chain, float *buf, uint32_t num_samples) {
    uint32_t pos = 0;
    while (pos < num_samples) {
        uint32_t chunk = num_samples - pos;
        if (chunk > DSP_BLOCK_SIZE) {
            chunk = DSP_BLOCK_SIZE;
        }
        process_block_64(chain, buf + pos, chunk);
        pos += chunk;
    }
}
