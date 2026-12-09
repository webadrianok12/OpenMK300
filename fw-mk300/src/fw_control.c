#include "fw_audio.h"
#include "fw_control.h"
#include "fw_transport.h"
#include "fw_upload.h"

static FwControlState g_ctrl;
static FwGlobalConfig g_glob;

static float read_f32_le(const uint8_t *p) {
    union {
        uint32_t u;
        float f;
    } cvt;
    cvt.u = ((uint32_t)p[0]) |
            ((uint32_t)p[1] << 8) |
            ((uint32_t)p[2] << 16) |
            ((uint32_t)p[3] << 24);
    return dsp_sanitize(cvt.f);
}

static void write_f32_le(uint8_t *p, float v) {
    union {
        uint32_t u;
        float f;
    } cvt;
    cvt.f = dsp_sanitize(v);
    p[0] = (uint8_t)(cvt.u & 0xFFU);
    p[1] = (uint8_t)((cvt.u >> 8) & 0xFFU);
    p[2] = (uint8_t)((cvt.u >> 16) & 0xFFU);
    p[3] = (uint8_t)((cvt.u >> 24) & 0xFFU);
}

static void write_i32_le(uint8_t *p, int32_t v) {
    uint32_t u = (uint32_t)v;
    p[0] = (uint8_t)(u & 0xFFU);
    p[1] = (uint8_t)((u >> 8) & 0xFFU);
    p[2] = (uint8_t)((u >> 16) & 0xFFU);
    p[3] = (uint8_t)((u >> 24) & 0xFFU);
}

static void init_slot_defaults(DspSlot *slot, DspSlotType type) {
    slot->type = type;
    switch (type) {
        case DSP_SLOT_GAIN_EQ:
            dsp_gain_eq_init(&slot->params.gain_eq, 1.0f, false, 3200.0f);
            break;
        case DSP_SLOT_NOISE_GATE:
            dsp_gate_init(&slot->params.gate, -48.0f, -54.0f, 1.5f, 40.0f, 90.0f, -80.0f);
            break;
        case DSP_SLOT_COMPRESSOR:
            dsp_comp_init(&slot->params.comp, -18.0f, 4.0f, 2.0f, 120.0f, 3.0f, 90.0f, 1.0f);
            break;
        case DSP_SLOT_SUB_OCTAVER: {
            dsp_octaver_params_t p;
            dsp_octaver_default_params(&p);
            dsp_octaver_init(&slot->params.octaver, &p);
            break;
        }
        case DSP_SLOT_PITCH_SHIFTER: {
            dsp_pitch_params_t p;
            dsp_pitch_default_params(&p);
            dsp_pitch_init(&slot->params.pitch, &p);
            break;
        }
        case DSP_SLOT_BASS_SYNTH: {
            dsp_synth_params_t p;
            dsp_synth_default_params(&p);
            dsp_synth_init(&slot->params.synth, &p);
            break;
        }
        case DSP_SLOT_CAB_IR: {
            dsp_cab_ir_params_t p;
            dsp_cab_ir_default_params(&p);
            dsp_cab_ir_init(&slot->params.cab_ir, &p);
            dsp_cab_ir_load_default_bass_cab(&slot->params.cab_ir);
            break;
        }
        case DSP_SLOT_AMP_NAM: {
            dsp_amp_nam_params_t p;
            dsp_amp_nam_default_params(&p);
            dsp_amp_nam_init(&slot->params.amp_nam, &p);
            dsp_amp_nam_load_default_bass_drive(&slot->params.amp_nam);
            break;
        }
        case DSP_SLOT_TUNER: {
            dsp_tuner_params_t p;
            dsp_tuner_default_params(&p);
            dsp_tuner_init(&slot->params.tuner, &p);
            break;
        }
        case DSP_SLOT_MERGE:
            slot->params.merge.mix_b = 0.5f;
            slot->params.merge.invert_phase_b = 0U;
            break;
        default:
            break;
    }
}

