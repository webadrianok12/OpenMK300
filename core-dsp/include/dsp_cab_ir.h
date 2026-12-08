#ifndef DSP_CAB_IR_H
#define DSP_CAB_IR_H

#include "dsp_math.h"
#include "dsp_types.h"

#define DSP_CAB_IR_BLOCK_SIZE 64u
#define DSP_CAB_IR_FFT_SIZE 128u
#define DSP_CAB_IR_MAX_PARTITIONS 32u /* 32 * 64 = 2048 samples @ 48 kHz (~42.6 ms) */
#define DSP_CAB_IR_MAX_SAMPLES (DSP_CAB_IR_BLOCK_SIZE * DSP_CAB_IR_MAX_PARTITIONS)

typedef struct {
    float re;
    float im;
} dsp_cpx_t;

typedef struct {
    float hpf_hz;   /* 20.0 .. 200.0 (<= 0.0 disables HPF) */
    float lpf_hz;   /* 2000.0 .. 16000.0 (<= 0.0 disables LPF) */
    float mix;      /* 0.0 .. 1.0 */
    float level_db; /* -12.0 .. +12.0 */
} dsp_cab_ir_params_t;

typedef struct {
    dsp_cab_ir_params_t params;
    float level_lin;

    /* Precomputed twiddle factors for N=128 KissFFT-style radix-2 FFT */
    dsp_cpx_t twiddles[DSP_CAB_IR_FFT_SIZE / 2u];

    /* Partitioned IR spectrums: [partition][bin] */
    dsp_cpx_t ir_parts[DSP_CAB_IR_MAX_PARTITIONS][DSP_CAB_IR_FFT_SIZE];
    uint32_t num_partitions;

    /* Circular FDL (Frequency-Domain Delay Line) of input block spectra */
    dsp_cpx_t fdl[DSP_CAB_IR_MAX_PARTITIONS][DSP_CAB_IR_FFT_SIZE];
    uint32_t fdl_idx;

    /* Overlap-save / overlap-add 64-sample input history and accumulation buffers */
    float in_prev[DSP_CAB_IR_BLOCK_SIZE];
    float out_buf[DSP_CAB_IR_BLOCK_SIZE];
    uint32_t block_pos;
    float dry_buf[DSP_CAB_IR_BLOCK_SIZE];

    /* Post-cab tone shaping filters */
    DspBiquad hpf;
    DspBiquad lpf;
    bool use_hpf;
    bool use_lpf;
} DspCabIR;

void dsp_cab_ir_default_params(dsp_cab_ir_params_t *p);
void dsp_cab_ir_init(DspCabIR *cab, const dsp_cab_ir_params_t *params);
void dsp_cab_ir_set_params(DspCabIR *cab, const dsp_cab_ir_params_t *params);
void dsp_cab_ir_reset(DspCabIR *cab);
void dsp_cab_ir_load(DspCabIR *cab, const float *ir, uint32_t ir_len);
void dsp_cab_ir_load_default_bass_cab(DspCabIR *cab);
void dsp_cab_ir_process(DspCabIR *cab, float *buf, uint32_t num_samples);

#endif /* DSP_CAB_IR_H */
