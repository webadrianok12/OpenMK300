#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fw_audio.h"
#include "fw_control.h"
#include "fw_hal.h"

typedef struct {
    uint32_t sample_rate;
    uint32_t block_frames;
    bool     started;
    bool     stopped;
    bool     fail_next_read;
    float    rx[FW_AUDIO_BLOCK_FRAMES];
    float    tx[FW_AUDIO_BLOCK_FRAMES];
    uint32_t writes;
} MockAudioHw;

static bool mock_hw_start(void *ctx, uint32_t sr, uint32_t bf) {
    MockAudioHw *m = (MockAudioHw *)ctx;
    m->sample_rate = sr;
    m->block_frames = bf;
    m->started = true;
    return true;
}

static void mock_hw_stop(void *ctx) {
    MockAudioHw *m = (MockAudioHw *)ctx;
    m->started = false;
    m->stopped = true;
}

static bool mock_hw_read(void *ctx, float *dst, uint32_t n) {
    MockAudioHw *m = (MockAudioHw *)ctx;
    if (m->fail_next_read) {
        m->fail_next_read = false;
        return false;
    }
    memcpy(dst, m->rx, n * sizeof(float));
    return true;
}

static bool mock_hw_write(void *ctx, const float *src, uint32_t n) {
    MockAudioHw *m = (MockAudioHw *)ctx;
    memcpy(m->tx, src, n * sizeof(float));
    m->writes++;
    return true;
}

static void test_boot_clocks_and_hw_lifecycle(void) {
    const FwBootClockSdramInfo *clk;
    MockAudioHw hw;
    FwAudioHwOps ops;
    uint32_t i;

    fw_hal_init();
    clk = fw_hal_get_boot_clocks();
    assert(clk->sys_clk_hz == 360000000UL);
    assert(clk->lsb_clk_hz == 60000000UL);
    assert(clk->sfc_clk_hz == 96000000UL);
    assert(clk->sdram_clk_hz == 250000000UL);
    assert(clk->sdram_base == 0x18000000UL);
    assert(clk->sdram_size_bytes == 8UL * 1024UL * 1024UL);
    assert(clk->app_entry_addr == 0x18000120UL);

    fw_audio_init();
    assert(!fw_audio_get_stats()->hw_registered);
    assert(!fw_audio_start());
    assert(!fw_audio_service_dma_block());

    memset(&hw, 0, sizeof(hw));
    for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
        hw.rx[i] = 0.25f * sinf(2.0f * 3.14159265f * 110.0f * (float)i / 48000.0f);
    }

    ops.name = "WL83-ALNK-Mock";
    ops.ctx = &hw;
    ops.start_stream = mock_hw_start;
    ops.stop_stream = mock_hw_stop;
    ops.dma_read_block = mock_hw_read;
    ops.dma_write_block = mock_hw_write;

    fw_audio_register_hw(&ops);
    assert(fw_audio_get_stats()->hw_registered);
    assert(fw_audio_start());
    assert(hw.started && hw.sample_rate == 48000U && hw.block_frames == 64U);
    assert(fw_audio_get_stats()->stream_running);

    assert(fw_audio_service_dma_block());
    assert(hw.writes == 1U);
    assert(fw_audio_get_stats()->blocks_processed == 1U);
    assert(fw_audio_get_stats()->samples_processed == 64U);
    for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
        assert(isfinite(hw.tx[i]));
    }

    /* Simula xrun na leitura DMA */
    hw.fail_next_read = true;
    assert(!fw_audio_service_dma_block());
    assert(fw_audio_get_stats()->dma_xruns == 1U);

    fw_audio_stop();
    assert(hw.stopped && !fw_audio_get_stats()->stream_running);
}

static void test_chain_post_gain_ramp_and_nan_guard(void) {
    MockAudioHw hw;
    FwAudioHwOps ops;
    float block[FW_AUDIO_BLOCK_FRAMES];
    uint32_t i, b;
    union { uint32_t u; float f; } nan_v, inf_v;

    memset(&hw, 0, sizeof(hw));
    ops.name = "WL83-ALNK-Mock";
    ops.ctx = &hw;
    ops.start_stream = mock_hw_start;
    ops.stop_stream = mock_hw_stop;
    ops.dma_read_block = mock_hw_read;
    ops.dma_write_block = mock_hw_write;

    fw_audio_init();
    fw_control_init();
    fw_audio_register_hw(&ops);
    assert(fw_audio_start());

    /* Bypass slots pesados para isolar rampa anti-click e split/merge */
    for (i = 0U; i < DSP_MAX_SLOTS; ++i) {
        fw_audio_get_chain()->slots[i].bypassed = true;
    }

    /* Seta pedal em 0.0 por 40 blocos ate estabilizar */
    fw_control_set_expr_pedal(0.0f);
    for (b = 0U; b < 40U; ++b) {
        for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
            block[i] = 0.5f;
        }
        fw_audio_process_block(block, FW_AUDIO_BLOCK_FRAMES);
    }
    assert(fw_audio_get_stats()->post_gain_cur < 0.001f);

    /* Sobe alvo para 1.0: primeira amostra deve subir suavemente (sem degrau 0 -> 1) */
    fw_control_set_expr_pedal(1.0f);
    for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
        block[i] = 0.5f;
    }
    fw_audio_process_block(block, FW_AUDIO_BLOCK_FRAMES);
    assert(block[0] > 0.0f && block[0] < 0.05f);
    assert(block[FW_AUDIO_BLOCK_FRAMES - 1U] > block[0]);

    /* Injeta NaN e Inf: sanitizacao deve limpar todas as amostras */
    nan_v.u = 0x7FC00000UL;
    inf_v.u = 0x7F800000UL;
    for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
        hw.rx[i] = 0.2f;
    }
    hw.rx[5] = nan_v.f;
    hw.rx[20] = inf_v.f;
    assert(fw_audio_service_dma_block());
    assert(fw_audio_get_stats()->nan_clamped_count >= 2U);
    for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
        assert(isfinite(hw.tx[i]));
    }
}

int main(void) {
    test_boot_clocks_and_hw_lifecycle();
    test_chain_post_gain_ramp_and_nan_guard();
    printf("All fw-mk300 startup/audio 48kHz & post-chain volume tests passed.\n");
    return 0;
}