static void apply_param_to_slot(DspSlot *slot, uint8_t param_idx, float val) {
    switch (slot->type) {
        case DSP_SLOT_GAIN_EQ:
            if (param_idx == 0U) {
                slot->params.gain_eq.gain_lin = dsp_clampf(val, 0.0f, 4.0f);
            } else if (param_idx == 1U) {
                dsp_gain_eq_init(&slot->params.gain_eq, slot->params.gain_eq.gain_lin, val >= 0.5f, 3200.0f);
            }
            break;
        case DSP_SLOT_SUB_OCTAVER: {
            dsp_octaver_params_t p = slot->params.octaver.params;
            if (param_idx == 0U) p.dry_level = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 1U) p.sub1_level = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 2U) p.sub2_level = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 3U) p.oct_up_level = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 4U) p.tone_hz = dsp_clampf(val, 100.0f, 8000.0f);
            dsp_octaver_set_params(&slot->params.octaver, &p);
            break;
        }
        case DSP_SLOT_PITCH_SHIFTER: {
            dsp_pitch_params_t p = slot->params.pitch.params;
            if (param_idx == 0U) p.semitones = (int8_t)dsp_clampf(val, -12.0f, 12.0f);
            else if (param_idx == 1U) p.mix = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 2U) p.tone_hz = dsp_clampf(val, 200.0f, 12000.0f);
            dsp_pitch_set_params(&slot->params.pitch, &p);
            break;
        }
        case DSP_SLOT_BASS_SYNTH: {
            dsp_synth_params_t p = slot->params.synth.params;
            if (param_idx == 0U) p.cutoff_hz = dsp_clampf(val, 40.0f, 8000.0f);
            else if (param_idx == 1U) p.resonance = dsp_clampf(val, 0.0f, 0.95f);
            else if (param_idx == 2U) p.env_amount = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 3U) p.sub_level = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 4U) p.dry_level = dsp_clampf(val, 0.0f, 1.0f);
            dsp_synth_set_params(&slot->params.synth, &p);
            break;
        }
        case DSP_SLOT_AMP_NAM: {
            dsp_amp_nam_params_t p = slot->params.amp_nam.params;
            if (param_idx == 0U) p.input_gain_db = dsp_clampf(val, -18.0f, 18.0f);
            else if (param_idx == 1U) p.bass_db = dsp_clampf(val, -12.0f, 12.0f);
            else if (param_idx == 2U) p.mid_db = dsp_clampf(val, -12.0f, 12.0f);
            else if (param_idx == 3U) p.treble_db = dsp_clampf(val, -12.0f, 12.0f);
            else if (param_idx == 4U) p.output_db = dsp_clampf(val, -18.0f, 18.0f);
            else if (param_idx == 5U) p.mix = dsp_clampf(val, 0.0f, 1.0f);
            dsp_amp_nam_set_params(&slot->params.amp_nam, &p);
            break;
        }
        case DSP_SLOT_CAB_IR: {
            dsp_cab_ir_params_t p = slot->params.cab_ir.params;
            if (param_idx == 0U) p.hpf_hz = dsp_clampf(val, 0.0f, 200.0f);
            else if (param_idx == 1U) p.lpf_hz = dsp_clampf(val, 0.0f, 16000.0f);
            else if (param_idx == 2U) p.mix = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 3U) p.level_db = dsp_clampf(val, -12.0f, 12.0f);
            dsp_cab_ir_set_params(&slot->params.cab_ir, &p);
            break;
        }
        case DSP_SLOT_TUNER: {
            dsp_tuner_params_t p = slot->params.tuner.params;
            if (param_idx == 0U) p.a4_hz = dsp_clampf(val, 432.0f, 445.0f);
            else if (param_idx == 1U) p.mute_when_active = (val >= 0.5f);
            dsp_tuner_set_params(&slot->params.tuner, &p);
            break;
        }
        case DSP_SLOT_MERGE:
            if (param_idx == 0U) slot->params.merge.mix_b = dsp_clampf(val, 0.0f, 1.0f);
            else if (param_idx == 1U) slot->params.merge.invert_phase_b = (val >= 0.5f) ? 1U : 0U;
            break;
        default:
            break;
    }
}

