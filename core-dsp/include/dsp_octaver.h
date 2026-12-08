#ifndef DSP_OCTAVER_H
#define DSP_OCTAVER_H

#include "dsp_math.h"
#include "dsp_types.h"

#define DSP_OCT_RING_SIZE 4096u
#define DSP_OCT_RING_MASK 4095u
#define DSP_OCT_DS_SIZE 512u
#define DSP_OCT_DS_MASK 511u

typedef enum {
    DSP_OCTAVER_MODE_VINTAGE = 0,
    DSP_OCTAVER_MODE_CLEAN = 1
} dsp_octaver_mode_t;

typedef struct {
    float dry_level;    /* 0..1 */
    float sub1_level;   /* 0..1 */
    float sub2_level;   /* 0..1 */
    float oct_up_level; /* 0..1 */
    uint8_t mode;       /* 0 = VINTAGE, 1 = CLEAN */
    float tone_hz;      /* LPF da oitava aguda, padrao ~5500 Hz */
} dsp_octaver_params_t;

typedef struct {
    dsp_octaver_params_t params;

    /* Ring buffer full-rate and 8x-decimated YIN analysis buffer */
    float ring[DSP_OCT_RING_SIZE];
    uint32_t write_idx;
    float ds_ring[DSP_OCT_DS_SIZE];
    uint32_t ds_write_idx;
    uint32_t ds_decim_cnt;
    uint32_t yin_hop_cnt;
    DspBiquad aa_lpf;
    float period_t0;

    /* Oct +1 WSOLA pitch-synchronous engine (rate = 2.0) */
    float up_delay_a;
    float up_delay_b;
    uint32_t up_pos;
    uint32_t up_hop;
    bool up_a_fading_out;
    DspBiquad oct_up_lpf;

    /* CLEAN Sub -1 WSOLA pitch-synchronous engine (rate = 0.5) */
    float dn_delay_a;
    float dn_delay_b;
    uint32_t dn_pos;
    uint32_t dn_hop;
    bool dn_a_fading_out;

    /* VINTAGE Sub -1 / Sub -2 analog divider + tracked 4th-order LPF */
    float det_alpha;
    float dc_r;
    float dc_x_prev;
    float dc_y_prev;
    float det_s1;
    float det_s2;
    uint32_t min_period_samples;
    uint32_t since_trig;
    bool schmitt_high;
    float sub1_sign;
    float sub2_sign;

    float env_fast;
    float env_fast_atk;
    float env_fast_rel;
    float env_sub;
    float env_sub_atk;
    float env_sub_rel;

    DspBiquad v_sub1_lpf1;
    DspBiquad v_sub1_lpf2;
    DspBiquad v_sub2_lpf1;
    DspBiquad v_sub2_lpf2;
    float tracked_fc1;
    float tracked_fc2;
} DspSubOctaver;

void dsp_octaver_default_params(dsp_octaver_params_t *p);
void dsp_octaver_init(DspSubOctaver *o, const dsp_octaver_params_t *params);
void dsp_octaver_set_params(DspSubOctaver *o, const dsp_octaver_params_t *params);
void dsp_octaver_reset(DspSubOctaver *o);
void dsp_octaver_process(DspSubOctaver *o, float *buf, uint32_t num_samples);

#endif /* DSP_OCTAVER_H */
