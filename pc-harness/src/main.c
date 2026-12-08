#include "dsp_chain.h"
#include "wav_io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int configure_preset(DspChain *chain, const char *preset) {
    dsp_chain_init(chain);
    if (strcmp(preset, "passthrough") == 0) {
        return 0;
    }
    if (strcmp(preset, "chain_test") == 0) {
        chain->slots[0].type = DSP_SLOT_SPLIT;
        chain->slots[1].type = DSP_SLOT_GAIN_EQ;
        dsp_gain_eq_init(&chain->slots[1].params.gain_eq, 1.0f, false, 1000.0f);
        chain->slots[2].type = DSP_SLOT_BRANCH_B;
        chain->slots[3].type = DSP_SLOT_GAIN_EQ;
        dsp_gain_eq_init(&chain->slots[3].params.gain_eq, 0.9f, true, 400.0f);
        chain->slots[4].type = DSP_SLOT_MERGE;
        chain->slots[4].params.merge.mix_b = 0.5f;
        chain->slots[4].params.merge.invert_phase_b = 0u;
        return 0;
    }
    if (strcmp(preset, "gate") == 0) {
        chain->slots[0].type = DSP_SLOT_NOISE_GATE;
        dsp_gate_init(&chain->slots[0].params.gate, -32.0f, -40.0f, 2.0f, 60.0f, 80.0f, -60.0f);
        return 0;
    }
    if (strcmp(preset, "comp") == 0) {
        chain->slots[0].type = DSP_SLOT_COMPRESSOR;
        dsp_comp_init(&chain->slots[0].params.comp, -18.0f, 4.5f, 0.5f, 120.0f, 4.0f, 90.0f, 1.0f);
        return 0;
    }
    if (strcmp(preset, "octaver") == 0) {
        dsp_octaver_params_t p;
        dsp_octaver_default_params(&p);
        p.dry_level = 0.8f;
        p.sub1_level = 0.7f;
        p.sub2_level = 0.0f;
        p.oct_up_level = 0.0f;
        p.mode = (uint8_t)DSP_OCTAVER_MODE_CLEAN;
        p.tone_hz = 5500.0f;
        chain->slots[0].type = DSP_SLOT_SUB_OCTAVER;
        dsp_octaver_init(&chain->slots[0].params.octaver, &p);
        return 0;
    }
    if (strcmp(preset, "octaver_vintage") == 0) {
        dsp_octaver_params_t p;
        dsp_octaver_default_params(&p);
        p.dry_level = 0.8f;
        p.sub1_level = 0.7f;
        p.sub2_level = 0.0f;
        p.oct_up_level = 0.0f;
        p.mode = (uint8_t)DSP_OCTAVER_MODE_VINTAGE;
        p.tone_hz = 5500.0f;
        chain->slots[0].type = DSP_SLOT_SUB_OCTAVER;
        dsp_octaver_init(&chain->slots[0].params.octaver, &p);
        return 0;
    }
    if (strcmp(preset, "octaver_up") == 0) {
        dsp_octaver_params_t p;
        dsp_octaver_default_params(&p);
        p.dry_level = 0.5f;
        p.sub1_level = 0.0f;
        p.sub2_level = 0.0f;
        p.oct_up_level = 0.8f;
        p.mode = (uint8_t)DSP_OCTAVER_MODE_CLEAN;
        p.tone_hz = 5500.0f;
        chain->slots[0].type = DSP_SLOT_SUB_OCTAVER;
        dsp_octaver_init(&chain->slots[0].params.octaver, &p);
        return 0;
    }
    if (strcmp(preset, "octaver_oc5") == 0) {
        dsp_octaver_params_t p;
        dsp_octaver_default_params(&p);
        p.dry_level = 0.75f;
        p.sub1_level = 0.55f;
        p.sub2_level = 0.0f;
        p.oct_up_level = 0.55f;
        p.mode = (uint8_t)DSP_OCTAVER_MODE_CLEAN;
        p.tone_hz = 5500.0f;
        chain->slots[0].type = DSP_SLOT_SUB_OCTAVER;
        dsp_octaver_init(&chain->slots[0].params.octaver, &p);
        return 0;
    }
    if (strcmp(preset, "octaver_up_solo") == 0) {
        dsp_octaver_params_t p;
        dsp_octaver_default_params(&p);
        p.dry_level = 0.0f;
        p.sub1_level = 0.0f;
        p.sub2_level = 0.0f;
        p.oct_up_level = 1.0f;
        p.mode = (uint8_t)DSP_OCTAVER_MODE_CLEAN;
        p.tone_hz = 5500.0f;
        chain->slots[0].type = DSP_SLOT_SUB_OCTAVER;
        dsp_octaver_init(&chain->slots[0].params.octaver, &p);
        return 0;
    }
    if (strcmp(preset, "pitch") == 0) {
        dsp_pitch_params_t p;
        dsp_pitch_default_params(&p);
        p.semitones = 12;
        p.cents = 0.0f;
        p.mix = 1.0f;
        p.tone_hz = 5500.0f;
        chain->slots[0].type = DSP_SLOT_PITCH_SHIFTER;
        dsp_pitch_init(&chain->slots[0].params.pitch, &p);
        return 0;
    }
    if (strcmp(preset, "pitch_drop2") == 0) {
        dsp_pitch_params_t p;
        dsp_pitch_default_params(&p);
        p.semitones = -2;
        p.cents = 0.0f;
        p.mix = 1.0f;
        p.tone_hz = 5500.0f;
        chain->slots[0].type = DSP_SLOT_PITCH_SHIFTER;
        dsp_pitch_init(&chain->slots[0].params.pitch, &p);
        return 0;
    }
    if (strcmp(preset, "pitch_fifth") == 0) {
        dsp_pitch_params_t p;
        dsp_pitch_default_params(&p);
        p.semitones = 7;
        p.cents = 0.0f;
        p.mix = 0.5f;
        p.tone_hz = 5500.0f;
        chain->slots[0].type = DSP_SLOT_PITCH_SHIFTER;
        dsp_pitch_init(&chain->slots[0].params.pitch, &p);
        return 0;
    }
    if (strcmp(preset, "synth") == 0 || strcmp(preset, "synth_funk") == 0) {
        dsp_synth_params_t p;
        dsp_synth_default_params(&p);
        p.saw_level = 0.80f;
        p.square_level = 0.0f;
        p.sub_level = 0.65f;
        p.dry_level = 0.15f;
        p.cutoff_hz = 180.0f;
        p.resonance = 0.72f;
        p.env_amount = 0.90f;
        p.env_decay_ms = 160.0f;
        chain->slots[0].type = DSP_SLOT_BASS_SYNTH;
        dsp_synth_init(&chain->slots[0].params.synth, &p);
        return 0;
    }
    if (strcmp(preset, "synth_sub") == 0) {
        dsp_synth_params_t p;
        dsp_synth_default_params(&p);
        p.saw_level = 0.0f;
        p.square_level = 0.70f;
        p.sub_level = 0.85f;
        p.dry_level = 0.10f;
        p.cutoff_hz = 110.0f;
        p.resonance = 0.40f;
        p.env_amount = 0.45f;
        p.env_decay_ms = 240.0f;
        chain->slots[0].type = DSP_SLOT_BASS_SYNTH;
        dsp_synth_init(&chain->slots[0].params.synth, &p);
        return 0;
    }
    if (strcmp(preset, "cab") == 0) {
        dsp_cab_ir_params_t p;
        dsp_cab_ir_default_params(&p);
        chain->slots[0].type = DSP_SLOT_CAB_IR;
        dsp_cab_ir_init(&chain->slots[0].params.cab_ir, &p);
        return 0;
    }
    return -1;
}