static void swap_slots_inplace(DspSlot *a, DspSlot *b) {
    uint32_t *pa = (uint32_t *)(void *)a;
    uint32_t *pb = (uint32_t *)(void *)b;
    uint32_t words = (uint32_t)(sizeof(DspSlot) / sizeof(uint32_t));
    uint32_t i;
    for (i = 0U; i < words; ++i) {
        uint32_t t = pa[i];
        pa[i] = pb[i];
        pb[i] = t;
    }
}

static void apply_scene_to_chain(uint8_t scene_idx) {
    DspChain *chain = fw_audio_get_chain();
    const FwSceneSnapshot *sc = &g_ctrl.scenes[scene_idx];
    uint32_t s;
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        uint8_t p;
        chain->slots[s].bypassed = sc->bypassed[s];
        for (p = 0U; p < sc->param_count[s] && p < FW_MAX_SLOT_PARAMS; ++p) {
            apply_param_to_slot(&chain->slots[s], p, sc->params[s][p]);
        }
    }
}

void fw_control_init(void) {
    DspChain *chain = fw_audio_get_chain();
    uint32_t sc;
    uint32_t s;
    uint32_t p;

    g_ctrl.active_scene = 0U;
    g_ctrl.expr_pedal_norm = 1.0f;
    g_ctrl.handled_messages = 0U;
    g_ctrl.nack_count = 0U;

    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        g_ctrl.slot_lanes[s] = 0U;
    }
    g_ctrl.slot_lanes[3] = 1U;
    g_ctrl.slot_lanes[5] = 2U;

    for (sc = 0U; sc < FW_NUM_SCENES; ++sc) {
        for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
            g_ctrl.scenes[sc].bypassed[s] = chain->slots[s].bypassed;
            g_ctrl.scenes[sc].param_count[s] = 0U;
            for (p = 0U; p < FW_MAX_SLOT_PARAMS; ++p) {
                g_ctrl.scenes[sc].params[s][p] = 0.0f;
            }
        }
    }

    fw_control_default_global(&g_glob);
    fw_audio_set_post_gain(1.0f);
}

bool fw_control_select_scene(uint8_t scene_idx) {
    if (scene_idx >= FW_NUM_SCENES) {
        return false;
    }
    g_ctrl.active_scene = scene_idx;
    apply_scene_to_chain(scene_idx);
    return true;
}

void fw_control_set_expr_pedal(float normalized_0_to_1) {
    float norm = dsp_clampf(dsp_sanitize(normalized_0_to_1), 0.0f, 1.0f);
    g_ctrl.expr_pedal_norm = norm;
    fw_audio_set_post_gain((g_glob.expr_invert != 0U) ? (1.0f - norm) : norm);
}

bool fw_control_set_slot_bypass(uint8_t slot_idx, bool bypassed) {
    DspChain *chain = fw_audio_get_chain();
    if (slot_idx >= DSP_MAX_SLOTS) {
        return false;
    }
    chain->slots[slot_idx].bypassed = bypassed;
    g_ctrl.scenes[g_ctrl.active_scene].bypassed[slot_idx] = bypassed;
    return true;
}

bool fw_control_set_param(uint8_t slot_idx, uint8_t param_idx, float value) {
    DspChain *chain = fw_audio_get_chain();
    FwSceneSnapshot *sc = &g_ctrl.scenes[g_ctrl.active_scene];
    float clean = dsp_sanitize(value);

    if (slot_idx >= DSP_MAX_SLOTS || param_idx >= FW_MAX_SLOT_PARAMS) {
        return false;
    }

    sc->params[slot_idx][param_idx] = clean;
    if (param_idx + 1U > sc->param_count[slot_idx]) {
        sc->param_count[slot_idx] = (uint8_t)(param_idx + 1U);
    }
    apply_param_to_slot(&chain->slots[slot_idx], param_idx, clean);
    return true;
}

bool fw_control_send_tuner_telemetry(uint8_t seq) {
    const FwAudioStats *st = fw_audio_get_stats();
    uint8_t payload[17];

    write_f32_le(&payload[0], st->tuner_freq_hz);
    write_f32_le(&payload[4], st->tuner_cents);
    write_f32_le(&payload[8], st->tuner_confidence);
    write_i32_le(&payload[12], st->tuner_midi_note);
    payload[16] = st->tuner_active ? 1U : 0U;

    return fw_transport_send_frame(FW_MSG_TUNER_TELEMETRY, seq, payload, (uint16_t)sizeof(payload));
}

