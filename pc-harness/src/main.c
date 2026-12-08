#include "dsp_chain.h"
#include "live_audio.h"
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
    if (strcmp(preset, "nam") == 0) {
        dsp_amp_nam_params_t p;
        dsp_amp_nam_default_params(&p);
        p.input_gain_db = 4.0f;
        p.bass_db = 2.0f;
        p.mid_db = 1.5f;
        p.treble_db = 1.0f;
        p.output_db = 0.0f;
        p.mix = 1.0f;
        chain->slots[0].type = DSP_SLOT_AMP_NAM;
        dsp_amp_nam_init(&chain->slots[0].params.amp_nam, &p);
        return 0;
    }
    if (strcmp(preset, "nam_cab") == 0) {
        dsp_amp_nam_params_t np;
        dsp_cab_ir_params_t cp;
        dsp_amp_nam_default_params(&np);
        np.input_gain_db = 4.0f;
        np.bass_db = 2.0f;
        np.mid_db = 1.5f;
        np.treble_db = 1.0f;
        np.output_db = 0.0f;
        np.mix = 1.0f;
        chain->slots[0].type = DSP_SLOT_AMP_NAM;
        dsp_amp_nam_init(&chain->slots[0].params.amp_nam, &np);

        dsp_cab_ir_default_params(&cp);
        chain->slots[1].type = DSP_SLOT_CAB_IR;
        dsp_cab_ir_init(&chain->slots[1].params.cab_ir, &cp);
        return 0;
    }
    if (strcmp(preset, "tuner") == 0) {
        dsp_tuner_params_t tp;
        dsp_tuner_default_params(&tp);
        tp.a4_hz = 440.0f;
        tp.mute_when_active = false;
        chain->slots[0].type = DSP_SLOT_TUNER;
        dsp_tuner_init(&chain->slots[0].params.tuner, &tp);
        return 0;
    }
    if (strcmp(preset, "live_rig") == 0) {
        dsp_octaver_params_t op;
        dsp_pitch_params_t pp;
        dsp_synth_params_t sp;
        dsp_amp_nam_params_t np;
        dsp_cab_ir_params_t cp;
        dsp_tuner_params_t tp;

        chain->slots[0].type = DSP_SLOT_NOISE_GATE;
        dsp_gate_init(&chain->slots[0].params.gate, -38.0f, -46.0f, 2.0f, 60.0f, 80.0f, -65.0f);

        chain->slots[1].type = DSP_SLOT_COMPRESSOR;
        dsp_comp_init(&chain->slots[1].params.comp, -18.0f, 4.0f, 0.5f, 120.0f, 3.0f, 90.0f, 1.0f);

        dsp_octaver_default_params(&op);
        op.dry_level = 0.8f;
        op.sub1_level = 0.7f;
        chain->slots[2].type = DSP_SLOT_SUB_OCTAVER;
        chain->slots[2].bypassed = true;
        dsp_octaver_init(&chain->slots[2].params.octaver, &op);

        dsp_pitch_default_params(&pp);
        pp.semitones = 12;
        pp.mix = 0.5f;
        chain->slots[3].type = DSP_SLOT_PITCH_SHIFTER;
        chain->slots[3].bypassed = true;
        dsp_pitch_init(&chain->slots[3].params.pitch, &pp);

        dsp_synth_default_params(&sp);
        chain->slots[4].type = DSP_SLOT_BASS_SYNTH;
        chain->slots[4].bypassed = true;
        dsp_synth_init(&chain->slots[4].params.synth, &sp);

        dsp_amp_nam_default_params(&np);
        np.input_gain_db = 4.0f;
        np.bass_db = 2.0f;
        np.mid_db = 1.5f;
        np.treble_db = 1.0f;
        chain->slots[5].type = DSP_SLOT_AMP_NAM;
        dsp_amp_nam_init(&chain->slots[5].params.amp_nam, &np);

        dsp_cab_ir_default_params(&cp);
        chain->slots[6].type = DSP_SLOT_CAB_IR;
        dsp_cab_ir_init(&chain->slots[6].params.cab_ir, &cp);

        dsp_tuner_default_params(&tp);
        tp.a4_hz = 440.0f;
        tp.mute_when_active = false;
        chain->slots[7].type = DSP_SLOT_TUNER;
        dsp_tuner_init(&chain->slots[7].params.tuner, &tp);
        return 0;
    }
    return -1;
}

static int load_mknam_file(const char *path, dsp_nam_model_t *m) {
    FILE *f = fopen(path, "rb");
    uint32_t hdr[8];
    if (!f) {
        return -1;
    }
    if (fread(hdr, sizeof(uint32_t), 8, f) != 8) {
        fclose(f);
        return -1;
    }
    /* magic "MKNM" = 0x4D4E4B4D LE */
    if (hdr[0] != 0x4D4E4B4Du || hdr[1] != 1u || hdr[3] != DSP_SAMPLE_RATE_U32) {
        fclose(f);
        return -1;
    }
    m->arch = (DspNamArch)hdr[2];
    m->num_layers = hdr[4];
    m->channels_or_hidden = hdr[5];
    m->kernel_size = hdr[6];
    m->num_weights = hdr[7];
    m->gated = 0u;
    if (m->num_weights == 0u || m->num_weights > DSP_NAM_MAX_WEIGHTS) {
        fclose(f);
        return -1;
    }
    if (m->arch == DSP_NAM_ARCH_WAVENET) {
        if (m->num_layers > DSP_NAM_WN_MAX_LAYERS) {
            fclose(f);
            return -1;
        }
        if (fread(&m->gated, sizeof(uint32_t), 1, f) != 1 ||
            fread(m->dilations, sizeof(uint32_t), m->num_layers, f) != m->num_layers) {
            fclose(f);
            return -1;
        }
    }
    if (fread(m->weights, sizeof(float), m->num_weights, f) != m->num_weights) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}

