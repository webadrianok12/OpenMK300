#ifndef DSP_CHAIN_H
#define DSP_CHAIN_H

#include "dsp_amp_nam.h"
#include "dsp_cab_ir.h"
#include "dsp_comp.h"
#include "dsp_gate.h"
#include "dsp_math.h"
#include "dsp_octaver.h"
#include "dsp_pitch.h"
#include "dsp_synth.h"
#include "dsp_tuner.h"
#include "dsp_types.h"

typedef enum {
    DSP_SLOT_EMPTY = 0,
    DSP_SLOT_GAIN_EQ,
    DSP_SLOT_NOISE_GATE,
    DSP_SLOT_COMPRESSOR,
    DSP_SLOT_SUB_OCTAVER,
    DSP_SLOT_PITCH_SHIFTER,
    DSP_SLOT_BASS_SYNTH,
    DSP_SLOT_CAB_IR,
    DSP_SLOT_AMP_NAM,
    DSP_SLOT_TUNER,
    DSP_SLOT_SPLIT,
    DSP_SLOT_BRANCH_B,
    DSP_SLOT_MERGE
} DspSlotType;

typedef struct {
    float gain_lin;
    bool enable_eq;
    DspBiquad eq;
} DspGainEq;

typedef struct {
    float mix_b;
    uint8_t invert_phase_b;
} DspMergeParams;

typedef struct {
    DspSlotType type;
    bool bypassed;
    union {
        DspGainEq gain_eq;
        DspNoiseGate gate;
        DspCompressor comp;
        DspSubOctaver octaver;
        DspPitchShifter pitch;
        DspBassSynth synth;
        DspCabIR cab_ir;
        DspAmpNam amp_nam;
        DspTuner tuner;
        DspMergeParams merge;
    } params;
} DspSlot;

typedef struct {
    DspSlot slots[DSP_MAX_SLOTS];
    float split_in[DSP_BLOCK_SIZE];
    float branch_a[DSP_BLOCK_SIZE];
} DspChain;

void dsp_gain_eq_init(DspGainEq *ge, float gain_lin, bool enable_eq, float lpf_hz);
void dsp_chain_init(DspChain *chain);
void dsp_chain_reset(DspChain *chain);
void dsp_chain_process(DspChain *chain, float *buf, uint32_t num_samples);

#endif /* DSP_CHAIN_H */
