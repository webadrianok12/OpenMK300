#ifndef DSP_SYNTH_H
#define DSP_SYNTH_H

#include "dsp_math.h"
#include "dsp_types.h"

#define DSP_SYNTH_RING_SIZE 4096u
#define DSP_SYNTH_RING_MASK 4095u
#define DSP_SYNTH_DS_SIZE 512u
#define DSP_SYNTH_DS_MASK 511u

typedef struct {
    float saw_level;    /* 0.0 .. 1.0: PolyBLEP sawtooth */
    float square_level; /* 0.0 .. 1.0: PolyBLEP square */
    float sub_level;    /* 0.0 .. 1.0: Sub -1 octave (f0 / 2) */
    float dry_level;    /* 0.0 .. 1.0: Parallel dry bass */
    float cutoff_hz;    /* 40.0 .. 8000.0: Base VCF cutoff */
    float resonance;    /* 0.0 .. 0.95: Ladder resonance */
    float env_amount;   /* 0.0 .. 1.0: Envelope-to-cutoff modulation */
    float env_decay_ms; /* 20.0 .. 1000.0: Envelope release time */
} dsp_synth_params_t;

typedef struct {
    dsp_synth_params_t params;

    /* Pitch tracking (YIN 8x decimated + full-rate refinement) */
    float ring[DSP_SYNTH_RING_SIZE];
    uint32_t write_idx;
    float ds_ring[DSP_SYNTH_DS_SIZE];
    uint32_t ds_write_idx;
    uint32_t ds_decim_cnt;
    uint32_t yin_hop_cnt;
    DspBiquad aa_lpf;
    float f0_hz;
    float target_f0_hz;
    bool has_pitch;

    /* Envelope follower */
    float env;
    float env_atk_coeff;
    float env_rel_coeff;

    /* Oscillators (PolyBLEP + Sub -1) */
    float phase;
    float sub_phase;
    float sub_lpf_state;

    /* 4-pole Moog Ladder VCF (2x oversampled) */
    float ladder_stage[4];
    float ladder_delay[4];
} DspBassSynth;

void dsp_synth_default_params(dsp_synth_params_t *p);
void dsp_synth_init(DspBassSynth *s, const dsp_synth_params_t *params);
void dsp_synth_set_params(DspBassSynth *s, const dsp_synth_params_t *params);
void dsp_synth_reset(DspBassSynth *s);
void dsp_synth_process(DspBassSynth *s, float *buf, uint32_t num_samples);

#endif /* DSP_SYNTH_H */
