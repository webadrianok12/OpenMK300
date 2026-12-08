#ifndef DSP_PITCH_H
#define DSP_PITCH_H

#include "dsp_math.h"
#include "dsp_types.h"

#define DSP_PITCH_RING_SIZE 4096u
#define DSP_PITCH_RING_MASK 4095u
#define DSP_PITCH_DS_SIZE 512u
#define DSP_PITCH_DS_MASK 511u

typedef struct {
    int8_t semitones; /* -12 .. +12 */
    float cents;      /* -50.0 .. +50.0 */
    float mix;        /* 0.0 .. 1.0 */
    float tone_hz;    /* LPF musical na saida wet */
} dsp_pitch_params_t;

typedef struct {
    dsp_pitch_params_t params;
    float pitch_ratio;

    float ring[DSP_PITCH_RING_SIZE];
    uint32_t write_idx;
    float ds_ring[DSP_PITCH_DS_SIZE];
    uint32_t ds_write_idx;
    uint32_t ds_decim_cnt;
    uint32_t yin_hop_cnt;
    DspBiquad aa_lpf;
    float period_t0;

    float delay_a;
    float delay_b;
    uint32_t pos;
    uint32_t hop;
    bool a_fading_out;
    DspBiquad tone_lpf;
} DspPitchShifter;

void dsp_pitch_default_params(dsp_pitch_params_t *p);
void dsp_pitch_init(DspPitchShifter *p, const dsp_pitch_params_t *params);
void dsp_pitch_set_params(DspPitchShifter *p, const dsp_pitch_params_t *params);
void dsp_pitch_reset(DspPitchShifter *p);
void dsp_pitch_process(DspPitchShifter *p, float *buf, uint32_t num_samples);

#endif /* DSP_PITCH_H */
