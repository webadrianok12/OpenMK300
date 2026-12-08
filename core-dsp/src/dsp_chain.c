#include "dsp_chain.h"

void dsp_chain_init(DspChain *chain) {
    uint32_t i;
    for (i = 0; i < DSP_MAX_SLOTS; ++i) {
        chain->slots[i].type = DSP_SLOT_EMPTY;
        chain->slots[i].bypassed = false;
    }
}

void dsp_chain_reset(DspChain *chain) {
    (void)chain;
}

void dsp_chain_process(DspChain *chain, float *buf, uint32_t num_samples) {
    uint32_t i;
    (void)chain;
    for (i = 0; i < num_samples; ++i) {
        buf[i] = dsp_sanitize(buf[i]);
    }
}