static int cmd_render(const char *preset, const char *in_path, const char *out_path, const char *ir_path) {
    WavData wav;
    DspChain chain;
    size_t pos = 0;

    if (wav_read_mono_f32(in_path, &wav) != 0) {
        fprintf(stderr, "Erro ao ler WAV: %s\n", in_path);
        return 1;
    }
    if (wav.sample_rate != DSP_SAMPLE_RATE_U32) {
        fprintf(stderr, "Sample rate invalido (%u != 48000)\n", wav.sample_rate);
        wav_free(&wav);
        return 1;
    }
    if (configure_preset(&chain, preset) != 0) {
        fprintf(stderr, "Preset desconhecido: %s\n", preset);
        wav_free(&wav);
        return 1;
    }
    if (ir_path != NULL && chain.slots[0].type == DSP_SLOT_CAB_IR) {
        WavData ir_wav;
        if (wav_read_mono_f32(ir_path, &ir_wav) != 0) {
            fprintf(stderr, "Erro ao ler IR WAV: %s\n", ir_path);
            wav_free(&wav);
            return 1;
        }
        if (ir_wav.sample_rate != DSP_SAMPLE_RATE_U32) {
            fprintf(stderr, "IR sample rate invalido (%u != 48000)\n", ir_wav.sample_rate);
            wav_free(&ir_wav);
            wav_free(&wav);
            return 1;
        }
        dsp_cab_ir_load(&chain.slots[0].params.cab_ir, ir_wav.samples, (uint32_t)ir_wav.num_frames);
        wav_free(&ir_wav);
    }

    while (pos < wav.num_frames) {
        uint32_t chunk = (uint32_t)(wav.num_frames - pos);
        if (chunk > DSP_BLOCK_SIZE) {
            chunk = DSP_BLOCK_SIZE;
        }
        dsp_chain_process(&chain, wav.samples + pos, chunk);
        pos += chunk;
    }

    if (wav_write_mono_f32(out_path, wav.sample_rate, wav.samples, wav.num_frames) != 0) {
        fprintf(stderr, "Erro ao gravar WAV: %s\n", out_path);
        wav_free(&wav);
        return 1;
    }

    wav_free(&wav);
    return 0;
}

