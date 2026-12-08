#ifndef DSP_COMP_H
#define DSP_COMP_H

#include "dsp_math.h"
#include "dsp_types.h"

typedef struct {
    float threshold_db;
    float ratio;
    float makeup_lin;
    float mix;
    float sc_hpf_alpha;
    bool sc_hpf_enabled;
    float attack_coeff;
    float release_coeff;
    float sc_x_prev;
    float sc_y_prev;
    float env;
} DspCompressor;

void dsp_comp_init(DspCompressor *c,
                   float threshold_db,
                   float ratio,
                   float attack_ms,
                   float release_ms,
                   float makeup_db,
                   float sc_hpf_hz,
                   float mix);
void dsp_comp_reset(DspCompressor *c);
void dsp_comp_process(DspCompressor *c, float *buf, uint32_t num_samples);

#endif /* DSP_COMP_H */
