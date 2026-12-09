#ifndef FW_AUDIO_H
#define FW_AUDIO_H

#include "dsp_chain.h"
#include "fw_config.h"

/*
 * Interface desacoplada de hardware/DMA de audio (ALNK / AUDIO_ADC / AUDIO_DAC)
 * a 48000 Hz em blocos de 32 ou 64 amostras f32. Sem registradores inventados.
 */
typedef struct {
    const char *name;
    void       *ctx;
    bool      (*start_stream)(void *ctx, uint32_t sample_rate_hz, uint32_t block_frames);
    void      (*stop_stream)(void *ctx);
    bool      (*dma_read_block)(void *ctx, float *dst, uint32_t num_samples);
    bool      (*dma_write_block)(void *ctx, const float *src, uint32_t num_samples);
} FwAudioHwOps;

typedef struct {
    uint32_t blocks_processed;
    uint32_t samples_processed;
    uint32_t nan_clamped_count;
    uint32_t dma_xruns;
    float    last_peak;
    float    post_gain_cur;
    float    post_gain_target;
    float    tuner_freq_hz;
    float    tuner_cents;
    float    tuner_confidence;
    int32_t  tuner_midi_note;
    bool     tuner_active;
    bool     hw_registered;
    bool     stream_running;
} FwAudioStats;

void fw_audio_init(void);
void fw_audio_register_hw(const FwAudioHwOps *ops);
bool fw_audio_start(void);
void fw_audio_stop(void);
bool fw_audio_service_dma_block(void);
void fw_audio_reset(void);
void fw_audio_set_post_gain(float target_gain);
void fw_audio_process_block(float *samples, uint32_t num_samples);
DspChain *fw_audio_get_chain(void);
const FwAudioStats *fw_audio_get_stats(void);

#endif /* FW_AUDIO_H */
