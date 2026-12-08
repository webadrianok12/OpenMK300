#ifndef DSP_TUNER_H
#define DSP_TUNER_H

#include "dsp_math.h"
#include "dsp_types.h"

#define DSP_TUNER_RING_SIZE 4096u
#define DSP_TUNER_RING_MASK 4095u
#define DSP_TUNER_DS_SIZE 512u
#define DSP_TUNER_DS_MASK 511u

typedef struct {
    float a4_hz;           /* 432.0 .. 445.0 (default 440.0) */
    bool mute_when_active; /* true = mute output during tuning */
} dsp_tuner_params_t;

typedef struct {
    float freq_hz;
    int32_t midi_note;
    char note_name[4];
    float cents;      /* -50.0 .. +50.0 */
    float confidence; /* 0.0 .. 1.0 */
    bool active;
} dsp_tuner_result_t;

typedef struct {
    dsp_tuner_params_t params;
    dsp_tuner_result_t result;

    float ring[DSP_TUNER_RING_SIZE];
    uint32_t write_idx;
    float ds_ring[DSP_TUNER_DS_SIZE];
    uint32_t ds_write_idx;
    uint32_t ds_decim_cnt;
    uint32_t yin_hop_cnt;
    DspBiquad aa_lpf;
    float smoothed_freq_hz;
} DspTuner;

void dsp_tuner_default_params(dsp_tuner_params_t *p);
void dsp_tuner_init(DspTuner *t, const dsp_tuner_params_t *params);
void dsp_tuner_set_params(DspTuner *t, const dsp_tuner_params_t *params);
void dsp_tuner_reset(DspTuner *t);
void dsp_tuner_process(DspTuner *t, float *buf, uint32_t num_samples);
void dsp_tuner_get_result(const DspTuner *t, dsp_tuner_result_t *out);

#endif /* DSP_TUNER_H */