static void send_ack(uint8_t acked_type, uint8_t seq) {
    uint8_t p[2];
    p[0] = acked_type;
    p[1] = seq;
    (void)fw_transport_send_frame(FW_MSG_ACK, seq, p, 2U);
}

static void send_nack(uint8_t rejected_type, uint8_t seq, uint8_t err_code) {
    uint8_t p[2];
    p[0] = rejected_type;
    p[1] = err_code;
    g_ctrl.nack_count++;
    (void)fw_transport_send_frame(FW_MSG_NACK, seq, p, 2U);
}

static bool handle_chain_sync(const FwSysExMessage *msg) {
    DspChain *chain = fw_audio_get_chain();
    uint32_t pos = 2U;
    uint8_t scene_idx;
    uint8_t slot_count;
    uint8_t s;

    if (msg->payload_len < 2U) {
        return false;
    }
    scene_idx = msg->payload[0];
    slot_count = msg->payload[1];
    if (scene_idx >= FW_NUM_SCENES || slot_count > DSP_MAX_SLOTS) {
        return false;
    }

    g_ctrl.active_scene = scene_idx;

    for (s = 0U; s < slot_count; ++s) {
        uint8_t type_id;
        uint8_t lane;
        uint8_t bypassed;
        uint8_t pcount;
        uint8_t p;

        if (pos + 4U > msg->payload_len) {
            return false;
        }
        type_id = msg->payload[pos++];
        lane = msg->payload[pos++];
        bypassed = msg->payload[pos++];
        pcount = msg->payload[pos++];

        if (pos + (uint32_t)pcount * 4U > msg->payload_len) {
            return false;
        }
        if (type_id > (uint8_t)DSP_SLOT_MERGE) {
            return false;
        }

        if (chain->slots[s].type != (DspSlotType)type_id) {
            init_slot_defaults(&chain->slots[s], (DspSlotType)type_id);
        }
        g_ctrl.slot_lanes[s] = lane;
        chain->slots[s].bypassed = (bypassed != 0U);
        g_ctrl.scenes[scene_idx].bypassed[s] = (bypassed != 0U);
        g_ctrl.scenes[scene_idx].param_count[s] = (pcount <= FW_MAX_SLOT_PARAMS) ? pcount : (uint8_t)FW_MAX_SLOT_PARAMS;

        for (p = 0U; p < pcount; ++p) {
            float val = read_f32_le(&msg->payload[pos]);
            pos += 4U;
            if (p < FW_MAX_SLOT_PARAMS) {
                g_ctrl.scenes[scene_idx].params[s][p] = val;
                apply_param_to_slot(&chain->slots[s], p, val);
            }
        }
    }

    return true;
}

static void send_preset_dump(uint8_t seq) {
    static uint8_t s_dump[FW_SYSEX_MAX_RAW_BYTES];
    DspChain *chain = fw_audio_get_chain();
    const FwSceneSnapshot *sc = &g_ctrl.scenes[g_ctrl.active_scene];
    uint16_t pos = 0U;
    uint8_t s;

    s_dump[pos++] = g_ctrl.active_scene;
    s_dump[pos++] = (uint8_t)DSP_MAX_SLOTS;

    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        uint8_t pcount = sc->param_count[s];
        uint8_t p;
        if ((uint32_t)pos + 4U + (uint32_t)pcount * 4U > FW_SYSEX_MAX_RAW_BYTES) {
            break;
        }
        s_dump[pos++] = (uint8_t)chain->slots[s].type;
        s_dump[pos++] = g_ctrl.slot_lanes[s];
        s_dump[pos++] = chain->slots[s].bypassed ? 1U : 0U;
        s_dump[pos++] = pcount;
        for (p = 0U; p < pcount; ++p) {
            write_f32_le(&s_dump[pos], sc->params[s][p]);
            pos = (uint16_t)(pos + 4U);
        }
    }

    (void)fw_transport_send_frame(FW_MSG_PRESET_DUMP_DATA, seq, s_dump, pos);
}

