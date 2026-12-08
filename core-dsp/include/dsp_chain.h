#ifndef DSP_CHAIN_H
#define DSP_CHAIN_H

#include "dsp_math.h"
#include "dsp_types.h"

typedef enum {
    DSP_SLOT_EMPTY = 0,
    DSP_SLOT_PASSTHROUGH = 1
} DspSlotType;

typedef struct {
    DspSlotType type;
    bool bypassed;
} DspSlot;

typedef struct {
    DspSlot slots[DSP_MAX_SLOTS];
} DspChain;

void dsp_chain_init(DspChain *chain);
void dsp_chain_reset(DspChain *chain);
void dsp_chain_process(DspChain *chain, float *buf, uint32_t num_samples);

#endif /* DSP_CHAIN_H */
