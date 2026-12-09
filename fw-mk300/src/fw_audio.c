#include "fw_audio.h"

/*
 * Cadeia de 16 slots alocada estaticamente (.bss -> SDRAM 0x18000120..0x187FFFFF).
 * Zero alocacao dinamica, zero libc, zero locks no caminho de audio.
 */
static DspChain g_dsp_chain;
static FwAudioStats g_audio_stats;
static FwAudioHwOps g_hw_ops;
static float g_dma_work_buf[FW_AUDIO_BLOCK_FRAMES];

static void fw_audio_configure_default_rig(DspChain *chain) {
    dsp_amp_nam_params_t nam_p;
    dsp_cab_ir_params_t cab_p;
    dsp_octaver_params_t oct_p;
    dsp_tuner_params_t tun_p;

    /* Slot 0: NoiseGate com histerese */
    chain->slots[0].type = DSP_SLOT_NOISE_GATE;
    chain->slots[0].bypassed = false;
    dsp_gate_init(&chain->slots[0].params.gate, -48.0f, -54.0f, 1.5f, 40.0f, 90.0f, -80.0f);

    /* Slot 1: Compressor para contrabaixo com sidechain HPF 90 Hz */
    chain->slots[1].type = DSP_SLOT_COMPRESSOR;
    chain->slots[1].bypassed = false;
    dsp_comp_init(&chain->slots[1].params.comp, -18.0f, 4.0f, 2.0f, 120.0f, 3.0f, 90.0f, 1.0f);

    /* Slot 2..6: Split paralelo A/B (A: SubOctaver | B: Clean LPF) */
    chain->slots[2].type = DSP_SLOT_SPLIT;
    chain->slots[2].bypassed = false;

    chain->slots[3].type = DSP_SLOT_SUB_OCTAVER;
    chain->slots[3].bypassed = false;
    dsp_octaver_default_params(&oct_p);
    oct_p.dry_level = 0.0f;
    oct_p.sub1_level = 0.85f;
    oct_p.sub2_level = 0.0f;
    oct_p.oct_up_level = 0.0f;
    oct_p.mode = DSP_OCTAVER_MODE_VINTAGE;
    dsp_octaver_init(&chain->slots[3].params.octaver, &oct_p);

    chain->slots[4].type = DSP_SLOT_BRANCH_B;
    chain->slots[4].bypassed = false;

    chain->slots[5].type = DSP_SLOT_GAIN_EQ;
    chain->slots[5].bypassed = false;
    dsp_gain_eq_init(&chain->slots[5].params.gain_eq, 1.0f, true, 3200.0f);

    chain->slots[6].type = DSP_SLOT_MERGE;
    chain->slots[6].bypassed = false;
    chain->slots[6].params.merge.mix_b = 0.55f;
    chain->slots[6].params.merge.invert_phase_b = 0U;

    /* Slot 7: AmpNAM (WaveNet Lite referencia) */
    chain->slots[7].type = DSP_SLOT_AMP_NAM;
    chain->slots[7].bypassed = false;
    dsp_amp_nam_default_params(&nam_p);
    dsp_amp_nam_init(&chain->slots[7].params.amp_nam, &nam_p);
    dsp_amp_nam_load_default_bass_drive(&chain->slots[7].params.amp_nam);

    /* Slot 8: CabIR (convolucao particionada KissFFT N=128) */
    chain->slots[8].type = DSP_SLOT_CAB_IR;
    chain->slots[8].bypassed = false;
    dsp_cab_ir_default_params(&cab_p);
    dsp_cab_ir_init(&chain->slots[8].params.cab_ir, &cab_p);
    dsp_cab_ir_load_default_bass_cab(&chain->slots[8].params.cab_ir);

    /* Slot 9: Tuner cromatico em paralelo/pass-through */
    chain->slots[9].type = DSP_SLOT_TUNER;
    chain->slots[9].bypassed = false;
    dsp_tuner_default_params(&tun_p);
    tun_p.a4_hz = 440.0f;
    tun_p.mute_when_active = false;
    dsp_tuner_init(&chain->slots[9].params.tuner, &tun_p);
}

void fw_audio_init(void) {
    uint32_t i;
    dsp_chain_init(&g_dsp_chain);
    fw_audio_configure_default_rig(&g_dsp_chain);

    g_hw_ops.name = "none";
    g_hw_ops.ctx = (void *)0;
    g_hw_ops.start_stream = (bool (*)(void *, uint32_t, uint32_t))0;
    g_hw_ops.stop_stream = (void (*)(void *))0;
    g_hw_ops.dma_read_block = (bool (*)(void *, float *, uint32_t))0;
    g_hw_ops.dma_write_block = (bool (*)(void *, const float *, uint32_t))0;

    for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
        g_dma_work_buf[i] = 0.0f;
    }

    g_audio_stats.blocks_processed = 0U;
    g_audio_stats.samples_processed = 0U;
    g_audio_stats.nan_clamped_count = 0U;
    g_audio_stats.dma_xruns = 0U;
    g_audio_stats.last_peak = 0.0f;
    g_audio_stats.post_gain_cur = 1.0f;
    g_audio_stats.post_gain_target = 1.0f;
    g_audio_stats.tuner_freq_hz = 0.0f;
    g_audio_stats.tuner_cents = 0.0f;
    g_audio_stats.tuner_confidence = 0.0f;
    g_audio_stats.tuner_midi_note = 0;
    g_audio_stats.tuner_active = false;
    g_audio_stats.hw_registered = false;
    g_audio_stats.stream_running = false;
}