static int configure_preset_with_assets(DspChain *chain, const char *preset, const char *nam_path, const char *ir_path) {
    uint32_t s;
    if (configure_preset(chain, preset) != 0) {
        return -1;
    }
    if (nam_path != NULL) {
        for (s = 0u; s < DSP_MAX_SLOTS; ++s) {
            if (chain->slots[s].type == DSP_SLOT_AMP_NAM) {
                dsp_nam_model_t m;
                if (load_mknam_file(nam_path, &m) != 0 ||
                    !dsp_amp_nam_load_model(&chain->slots[s].params.amp_nam, &m)) {
                    fprintf(stderr, "Erro ao carregar .mknam: %s\n", nam_path);
                    return -1;
                }
                break;
            }
        }
    }
    if (ir_path != NULL) {
        for (s = 0u; s < DSP_MAX_SLOTS; ++s) {
            if (chain->slots[s].type == DSP_SLOT_CAB_IR) {
                WavData ir_wav;
                if (wav_read_mono_f32(ir_path, &ir_wav) != 0) {
                    fprintf(stderr, "Erro ao ler IR WAV: %s\n", ir_path);
                    return -1;
                }
                if (ir_wav.sample_rate != DSP_SAMPLE_RATE_U32) {
                    fprintf(stderr, "IR sample rate invalido (%u != 48000)\n", ir_wav.sample_rate);
                    wav_free(&ir_wav);
                    return -1;
                }
                dsp_cab_ir_load(&chain->slots[s].params.cab_ir, ir_wav.samples, (uint32_t)ir_wav.num_frames);
                wav_free(&ir_wav);
                break;
            }
        }
    }
    return 0;
}

static int cmd_render(const char *preset, const char *in_path, const char *out_path, const char *ir_path, const char *nam_path) {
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
    if (configure_preset_with_assets(&chain, preset, nam_path, ir_path) != 0) {
        fprintf(stderr, "Erro ao configurar preset/assets: %s\n", preset);
        wav_free(&wav);
        return 1;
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

    if (chain.slots[0].type == DSP_SLOT_TUNER) {
        dsp_tuner_result_t tr;
        dsp_tuner_get_result(&chain.slots[0].params.tuner, &tr);
        printf("tuner active=%d note=%s midi=%d freq=%.2fHz cents=%.2f conf=%.3f\n",
               tr.active ? 1 : 0, tr.note_name, tr.midi_note,
               (double)tr.freq_hz, (double)tr.cents, (double)tr.confidence);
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
    const char *nam_path = NULL;
    uint32_t seconds = 10u;
    int i;

    if (argc < 2) {
        fprintf(stderr, "Uso: %s <render|bench|live|--live|--list-devices> [opcoes]\n", argv[0]);
        return 2;
    }

    if (strcmp(argv[1], "--list-devices") == 0 || strcmp(argv[1], "list-devices") == 0) {
        return live_list_devices();
    }

    if (strcmp(argv[1], "live") == 0 || strcmp(argv[1], "--live") == 0) {
        LiveConfig lcfg;
        lcfg.preset = "live_rig";
        lcfg.nam_path = NULL;
        lcfg.ir_path = NULL;
        lcfg.buffer_frames = 64u;
        lcfg.in_dev = -1;
        lcfg.out_dev = -1;
        lcfg.duration_sec = 0u;
        lcfg.use_dummy = 0;
        for (i = 2; i < argc; ++i) {
            if (strcmp(argv[i], "--preset") == 0 && i + 1 < argc) {
                lcfg.preset = argv[++i];
            } else if (strcmp(argv[i], "--nam") == 0 && i + 1 < argc) {
                lcfg.nam_path = argv[++i];
            } else if (strcmp(argv[i], "--ir") == 0 && i + 1 < argc) {
                lcfg.ir_path = argv[++i];
            } else if (strcmp(argv[i], "--buffer") == 0 && i + 1 < argc) {
                lcfg.buffer_frames = (uint32_t)atoi(argv[++i]);
            } else if (strcmp(argv[i], "--in-dev") == 0 && i + 1 < argc) {
                lcfg.in_dev = (int32_t)atoi(argv[++i]);
            } else if (strcmp(argv[i], "--out-dev") == 0 && i + 1 < argc) {
                lcfg.out_dev = (int32_t)atoi(argv[++i]);
            } else if (strcmp(argv[i], "--duration") == 0 && i + 1 < argc) {
                lcfg.duration_sec = (uint32_t)atoi(argv[++i]);
            } else if (strcmp(argv[i], "--dummy") == 0) {
                lcfg.use_dummy = 1;
            }
        }
        return live_run(&lcfg, configure_preset_with_assets);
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
            } else if (strcmp(argv[i], "--nam") == 0 && i + 1 < argc) {
                nam_path = argv[++i];
            }
        }
        if (!preset || !in_path || !out_path) {
            fprintf(stderr, "Argumentos obrigatorios: --preset --in --out\n");
            return 2;
        }
        return cmd_render(preset, in_path, out_path, ir_path, nam_path);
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
