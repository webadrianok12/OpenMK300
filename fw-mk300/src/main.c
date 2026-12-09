#include "fw_config.h"

static FwRuntimeInfo g_fw_info = {
    0x4D4B3330UL, /* "MK30" */
    FW_AUDIO_SAMPLE_RATE,
    FW_AUDIO_BLOCK_FRAMES,
    0.0f
};

float fw_fpu_sanity_step(float x, float gain) {
    /* Operacao f32 pura para validar FPU HW (-mcpu=r3) sem soft-float */
    return (x * gain) + 0.125f;
}

const FwRuntimeInfo *fw_get_runtime_info(void) {
    return &g_fw_info;
}

void fw_main(void) {
    volatile float seed = 0.5f;
    g_fw_info.boot_magic = 0x4D4B3330UL;
    g_fw_info.sample_rate_hz = FW_AUDIO_SAMPLE_RATE;
    g_fw_info.block_frames = FW_AUDIO_BLOCK_FRAMES;
    g_fw_info.fpu_sanity = fw_fpu_sanity_step(seed, 1.5f);
}
