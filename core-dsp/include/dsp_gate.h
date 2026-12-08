#ifndef DSP_GATE_H
#define DSP_GATE_H

#include "dsp_math.h"
#include "dsp_types.h"

typedef enum {
    DSP_GATE_CLOSED = 0,
    DSP_GATE_OPEN,
    DSP_GATE_HOLD
} DspGateState;

typedef struct {
    float open_lin;
    float close_lin;
    float floor_lin;
    float env_attack_coeff;
    float env_release_coeff;
    float gain_attack_coeff;
    float gain_release_coeff;
    uint32_t hold_samples;
    float env;
    float gain;
    uint32_t hold_remaining;
    DspGateState state;
} DspNoiseGate;

void dsp_gate_init(DspNoiseGate *g,
                   float open_db,
                   float close_db,
                   float attack_ms,
                   float hold_ms,
                   float release_ms,
                   float floor_db);
void dsp_gate_reset(DspNoiseGate *g);
void dsp_gate_process(DspNoiseGate *g, float *buf, uint32_t num_samples);

#endif /* DSP_GATE_H */
