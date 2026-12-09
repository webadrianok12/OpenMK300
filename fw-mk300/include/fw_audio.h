#ifndef FW_AUDIO_H
#define FW_AUDIO_H

#include "dsp_chain.h"
#include "fw_config.h"

typedef struct {
    uint32_t blocks_processed;
    uint32_t samples_processed;
    uint32_t nan_clamped_count;
    float    last_peak;
    float    post_gain_cur;
    float    post_gain_target;
    float    tuner_freq_hz;
    float    tuner_cents;
    float    tuner_confidence;
    int32_t  tuner_midi_note;
    bool     tuner_active;
} FwAudioStats;

void fw_audio_init(void);
void fw_audio_reset(void);
void fw_audio_set_post_gain(float target_gain);
void fw_audio_process_block(float *samples, uint32_t num_samples);
DspChain *fw_audio_get_chain(void);
const FwAudioStats *fw_audio_get_stats(void);

#endif /* FW_AUDIO_H */
