#ifndef LIVE_AUDIO_H
#define LIVE_AUDIO_H

#include "dsp_chain.h"
#include <stdint.h>

typedef struct {
    const char *preset;
    const char *nam_path;
    const char *ir_path;
    uint32_t buffer_frames;
    int32_t in_dev;
    int32_t out_dev;
    uint32_t duration_sec;
    int use_dummy;
} LiveConfig;

typedef int (*LiveConfigureFn)(DspChain *chain, const char *preset, const char *nam_path, const char *ir_path);

int live_list_devices(void);
int live_run(const LiveConfig *cfg, LiveConfigureFn configure_fn);

#endif /* LIVE_AUDIO_H */