static int cmd_bench(const char *preset, uint32_t seconds) {
    DspChain chain;
    float block[DSP_BLOCK_SIZE];
    uint64_t total_samples = (uint64_t)seconds * DSP_SAMPLE_RATE_U32;
    uint64_t processed = 0;
    float acc = 0.0f;
    uint32_t phase_idx = 0;

    if (configure_preset(&chain, preset) != 0) {
        fprintf(stderr, "Preset desconhecido: %s\n", preset);
        return 1;
    }

    while (processed < total_samples) {
        uint32_t i;
        uint32_t n = DSP_BLOCK_SIZE;
        if (processed + n > total_samples) {
            n = (uint32_t)(total_samples - processed);
        }
        for (i = 0; i < n; ++i) {
            float t = (float)phase_idx / DSP_SAMPLE_RATE;
            block[i] = 0.5f * dsp_sinf(DSP_TWO_PI * 55.0f * t);
            phase_idx++;
            if (phase_idx >= DSP_SAMPLE_RATE_U32) {
                phase_idx = 0;
            }
        }
        dsp_chain_process(&chain, block, n);
        acc += block[0] * 0.001f;
        processed += n;
    }

    printf("bench preset=%s samples=%llu acc=%.6f\n",
           preset, (unsigned long long)processed, (double)acc);
    return 0;
}

int main(int argc, char **argv) {
    const char *preset = NULL;
    const char *in_path = NULL;
    const char *out_path = NULL;
    const char *ir_path = NULL;
    uint32_t seconds = 10u;
    int i;

    if (argc < 2) {
        fprintf(stderr, "Uso: %s <render|bench> [opcoes]\n", argv[0]);
        return 2;
    }

    if (strcmp(argv[1], "render") == 0) {
        for (i = 2; i < argc; ++i) {
            if (strcmp(argv[i], "--preset") == 0 && i + 1 < argc) {
                preset = argv[++i];
            } else if (strcmp(argv[i], "--in") == 0 && i + 1 < argc) {
                in_path = argv[++i];
            } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
                out_path = argv[++i];
            } else if (strcmp(argv[i], "--ir") == 0 && i + 1 < argc) {
                ir_path = argv[++i];
            }
        }
        if (!preset || !in_path || !out_path) {
            fprintf(stderr, "Argumentos obrigatorios: --preset --in --out\n");
            return 2;
        }
        return cmd_render(preset, in_path, out_path, ir_path);
    }

    if (strcmp(argv[1], "bench") == 0) {
        for (i = 2; i < argc; ++i) {
            if (strcmp(argv[i], "--preset") == 0 && i + 1 < argc) {
                preset = argv[++i];
            } else if (strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) {
                seconds = (uint32_t)atoi(argv[++i]);
            }
        }
        if (!preset || seconds == 0) {
            fprintf(stderr, "Argumentos obrigatorios: --preset --seconds\n");
            return 2;
        }
        return cmd_bench(preset, seconds);
    }

    fprintf(stderr, "Subcomando desconhecido: %s\n", argv[1]);
    return 2;
}
