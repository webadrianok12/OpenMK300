#ifndef DSP_AMP_NAM_H
#define DSP_AMP_NAM_H

#include "dsp_math.h"
#include "dsp_types.h"

#define DSP_NAM_MAX_WEIGHTS 16384u /* 64 KB static weight budget */
#define DSP_NAM_WN_MAX_LAYERS 16u
#define DSP_NAM_WN_MAX_CHANNELS 8u
#define DSP_NAM_WN_MAX_KERNEL 3u
#define DSP_NAM_WN_RING_LEN 256u
#define DSP_NAM_WN_RING_MASK 255u
#define DSP_NAM_LSTM_MAX_LAYERS 2u
#define DSP_NAM_LSTM_MAX_HIDDEN 24u

typedef enum {
    DSP_NAM_ARCH_NONE = 0,
    DSP_NAM_ARCH_WAVENET = 1,
    DSP_NAM_ARCH_LSTM = 2
} DspNamArch;

typedef struct {
    DspNamArch arch;
    uint32_t num_layers;
    uint32_t channels_or_hidden; /* WaveNet: channels (<=8), LSTM: hidden_size (<=24) */
    uint32_t kernel_size;        /* WaveNet: kernel_size (<=3), LSTM: 1 */
    uint32_t gated;              /* WaveNet: 0=ungated tanh, 1=gated tanh*sigmoid */
    uint32_t dilations[DSP_NAM_WN_MAX_LAYERS];
    uint32_t num_weights;
    float weights[DSP_NAM_MAX_WEIGHTS];
} dsp_nam_model_t;

typedef struct {
    float input_gain_db; /* -18.0 .. +18.0 */
    float bass_db;       /* -12.0 .. +12.0 */
    float mid_db;        /* -12.0 .. +12.0 */
    float treble_db;     /* -12.0 .. +12.0 */
    float output_db;     /* -18.0 .. +18.0 */
    float mix;           /* 0.0 .. 1.0 */
} dsp_amp_nam_params_t;

typedef struct {
    dsp_amp_nam_params_t params;
    float in_gain_lin;
    float out_gain_lin;

    /* Loaded model metadata & weights (static, zero heap) */
    DspNamArch arch;
    uint32_t num_layers;
    uint32_t channels_or_hidden;
    uint32_t kernel_size;
    uint32_t gated;
    uint32_t dilations[DSP_NAM_WN_MAX_LAYERS];
    uint32_t num_weights;
    float weights[DSP_NAM_MAX_WEIGHTS];

    /* WaveNet state: ring buffer per layer [layer][ring_pos * channels + ch] */
    float wn_ring[DSP_NAM_WN_MAX_LAYERS][DSP_NAM_WN_RING_LEN * DSP_NAM_WN_MAX_CHANNELS];
    uint32_t wn_ring_pos;

    /* LSTM state: hidden & cell vectors per layer */
    float lstm_h[DSP_NAM_LSTM_MAX_LAYERS][DSP_NAM_LSTM_MAX_HIDDEN];
    float lstm_c[DSP_NAM_LSTM_MAX_LAYERS][DSP_NAM_LSTM_MAX_HIDDEN];

    /* Post-amp 3-band tonestack */
    DspBiquad eq_bass;
    DspBiquad eq_mid;
    DspBiquad eq_treble;
    bool use_tonestack;
} DspAmpNam;

void dsp_amp_nam_default_params(dsp_amp_nam_params_t *p);
void dsp_amp_nam_init(DspAmpNam *nam, const dsp_amp_nam_params_t *params);
void dsp_amp_nam_set_params(DspAmpNam *nam, const dsp_amp_nam_params_t *params);
void dsp_amp_nam_reset(DspAmpNam *nam);
bool dsp_amp_nam_load_model(DspAmpNam *nam, const dsp_nam_model_t *model);
void dsp_amp_nam_load_default_bass_drive(DspAmpNam *nam);
void dsp_amp_nam_process(DspAmpNam *nam, float *buf, uint32_t num_samples);

#endif /* DSP_AMP_NAM_H */
