#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <conio.h>
#include <io.h>
#else
#define _POSIX_C_SOURCE 200809L
#include <fcntl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#endif

#include "live_audio.h"

#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#pragma GCC diagnostic pop

#define LIVE_MAX_BLOCK 1024u

typedef struct {
    DspChain *active_chain;
    DspChain *staging_chain;
    volatile int swap_pending; /* 0 = idle, 1 = staging ready */

    volatile int slot_bypass[DSP_MAX_SLOTS];
    volatile int tuner_mute;
    volatile int quit;

    /* Telemetry written by audio thread, read by UI thread (lock-free) */
    volatile uint32_t in_peak_u;
    volatile uint32_t out_peak_u;
    volatile int clip_alert;
    volatile uint32_t cpu_pct_u;

    volatile int tuner_active;
    volatile int tuner_midi;
    volatile uint32_t tuner_freq_hz_u;
    volatile uint32_t tuner_cents_u;
    volatile uint32_t tuner_conf_u;
    volatile char tuner_note[4];

    uint32_t in_channels;
    uint32_t out_channels;
    uint32_t buffer_frames;
    int tuner_slot_idx;
} LiveState;

static volatile sig_atomic_t g_sigint_quit = 0;

static void handle_sigint(int sig) {
    (void)sig;
    g_sigint_quit = 1;
}

static inline void atomic_store_f32(volatile uint32_t *dst, float val) {
    uint32_t u;
    memcpy(&u, &val, sizeof(u));
    __atomic_store_n(dst, u, __ATOMIC_RELAXED);
}

static inline float atomic_load_f32(const volatile uint32_t *src) {
    uint32_t u = __atomic_load_n(src, __ATOMIC_RELAXED);
    float val;
    memcpy(&val, &u, sizeof(val));
    return val;
}

