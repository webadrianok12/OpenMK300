#include "fw_audio.h"
#include "fw_config.h"
#include "fw_control.h"
#include "fw_hal.h"
#include "fw_sfc.h"
#include "fw_store.h"
#include "fw_transport.h"
#include "fw_ui.h"
#include "fw_upload.h"
#include "fw_usb_midi.h"

static FwRuntimeInfo g_fw_info = {
    0x4D4B3330UL, /* "MK30" */
    FW_AUDIO_SAMPLE_RATE,
    FW_AUDIO_BLOCK_FRAMES,
    0.0f
};

static float g_audio_block[FW_AUDIO_BLOCK_FRAMES];

float fw_fpu_sanity_step(float x, float gain) {
    /* Operacao f32 pura para validar FPU HW (-mcpu=r3) sem soft-float */
    return (x * gain) + 0.125f;
}

const FwRuntimeInfo *fw_get_runtime_info(void) {
    return &g_fw_info;
}

void fw_main(void) {
    volatile float seed = 0.5f;
    uint32_t i;

    g_fw_info.boot_magic = 0x4D4B3330UL;
    g_fw_info.sample_rate_hz = FW_AUDIO_SAMPLE_RATE;
    g_fw_info.block_frames = FW_AUDIO_BLOCK_FRAMES;
    g_fw_info.fpu_sanity = fw_fpu_sanity_step(seed, 1.5f);

    fw_hal_init();
    fw_sfc_init();
    fw_audio_init();
    fw_usb_midi_init();
    fw_transport_init();
    {
        FwTransportOps usb_midi_ops;
        fw_usb_midi_as_transport_ops(&usb_midi_ops);
        fw_transport_register(&usb_midi_ops);
    }
    fw_control_init();
    fw_ui_init();
    fw_upload_init();
    /* Sem backend de Flash registrado (driver SFC pendente de evidencia): padroes seguros. */
    (void)fw_store_restore_boot();
    (void)fw_upload_restore_from_flash();

    for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
        g_audio_block[i] = ((i & 1U) != 0U) ? 0.1f : -0.1f;
    }
    fw_audio_process_block(g_audio_block, FW_AUDIO_BLOCK_FRAMES);
    fw_control_service(false);
}