void fw_audio_register_hw(const FwAudioHwOps *ops) {
    fw_audio_stop();
    if (ops == (const FwAudioHwOps *)0 || ops->start_stream == 0 ||
        ops->stop_stream == 0 || ops->dma_read_block == 0 || ops->dma_write_block == 0) {
        g_hw_ops.name = "none";
        g_hw_ops.ctx = (void *)0;
        g_hw_ops.start_stream = (bool (*)(void *, uint32_t, uint32_t))0;
        g_hw_ops.stop_stream = (void (*)(void *))0;
        g_hw_ops.dma_read_block = (bool (*)(void *, float *, uint32_t))0;
        g_hw_ops.dma_write_block = (bool (*)(void *, const float *, uint32_t))0;
        g_audio_stats.hw_registered = false;
        return;
    }
    g_hw_ops.name = ops->name;
    g_hw_ops.ctx = ops->ctx;
    g_hw_ops.start_stream = ops->start_stream;
    g_hw_ops.stop_stream = ops->stop_stream;
    g_hw_ops.dma_read_block = ops->dma_read_block;
    g_hw_ops.dma_write_block = ops->dma_write_block;
    g_audio_stats.hw_registered = true;
}

bool fw_audio_start(void) {
    if (!g_audio_stats.hw_registered || g_hw_ops.start_stream == 0) {
        return false;
    }
    if (g_audio_stats.stream_running) {
        return true;
    }
    fw_audio_reset();
    if (!g_hw_ops.start_stream(g_hw_ops.ctx, FW_AUDIO_SAMPLE_RATE, FW_AUDIO_BLOCK_FRAMES)) {
        return false;
    }
    g_audio_stats.stream_running = true;
    return true;
}

void fw_audio_stop(void) {
    if (g_audio_stats.stream_running && g_hw_ops.stop_stream != 0) {
        g_hw_ops.stop_stream(g_hw_ops.ctx);
    }
    g_audio_stats.stream_running = false;
}

bool fw_audio_service_dma_block(void) {
    if (!g_audio_stats.stream_running || g_hw_ops.dma_read_block == 0 || g_hw_ops.dma_write_block == 0) {
        return false;
    }
    if (!g_hw_ops.dma_read_block(g_hw_ops.ctx, g_dma_work_buf, FW_AUDIO_BLOCK_FRAMES)) {
        g_audio_stats.dma_xruns++;
        return false;
    }
    fw_audio_process_block(g_dma_work_buf, FW_AUDIO_BLOCK_FRAMES);
    if (!g_hw_ops.dma_write_block(g_hw_ops.ctx, g_dma_work_buf, FW_AUDIO_BLOCK_FRAMES)) {
        g_audio_stats.dma_xruns++;
        return false;
    }
    return true;
}

void fw_audio_reset(void) {
    dsp_chain_reset(&g_dsp_chain);
}

void fw_audio_set_post_gain(float target_gain) {
    g_audio_stats.post_gain_target = dsp_clampf(dsp_sanitize(target_gain), 0.0f, 1.0f);
}

void fw_audio_process_block(float *samples, uint32_t num_samples) {
    uint32_t i;
    uint32_t s;
    float peak = 0.0f;
    float g_cur = g_audio_stats.post_gain_cur;
    float g_tgt = g_audio_stats.post_gain_target;
    const float smooth = 0.015f; /* ~1.4 ms @ 48 kHz anti-click */
    dsp_tuner_result_t tres;

    if (samples == (float *)0 || num_samples == 0U) {
        return;
    }

    for (i = 0U; i < num_samples; ++i) {
        float src = samples[i];
        float clean = dsp_sanitize(src);
        if (clean != src) {
            g_audio_stats.nan_clamped_count++;
        }
        samples[i] = clean;
    }

    dsp_chain_process(&g_dsp_chain, samples, num_samples);

    for (i = 0U; i < num_samples; ++i) {
        float src;
        float clean;
        float abs_s;

        g_cur += (g_tgt - g_cur) * smooth;
        src = samples[i] * g_cur;
        clean = dsp_sanitize(src);
        if (clean != src) {
            g_audio_stats.nan_clamped_count++;
        }
        samples[i] = clean;
        abs_s = dsp_fabsf(clean);
        if (abs_s > peak) {
            peak = abs_s;
        }
    }

    g_audio_stats.post_gain_cur = g_cur;
    g_audio_stats.blocks_processed++;
    g_audio_stats.samples_processed += num_samples;
    g_audio_stats.last_peak = peak;

    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        if (g_dsp_chain.slots[s].type == DSP_SLOT_TUNER && !g_dsp_chain.slots[s].bypassed) {
            dsp_tuner_get_result(&g_dsp_chain.slots[s].params.tuner, &tres);
            g_audio_stats.tuner_freq_hz = tres.freq_hz;
            g_audio_stats.tuner_cents = tres.cents;
            g_audio_stats.tuner_confidence = tres.confidence;
            g_audio_stats.tuner_midi_note = tres.midi_note;
            g_audio_stats.tuner_active = tres.active;
            break;
        }
    }
}

DspChain *fw_audio_get_chain(void) {
    return &g_dsp_chain;
}

const FwAudioStats *fw_audio_get_stats(void) {
    return &g_audio_stats;
}