void fw_control_handle_frame(const FwSysExMessage *msg) {
    if (msg == (const FwSysExMessage *)0) {
        return;
    }

    g_ctrl.handled_messages++;

    switch (msg->msg_type) {
        case FW_MSG_PING: {
            const uint8_t pong[4] = {'M', 'K', '3', '0'};
            (void)fw_transport_send_frame(FW_MSG_PONG, msg->seq, pong, 4U);
            break;
        }
        case FW_MSG_PARAM_SET_LIVE:
            if (msg->payload_len < 6U) {
                send_nack(msg->msg_type, msg->seq, 1U);
                break;
            }
            if (fw_control_set_param(msg->payload[0], msg->payload[1], read_f32_le(&msg->payload[2]))) {
                send_ack(msg->msg_type, msg->seq);
            } else {
                send_nack(msg->msg_type, msg->seq, 2U);
            }
            break;

        case FW_MSG_SLOT_BYPASS:
            if (msg->payload_len < 2U) {
                send_nack(msg->msg_type, msg->seq, 1U);
                break;
            }
            if (fw_control_set_slot_bypass(msg->payload[0], msg->payload[1] != 0U)) {
                send_ack(msg->msg_type, msg->seq);
            } else {
                send_nack(msg->msg_type, msg->seq, 2U);
            }
            break;

        case FW_MSG_SLOT_REORDER: {
            DspChain *chain = fw_audio_get_chain();
            uint8_t from_idx;
            uint8_t to_idx;
            uint8_t tmp_lane;

            if (msg->payload_len < 2U) {
                send_nack(msg->msg_type, msg->seq, 1U);
                break;
            }
            from_idx = msg->payload[0];
            to_idx = msg->payload[1];
            if (from_idx >= DSP_MAX_SLOTS || to_idx >= DSP_MAX_SLOTS) {
                send_nack(msg->msg_type, msg->seq, 2U);
                break;
            }
            if (from_idx != to_idx) {
                swap_slots_inplace(&chain->slots[from_idx], &chain->slots[to_idx]);
            }

            tmp_lane = g_ctrl.slot_lanes[from_idx];
            g_ctrl.slot_lanes[from_idx] = g_ctrl.slot_lanes[to_idx];
            g_ctrl.slot_lanes[to_idx] = tmp_lane;

            send_ack(msg->msg_type, msg->seq);
            break;
        }

        case FW_MSG_SLOT_SET_TYPE: {
            DspChain *chain = fw_audio_get_chain();
            uint8_t slot_idx;
            uint8_t type_id;

            if (msg->payload_len < 2U) {
                send_nack(msg->msg_type, msg->seq, 1U);
                break;
            }
            slot_idx = msg->payload[0];
            type_id = msg->payload[1];
            if (slot_idx >= DSP_MAX_SLOTS || type_id > (uint8_t)DSP_SLOT_MERGE) {
                send_nack(msg->msg_type, msg->seq, 2U);
                break;
            }
            init_slot_defaults(&chain->slots[slot_idx], (DspSlotType)type_id);
            send_ack(msg->msg_type, msg->seq);
            break;
        }

        case FW_MSG_SCENE_SELECT:
            if (msg->payload_len < 1U) {
                send_nack(msg->msg_type, msg->seq, 1U);
                break;
            }
            if (fw_control_select_scene(msg->payload[0])) {
                send_ack(msg->msg_type, msg->seq);
            } else {
                send_nack(msg->msg_type, msg->seq, 2U);
            }
            break;

        case FW_MSG_CHAIN_SYNC:
            if (handle_chain_sync(msg)) {
                send_ack(msg->msg_type, msg->seq);
            } else {
                send_nack(msg->msg_type, msg->seq, 3U);
            }
            break;

        case FW_MSG_PRESET_DUMP_REQ:
            send_preset_dump(msg->seq);
            break;

        case FW_MSG_NAM_UPLOAD_META:
        case FW_MSG_IR_UPLOAD_META:
        case FW_MSG_NAM_UPLOAD_CHUNK:
        case FW_MSG_IR_UPLOAD_CHUNK: {
            uint8_t err = 0U;
            if (fw_upload_handle(msg, &err)) {
                send_ack(msg->msg_type, msg->seq);
            } else {
                send_nack(msg->msg_type, msg->seq, err);
            }
            break;
        }

        default:
            send_nack(msg->msg_type, msg->seq, 0xFEU);
            break;
    }
}

