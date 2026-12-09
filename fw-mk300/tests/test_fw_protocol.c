#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fw_audio.h"
#include "fw_control.h"
#include "fw_sysex.h"
#include "fw_transport.h"

typedef struct {
    uint8_t rx_buf[4096];
    uint32_t rx_head;
    uint32_t rx_tail;

    uint8_t tx_buf[4096];
    uint32_t tx_len;
} MockTransportBuf;

static void mock_rx_push(MockTransportBuf *m, const uint8_t *data, uint32_t len) {
    uint32_t i;
    for (i = 0U; i < len; ++i) {
        assert(m->rx_tail < sizeof(m->rx_buf));
        m->rx_buf[m->rx_tail++] = data[i];
    }
}

static bool mock_rx_pop_byte(void *ctx, uint8_t *out_byte) {
    MockTransportBuf *m = (MockTransportBuf *)ctx;
    if (m->rx_head >= m->rx_tail) {
        return false;
    }
    *out_byte = m->rx_buf[m->rx_head++];
    return true;
}

static bool mock_tx_write(void *ctx, const uint8_t *data, uint32_t len) {
    MockTransportBuf *m = (MockTransportBuf *)ctx;
    if (m->tx_len + len > sizeof(m->tx_buf)) {
        return false;
    }
    memcpy(&m->tx_buf[m->tx_len], data, len);
    m->tx_len += len;
    return true;
}

static void write_f32_le_test(uint8_t *p, float v) {
    union {
        uint32_t u;
        float f;
    } c;
    c.f = v;
    p[0] = (uint8_t)(c.u & 0xFFU);
    p[1] = (uint8_t)((c.u >> 8) & 0xFFU);
    p[2] = (uint8_t)((c.u >> 16) & 0xFFU);
    p[3] = (uint8_t)((c.u >> 24) & 0xFFU);
}

static float read_f32_le_test(const uint8_t *p) {
    union {
        uint32_t u;
        float f;
    } c;
    c.u = ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    return c.f;
}