static uint64_t now_ns(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq = {{0}};
    LARGE_INTEGER cnt;
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    QueryPerformanceCounter(&cnt);
    return (uint64_t)((cnt.QuadPart * 1000000000ULL) / (uint64_t)freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}

static float lin_to_dbfs(float lin) {
    if (lin < 1.0e-6f) {
        return -120.0f;
    }
    return 20.0f * log10f(lin);
}

static int find_tuner_slot(const DspChain *c) {
    uint32_t i;
    for (i = 0u; i < DSP_MAX_SLOTS; ++i) {
        if (c->slots[i].type == DSP_SLOT_TUNER) {
            return (int)i;
        }
    }
    return -1;
}

static const char *slot_type_label(DspSlotType t) {
    switch (t) {
        case DSP_SLOT_GAIN_EQ:
            return "GainEQ";
        case DSP_SLOT_NOISE_GATE:
            return "Gate";
        case DSP_SLOT_COMPRESSOR:
            return "Comp";
        case DSP_SLOT_SUB_OCTAVER:
            return "OC-5";
        case DSP_SLOT_PITCH_SHIFTER:
            return "Pitch";
        case DSP_SLOT_BASS_SYNTH:
            return "Synth";
        case DSP_SLOT_CAB_IR:
            return "CabIR";
        case DSP_SLOT_AMP_NAM:
            return "AmpNAM";
        case DSP_SLOT_TUNER:
            return "Tuner";
        case DSP_SLOT_SPLIT:
            return "Split";
        case DSP_SLOT_BRANCH_B:
            return "BranchB";
        case DSP_SLOT_MERGE:
            return "Merge";
        default:
            return "Empty";
    }
}

static void sync_bypass_from_chain(LiveState *st, const DspChain *c) {
    uint32_t i;
    for (i = 0u; i < DSP_MAX_SLOTS; ++i) {
        __atomic_store_n(&st->slot_bypass[i], c->slots[i].bypassed ? 1 : 0, __ATOMIC_RELEASE);
    }
    st->tuner_slot_idx = find_tuner_slot(c);
    if (st->tuner_slot_idx >= 0) {
        int m = c->slots[st->tuner_slot_idx].params.tuner.params.mute_when_active ? 1 : 0;
        __atomic_store_n(&st->tuner_mute, m, __ATOMIC_RELEASE);
    }
}

static void live_data_callback(ma_device *pDevice, void *pOutput, const void *pInput, ma_uint32 frameCount) {
    LiveState *st = (LiveState *)pDevice->pUserData;
    const float *in = (const float *)pInput;
    float *out = (float *)pOutput;
    float mono[LIVE_MAX_BLOCK];
    uint32_t n = frameCount;
    uint32_t i;
    uint32_t ch;
    uint64_t t0;
    uint64_t t1;
    float in_pk = 0.0f;
    float out_pk = 0.0f;
    int clipped = 0;
    DspChain *chain;

    if (n > LIVE_MAX_BLOCK) {
        n = LIVE_MAX_BLOCK;
    }

    /* Swap chain lock-free if UI prepared a new preset */
    if (__atomic_load_n(&st->swap_pending, __ATOMIC_ACQUIRE) == 1) {
        DspChain *tmp = st->active_chain;
        st->active_chain = st->staging_chain;
        st->staging_chain = tmp;
        st->tuner_slot_idx = find_tuner_slot(st->active_chain);
        __atomic_store_n(&st->swap_pending, 0, __ATOMIC_RELEASE);
    }

    chain = st->active_chain;

    /* Apply atomic bypass and tuner mute flags */
    for (i = 0u; i < DSP_MAX_SLOTS; ++i) {
        chain->slots[i].bypassed = (__atomic_load_n(&st->slot_bypass[i], __ATOMIC_RELAXED) != 0);
    }
    if (st->tuner_slot_idx >= 0) {
        dsp_tuner_params_t tp = chain->slots[st->tuner_slot_idx].params.tuner.params;
        tp.mute_when_active = (__atomic_load_n(&st->tuner_mute, __ATOMIC_RELAXED) != 0);
        dsp_tuner_set_params(&chain->slots[st->tuner_slot_idx].params.tuner, &tp);
    }

    if (in != NULL) {
        uint32_t inch = st->in_channels > 0u ? st->in_channels : 1u;
        float inv_ch = 1.0f / (float)inch;
        for (i = 0u; i < n; ++i) {
            float sum = 0.0f;
            float a;
            for (ch = 0u; ch < inch; ++ch) {
                sum += in[i * inch + ch];
            }
            mono[i] = sum * inv_ch;
            a = fabsf(mono[i]);
            if (a > in_pk) {
                in_pk = a;
            }
        }
    } else {
        for (i = 0u; i < n; ++i) {
            mono[i] = 0.0f;
        }
    }

    t0 = now_ns();
    dsp_chain_process(chain, mono, n);
    t1 = now_ns();

    for (i = 0u; i < n; ++i) {
        float a = fabsf(mono[i]);
        if (a > out_pk) {
            out_pk = a;
        }
        if (a >= 0.98f) {
            clipped = 1;
        }
    }

    if (out != NULL) {
        uint32_t outch = st->out_channels > 0u ? st->out_channels : 1u;
        for (i = 0u; i < n; ++i) {
            float s = mono[i];
            for (ch = 0u; ch < outch; ++ch) {
                out[i * outch + ch] = s;
            }
        }
    }

    /* Publish telemetry */
    {
        float budget_ns = ((float)n / 48000.0f) * 1.0e9f;
        float cpu = ((float)(t1 - t0) / budget_ns) * 100.0f;
        atomic_store_f32(&st->in_peak_u, in_pk);
        atomic_store_f32(&st->out_peak_u, out_pk);
        __atomic_store_n(&st->clip_alert, clipped, __ATOMIC_RELAXED);
        atomic_store_f32(&st->cpu_pct_u, cpu);
    }

    if (st->tuner_slot_idx >= 0) {
        dsp_tuner_result_t tr;
        dsp_tuner_get_result(&chain->slots[st->tuner_slot_idx].params.tuner, &tr);
        __atomic_store_n(&st->tuner_active, tr.active ? 1 : 0, __ATOMIC_RELAXED);
        __atomic_store_n(&st->tuner_midi, tr.midi_note, __ATOMIC_RELAXED);
        atomic_store_f32(&st->tuner_freq_hz_u, tr.freq_hz);
        atomic_store_f32(&st->tuner_cents_u, tr.cents);
        atomic_store_f32(&st->tuner_conf_u, tr.confidence);
        st->tuner_note[0] = tr.note_name[0];
        st->tuner_note[1] = tr.note_name[1];
        st->tuner_note[2] = tr.note_name[2];
        st->tuner_note[3] = tr.note_name[3];
    }
}

int live_list_devices(void) {
    ma_context ctx;
    ma_device_info *pPlayback = NULL;
    ma_uint32 playbackCount = 0;
    ma_device_info *pCapture = NULL;
    ma_uint32 captureCount = 0;
    ma_uint32 i;

    if (ma_context_init(NULL, 0, NULL, &ctx) != MA_SUCCESS) {
        fprintf(stderr, "Erro ao inicializar contexto de audio.\n");
        return 1;
    }

    if (ma_context_get_devices(&ctx, &pPlayback, &playbackCount, &pCapture, &captureCount) != MA_SUCCESS) {
        fprintf(stderr, "Erro ao enumerar dispositivos de audio.\n");
        ma_context_uninit(&ctx);
        return 1;
    }

    printf("=== Dispositivos de Captura (Entrada) ===\n");
    for (i = 0; i < captureCount; ++i) {
        printf("  [%u] %s%s\n", (unsigned)i, pCapture[i].name, pCapture[i].isDefault ? " (default)" : "");
    }
    if (captureCount == 0) {
        printf("  (nenhum dispositivo de captura encontrado)\n");
    }

    printf("=== Dispositivos de Reproducao (Saida) ===\n");
    for (i = 0; i < playbackCount; ++i) {
        printf("  [%u] %s%s\n", (unsigned)i, pPlayback[i].name, pPlayback[i].isDefault ? " (default)" : "");
    }
    if (playbackCount == 0) {
        printf("  (nenhum dispositivo de reproducao encontrado)\n");
    }

    ma_context_uninit(&ctx);
    return 0;
}

static void render_tui(const LiveState *st, const char *preset_name, int is_tty) {
    float in_db = lin_to_dbfs(atomic_load_f32(&st->in_peak_u));
    float out_db = lin_to_dbfs(atomic_load_f32(&st->out_peak_u));
    int clip = __atomic_load_n(&st->clip_alert, __ATOMIC_RELAXED);
    float cpu = atomic_load_f32(&st->cpu_pct_u);
    int t_act = __atomic_load_n(&st->tuner_active, __ATOMIC_RELAXED);
    float t_freq = atomic_load_f32(&st->tuner_freq_hz_u);
    float t_cents = atomic_load_f32(&st->tuner_cents_u);
    int t_mute = __atomic_load_n(&st->tuner_mute, __ATOMIC_RELAXED);
    char note[4];
    char bar[22];
    int pos;
    int i;
    const DspChain *c = st->active_chain;

    if (!is_tty) {
        return;
    }

    note[0] = st->tuner_note[0];
    note[1] = st->tuner_note[1];
    note[2] = st->tuner_note[2];
    note[3] = '\0';
    if (note[0] == '\0') {
        note[0] = '-';
        note[1] = '-';
        note[2] = '\0';
    }

    for (i = 0; i < 21; ++i) {
        bar[i] = (i == 10) ? '|' : '-';
    }
    bar[21] = '\0';
    if (t_act) {
        pos = 10 + (int)(t_cents / 5.0f);
        if (pos < 0) {
            pos = 0;
        } else if (pos > 20) {
            pos = 20;
        }
        bar[pos] = '*';
    }

    printf("\033[H\033[J");
    printf("=== MK-300 LIVE DSP (48000 Hz | Buffer: %u | Preset: %s) ===\n",
           (unsigned)st->buffer_frames, preset_name);
    printf("IN: %6.1f dBFS | OUT: %6.1f dBFS | CPU: %5.1f%% %s\n",
           (double)in_db, (double)out_db, (double)cpu, clip ? "[CLIP!]" : "");
    printf("TUNER [%s]: %-3s | %6.2f Hz | %+5.1f cents [%s]\n",
           t_mute ? "MUTE" : "BYP ", t_act ? note : "--", (double)t_freq, (double)t_cents, bar);
    printf("CADEIA:\n");
    for (i = 0; i < (int)DSP_MAX_SLOTS; ++i) {
        if (c->slots[i].type == DSP_SLOT_EMPTY) {
            continue;
        }
        int byp = __atomic_load_n(&st->slot_bypass[i], __ATOMIC_RELAXED);
        printf("  [%d] %-8s (%s)\n", i + 1, slot_type_label(c->slots[i].type), byp ? "BYP" : "ON ");
    }
    printf("Teclas: [1-9] Bypass slot | [t] Tuner Mute | [p] Trocar preset | [n] Recarregar | [q] Sair\n");
    fflush(stdout);
}

int live_run(const LiveConfig *cfg, LiveConfigureFn configure_fn) {
    static DspChain chain_a;
    static DspChain chain_b;
    static const char *const k_presets[] = {"live_rig", "nam_cab", "octaver", "synth_funk", "cab"};
    const int num_presets = 5;
    int preset_idx = 0;
    const char *cur_preset = cfg->preset ? cfg->preset : "live_rig";
    LiveState st;
    ma_context ctx;
    ma_device_info *pPlayback = NULL;
    ma_uint32 playbackCount = 0;
    ma_device_info *pCapture = NULL;
    ma_uint32 captureCount = 0;
    ma_device_config dev_cfg;
    ma_device dev;
    ma_backend backends[4];
    ma_uint32 backend_count = 0;
#ifdef _WIN32
    int is_tty = _isatty(_fileno(stdin));
#else
    struct termios old_tio;
    struct termios new_tio;
    int is_tty = isatty(STDIN_FILENO);
    int old_flags = 0;
#endif
    uint64_t start_ns;
    int i;

    for (i = 0; i < num_presets; ++i) {
        if (strcmp(cur_preset, k_presets[i]) == 0) {
            preset_idx = i;
            break;
        }
    }

    if (configure_fn(&chain_a, cur_preset, cfg->nam_path, cfg->ir_path) != 0) {
        fprintf(stderr, "Preset desconhecido para live: %s\n", cur_preset);
        return 1;
    }

    memset(&st, 0, sizeof(st));
    st.active_chain = &chain_a;
    st.staging_chain = &chain_b;
    st.buffer_frames = cfg->buffer_frames > 0u ? cfg->buffer_frames : 64u;
    if (st.buffer_frames < 32u) {
        st.buffer_frames = 32u;
    } else if (st.buffer_frames > LIVE_MAX_BLOCK) {
        st.buffer_frames = LIVE_MAX_BLOCK;
    }
    sync_bypass_from_chain(&st, &chain_a);

    if (cfg->use_dummy) {
        backends[0] = ma_backend_null;
        backend_count = 1;
    }

    if (ma_context_init(backend_count > 0 ? backends : NULL, backend_count, NULL, &ctx) != MA_SUCCESS) {
        fprintf(stderr, "Erro ao inicializar contexto miniaudio.\n");
        return 1;
    }

    ma_context_get_devices(&ctx, &pPlayback, &playbackCount, &pCapture, &captureCount);

    dev_cfg = ma_device_config_init(ma_device_type_duplex);
    dev_cfg.sampleRate = DSP_SAMPLE_RATE_U32;
    dev_cfg.periodSizeInFrames = st.buffer_frames;
    dev_cfg.capture.format = ma_format_f32;
    dev_cfg.capture.channels = 1;
    dev_cfg.playback.format = ma_format_f32;
    dev_cfg.playback.channels = 2;
    dev_cfg.dataCallback = live_data_callback;
    dev_cfg.pUserData = &st;

    if (cfg->in_dev >= 0 && (ma_uint32)cfg->in_dev < captureCount) {
        dev_cfg.capture.pDeviceID = &pCapture[cfg->in_dev].id;
    }
    if (cfg->out_dev >= 0 && (ma_uint32)cfg->out_dev < playbackCount) {
        dev_cfg.playback.pDeviceID = &pPlayback[cfg->out_dev].id;
    }

    if (ma_device_init(&ctx, &dev_cfg, &dev) != MA_SUCCESS) {
        fprintf(stderr, "Erro ao abrir dispositivo de audio duplex (48kHz, buffer=%u).\n",
                (unsigned)st.buffer_frames);
        ma_context_uninit(&ctx);
        return 1;
    }

    st.in_channels = dev.capture.channels;
    st.out_channels = dev.playback.channels;

    if (ma_device_start(&dev) != MA_SUCCESS) {
        fprintf(stderr, "Erro ao iniciar stream de audio.\n");
        ma_device_uninit(&dev);
        ma_context_uninit(&ctx);
        return 1;
    }

    signal(SIGINT, handle_sigint);

    if (is_tty) {
#ifdef _WIN32
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD dwMode = 0;
        if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &dwMode)) {
            SetConsoleMode(hOut, dwMode | 0x0004u); /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */
        }
#else
        tcgetattr(STDIN_FILENO, &old_tio);
        new_tio = old_tio;
        new_tio.c_lflag &= (tcflag_t)~(ICANON | ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &new_tio);
        old_flags = fcntl(STDIN_FILENO, F_GETFL, 0);
        fcntl(STDIN_FILENO, F_SETFL, old_flags | O_NONBLOCK);
#endif
    }

    start_ns = now_ns();
    while (!g_sigint_quit && !st.quit) {
        if (cfg->duration_sec > 0u) {
            if ((now_ns() - start_ns) >= (uint64_t)cfg->duration_sec * 1000000000ULL) {
                break;
            }
        }

        if (is_tty) {
            char ch;
#ifdef _WIN32
            while (_kbhit()) {
                ch = (char)_getch();
#else
            while (read(STDIN_FILENO, &ch, 1) == 1) {
#endif
                if (ch == 'q' || ch == 'Q') {
                    st.quit = 1;
                } else if (ch >= '1' && ch <= '9') {
                    int idx = ch - '1';
                    int cur = __atomic_load_n(&st.slot_bypass[idx], __ATOMIC_RELAXED);
                    __atomic_store_n(&st.slot_bypass[idx], cur ? 0 : 1, __ATOMIC_RELEASE);
                } else if (ch == 't' || ch == 'T') {
                    int cur = __atomic_load_n(&st.tuner_mute, __ATOMIC_RELAXED);
                    __atomic_store_n(&st.tuner_mute, cur ? 0 : 1, __ATOMIC_RELEASE);
                } else if (ch == 'p' || ch == 'P') {
                    preset_idx = (preset_idx + 1) % num_presets;
                    cur_preset = k_presets[preset_idx];
                    if (__atomic_load_n(&st.swap_pending, __ATOMIC_ACQUIRE) == 0) {
                        if (configure_fn(st.staging_chain, cur_preset, cfg->nam_path, cfg->ir_path) == 0) {
                            sync_bypass_from_chain(&st, st.staging_chain);
                            __atomic_store_n(&st.swap_pending, 1, __ATOMIC_RELEASE);
                        }
                    }
                } else if (ch == 'n' || ch == 'N') {
                    if (__atomic_load_n(&st.swap_pending, __ATOMIC_ACQUIRE) == 0) {
                        if (configure_fn(st.staging_chain, cur_preset, cfg->nam_path, cfg->ir_path) == 0) {
                            sync_bypass_from_chain(&st, st.staging_chain);
                            __atomic_store_n(&st.swap_pending, 1, __ATOMIC_RELEASE);
                        }
                    }
                }
            }
            render_tui(&st, cur_preset, is_tty);
        }

#ifdef _WIN32
        Sleep(55);
#else
        {
            struct timespec slp;
            slp.tv_sec = 0;
            slp.tv_nsec = 55000000L; /* ~18 Hz UI refresh */
            nanosleep(&slp, NULL);
        }
#endif
    }

    if (is_tty) {
#ifndef _WIN32
        fcntl(STDIN_FILENO, F_SETFL, old_flags);
        tcsetattr(STDIN_FILENO, TCSANOW, &old_tio);
#endif
        printf("\n");
    }

    ma_device_uninit(&dev);
    ma_context_uninit(&ctx);
    printf("Live encerrado (preset=%s, buffer=%u, cpu_last=%.2f%%).\n",
           cur_preset, (unsigned)st.buffer_frames,
           (double)atomic_load_f32(&st.cpu_pct_u));
    return 0;
}
