#ifndef DSP_OCTAVER_H
#define DSP_OCTAVER_H

#include "dsp_math.h"
#include "dsp_types.h"

typedef struct {
    float dry_level;
    float sub1_level;
    float sub2_level;
    float tone_hz;

    float det_alpha;
    float out_alpha;
    float env_atk;
    float env_rel;
    float dc_r;
    uint32_t min_period_samples;

    float dc_x_prev;
    float dc_y_prev;
    float det_s1;
    float det_s2;
    float out1_s1;
    float out1_s2;
    float out2_s1;
    float out2_s2;
    float env;
    float sub1_sign;
    float sub2_sign;
    uint32_t since_trig;
    bool schmitt_high;
} DspSubOctaver;

void dsp_octaver_init(DspSubOctaver *o,
                      float dry_level,
                      float sub1_level,
                      float sub2_level,
                      float tone_hz);
void dsp_octaver_reset(DspSubOctaver *o);
void dsp_octaver_process(DspSubOctaver *o, float *buf, uint32_t num_samples);

#endif /* DSP_OCTAVER_H */