static void test_crc16_and_sysex_7bit(void) {
    const uint8_t vec[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    uint16_t crc = fw_crc16_ccitt_false(vec, 9U);
    uint8_t payload[10] = {0x00U, 0x80U, 0xFFU, 0x7FU, 0x81U, 0x55U, 0xAAU, 0x12U, 0x34U, 0xF7U};
    uint8_t frame[128];
    uint32_t flen = 0U;
    FwSysExMessage msg;
    uint32_t i;

    assert(crc == 0x29B1U);

    assert(fw_sysex_encode_frame(FW_MSG_PARAM_SET_LIVE, 7U, payload, 10U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    assert(frame[0] == FW_SYSEX_START);
    assert(frame[1] == FW_SYSEX_MFG_ID);
    assert(frame[2] == FW_SYSEX_TAG_0);
    assert(frame[3] == FW_SYSEX_TAG_1);
    assert(frame[flen - 1U] == FW_SYSEX_END);
    for (i = 1U; i + 1U < flen; ++i) {
        assert((frame[i] & 0x80U) == 0U);
    }

    assert(fw_sysex_decode_frame(frame, flen, &msg) == FW_SYSEX_OK);
    assert(msg.msg_type == FW_MSG_PARAM_SET_LIVE);
    assert(msg.seq == 7U);
    assert(msg.payload_len == 10U);
    assert(memcmp(msg.payload, payload, 10U) == 0);

    /* Corrompe 1 bit e verifica rejeicao por CRC */
    frame[6] ^= 0x01U;
    assert(fw_sysex_decode_frame(frame, flen, &msg) == FW_SYSEX_ERR_CRC);
}

static void test_transport_dispatch_scenes_and_tuner(void) {
    MockTransportBuf mock;
    FwTransportOps ops;
    uint8_t frame[256];
    uint32_t flen = 0U;
    FwSysExMessage reply;
    uint8_t param_pl[6];
    uint8_t sync_pl[2 + 2 * 4 + 4];
    float block[64];
    uint32_t b, i;

    memset(&mock, 0, sizeof(mock));
    ops.name = "Sinco-Midi-Mock";
    ops.ctx = &mock;
    ops.rx_pop_byte = mock_rx_pop_byte;
    ops.tx_write = mock_tx_write;

    fw_audio_init();
    fw_transport_init();
    fw_transport_register(&ops);
    fw_control_init();

    /* 1. PING -> PONG */
    assert(fw_sysex_encode_frame(FW_MSG_PING, 1U, (const uint8_t *)0, 0U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    mock_rx_push(&mock, frame, flen);
    fw_control_poll();
    assert(mock.tx_len > 0U);
    assert(fw_sysex_decode_frame(mock.tx_buf, mock.tx_len, &reply) == FW_SYSEX_OK);
    assert(reply.msg_type == FW_MSG_PONG);
    assert(reply.seq == 1U);
    mock.tx_len = 0U;

    /* 2. Cenas 0..3 preservando topologia */
    assert(fw_control_select_scene(1U));
    param_pl[0] = 6U; /* Merge slot */
    param_pl[1] = 0U; /* mix_b */
    write_f32_le_test(&param_pl[2], 0.85f);
    assert(fw_sysex_encode_frame(FW_MSG_PARAM_SET_LIVE, 2U, param_pl, 6U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    mock_rx_push(&mock, frame, flen);
    fw_control_poll();
    assert(fw_sysex_decode_frame(mock.tx_buf, mock.tx_len, &reply) == FW_SYSEX_OK);
    assert(reply.msg_type == FW_MSG_ACK);
    assert(fabsf(fw_audio_get_chain()->slots[6].params.merge.mix_b - 0.85f) < 1e-4f);
    mock.tx_len = 0U;

    /* Troca para cena 2 com mix_b = 0.20, depois volta para cena 1 */
    assert(fw_control_select_scene(2U));
    assert(fw_control_set_param(6U, 0U, 0.20f));
    assert(fabsf(fw_audio_get_chain()->slots[6].params.merge.mix_b - 0.20f) < 1e-4f);
    assert(fw_control_select_scene(1U));
    assert(fabsf(fw_audio_get_chain()->slots[6].params.merge.mix_b - 0.85f) < 1e-4f);

    /* 3. SLOT_REORDER e PRESET_DUMP_REQ */
    assert(fw_sysex_encode_frame(FW_MSG_SLOT_REORDER, 3U, (const uint8_t []){0U, 1U}, 2U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    mock_rx_push(&mock, frame, flen);
    fw_control_poll();
    assert(fw_audio_get_chain()->slots[0].type == DSP_SLOT_COMPRESSOR);
    assert(fw_audio_get_chain()->slots[1].type == DSP_SLOT_NOISE_GATE);
    mock.tx_len = 0U;

    assert(fw_sysex_encode_frame(FW_MSG_PRESET_DUMP_REQ, 4U, (const uint8_t *)0, 0U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    mock_rx_push(&mock, frame, flen);
    fw_control_poll();
    assert(fw_sysex_decode_frame(mock.tx_buf, mock.tx_len, &reply) == FW_SYSEX_OK);
    assert(reply.msg_type == FW_MSG_PRESET_DUMP_DATA);
    assert(reply.payload[0] == 1U); /* active_scene */
    assert(reply.payload[1] == 16U); /* slot_count */
    mock.tx_len = 0U;

    /* 4. CHAIN_SYNC (2 slots: GainEQ + Tuner) */
    sync_pl[0] = 0U; /* scene 0 */
    sync_pl[1] = 2U; /* 2 slots */
    sync_pl[2] = (uint8_t)DSP_SLOT_GAIN_EQ;
    sync_pl[3] = 0U;
    sync_pl[4] = 0U;
    sync_pl[5] = 1U;
    write_f32_le_test(&sync_pl[6], 1.25f);
    sync_pl[10] = (uint8_t)DSP_SLOT_TUNER;
    sync_pl[11] = 0U;
    sync_pl[12] = 0U;
    sync_pl[13] = 0U;
    assert(fw_sysex_encode_frame(FW_MSG_CHAIN_SYNC, 5U, sync_pl, 14U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    mock_rx_push(&mock, frame, flen);
    fw_control_poll();
    assert(fw_sysex_decode_frame(mock.tx_buf, mock.tx_len, &reply) == FW_SYSEX_OK);
    assert(reply.msg_type == FW_MSG_ACK);
    assert(fw_audio_get_chain()->slots[0].type == DSP_SLOT_GAIN_EQ);
    assert(fabsf(fw_audio_get_chain()->slots[0].params.gain_eq.gain_lin - 1.25f) < 1e-4f);
    assert(fw_audio_get_chain()->slots[1].type == DSP_SLOT_TUNER);
    mock.tx_len = 0U;

    /* 5. Pedal de expressao pos-cadeia + Telemetria do Tuner */
    fw_control_set_expr_pedal(0.0f);
    for (b = 0U; b < 30U; ++b) {
        for (i = 0U; i < 64U; ++i) {
            uint32_t n = b * 64U + i;
            block[i] = 0.5f * sinf(2.0f * 3.14159265f * 55.0f * (float)n / 48000.0f);
        }
        fw_audio_process_block(block, 64U);
    }
    assert(fw_audio_get_stats()->last_peak < 0.02f);

    fw_control_set_expr_pedal(1.0f);
    for (b = 0U; b < 30U; ++b) {
        for (i = 0U; i < 64U; ++i) {
            uint32_t n = (30U + b) * 64U + i;
            block[i] = 0.5f * sinf(2.0f * 3.14159265f * 55.0f * (float)n / 48000.0f);
        }
        fw_audio_process_block(block, 64U);
    }
    assert(fw_audio_get_stats()->last_peak > 0.4f);

    assert(fw_control_send_tuner_telemetry(9U));
    assert(fw_sysex_decode_frame(mock.tx_buf, mock.tx_len, &reply) == FW_SYSEX_OK);
    assert(reply.msg_type == FW_MSG_TUNER_TELEMETRY);
    assert(reply.payload_len == 17U);
    assert(read_f32_le_test(&reply.payload[0]) > 40.0f);
    assert(reply.payload[16] == 1U); /* active */

    /* 6. Frame com CRC invalido gera NACK */
    mock.tx_len = 0U;
    assert(fw_sysex_encode_frame(FW_MSG_PING, 10U, (const uint8_t *)0, 0U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    frame[5] ^= 0x04U;
    mock_rx_push(&mock, frame, flen);
    fw_control_poll();
    assert(fw_sysex_decode_frame(mock.tx_buf, mock.tx_len, &reply) == FW_SYSEX_OK);
    assert(reply.msg_type == FW_MSG_NACK);
    assert(fw_transport_get_stats()->rx_crc_errors == 1U);
}

int main(void) {
    test_crc16_and_sysex_7bit();
    test_transport_dispatch_scenes_and_tuner();
    printf("All fw-mk300 protocol/scenes/telemetry tests passed.\n");
    return 0;
}