void fw_control_poll(void) {
    fw_transport_poll(fw_control_handle_frame);
    /* Aplicacao de modelos recebidos acontece aqui, fora do caminho process_block. */
    fw_upload_apply_pending();
}

void fw_control_service(bool emit_tuner_telemetry) {
    static uint8_t s_tuner_seq = 0U;
    uint32_t pass;

    /* Drena frames SysEx ate o limite de 2048 B por ciclo nao-real-time. */
    for (pass = 0U; pass < 8U; ++pass) {
        fw_control_poll();
    }
    if (emit_tuner_telemetry) {
        (void)fw_control_send_tuner_telemetry(s_tuner_seq++);
    }
}

void fw_control_default_global(FwGlobalConfig *out) {
    if (out == (FwGlobalConfig *)0) {
        return;
    }
    out->last_preset = 0U;
    out->last_scene = 0U;
    out->expr_dest = (uint8_t)FW_EXPR_DEST_POST_VOLUME;
    out->expr_invert = 0U;
}

void fw_control_get_global(FwGlobalConfig *out) {
    if (out == (FwGlobalConfig *)0) {
        return;
    }
    *out = g_glob;
    out->last_scene = g_ctrl.active_scene;
}

bool fw_control_apply_global(const FwGlobalConfig *in) {
    if (in == (const FwGlobalConfig *)0 || in->expr_dest != (uint8_t)FW_EXPR_DEST_POST_VOLUME ||
        in->expr_invert > 1U || in->last_preset >= FW_PRESET_COUNT || in->last_scene >= FW_NUM_SCENES) {
        return false;
    }
    g_glob = *in;
    fw_control_set_expr_pedal(g_ctrl.expr_pedal_norm);
    return true;
}

static void scene_copy(FwSceneSnapshot *dst, const FwSceneSnapshot *src) {
    uint32_t s;
    uint32_t k;
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        dst->bypassed[s] = src->bypassed[s];
        dst->param_count[s] = src->param_count[s];
        for (k = 0U; k < FW_MAX_SLOT_PARAMS; ++k) {
            dst->params[s][k] = src->params[s][k];
        }
    }
}

void fw_control_capture_preset(FwPresetData *out) {
    DspChain *chain = fw_audio_get_chain();
    uint32_t s;
    if (out == (FwPresetData *)0) {
        return;
    }
    for (s = 0U; s < FW_PRESET_NAME_LEN; ++s) {
        out->name[s] = '\0';
    }
    out->active_scene = g_ctrl.active_scene;
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        out->slot_type[s] = (uint8_t)chain->slots[s].type;
        out->slot_lane[s] = g_ctrl.slot_lanes[s];
    }
    for (s = 0U; s < FW_NUM_SCENES; ++s) {
        scene_copy(&out->scenes[s], &g_ctrl.scenes[s]);
    }
}

bool fw_control_apply_preset(const FwPresetData *in) {
    DspChain *chain = fw_audio_get_chain();
    uint32_t s;
    uint32_t sc;
    if (in == (const FwPresetData *)0 || in->active_scene >= FW_NUM_SCENES) {
        return false;
    }
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        if (in->slot_type[s] > (uint8_t)DSP_SLOT_MERGE || in->slot_lane[s] > 2U) {
            return false;
        }
    }
    for (sc = 0U; sc < FW_NUM_SCENES; ++sc) {
        for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
            if (in->scenes[sc].param_count[s] > FW_MAX_SLOT_PARAMS) {
                return false;
            }
        }
    }
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        if ((uint8_t)chain->slots[s].type != in->slot_type[s]) {
            init_slot_defaults(&chain->slots[s], (DspSlotType)in->slot_type[s]);
        }
        g_ctrl.slot_lanes[s] = in->slot_lane[s];
    }
    for (sc = 0U; sc < FW_NUM_SCENES; ++sc) {
        scene_copy(&g_ctrl.scenes[sc], &in->scenes[sc]);
    }
    return fw_control_select_scene(in->active_scene);
}

const FwControlState *fw_control_get_state(void) {
    return &g_ctrl;
}
