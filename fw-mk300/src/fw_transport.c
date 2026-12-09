#include "fw_transport.h"

static FwTransportOps g_transport_ops;
static FwSysExStreamParser g_rx_parser;
static FwTransportStats g_transport_stats;

void fw_transport_init(void) {
    g_transport_ops.name = "none";
    g_transport_ops.ctx = (void *)0;
    g_transport_ops.rx_pop_byte = (bool (*)(void *, uint8_t *))0;
    g_transport_ops.tx_write = (bool (*)(void *, const uint8_t *, uint32_t))0;

    fw_sysex_parser_init(&g_rx_parser);

    g_transport_stats.rx_frames_ok = 0U;
    g_transport_stats.rx_crc_errors = 0U;
    g_transport_stats.rx_framing_errors = 0U;
    g_transport_stats.tx_frames = 0U;
}

void fw_transport_register(const FwTransportOps *ops) {
    if (ops == (const FwTransportOps *)0) {
        fw_transport_init();
        return;
    }
    g_transport_ops = *ops;
    fw_sysex_parser_init(&g_rx_parser);
}

void fw_transport_poll(FwTransportFrameCallback cb) {
    static FwSysExMessage s_rx_msg;
    uint8_t byte = 0U;
    uint32_t budget = 256U;

    if (g_transport_ops.rx_pop_byte == (bool (*)(void *, uint8_t *))0) {
        return;
    }

    while (budget > 0U && g_transport_ops.rx_pop_byte(g_transport_ops.ctx, &byte)) {
        FwSysExStatus st = FW_SYSEX_OK;
        budget--;
        if (fw_sysex_parser_push_byte(&g_rx_parser, byte, &s_rx_msg, &st)) {
            if (st == FW_SYSEX_OK) {
                g_transport_stats.rx_frames_ok++;
                if (cb != (FwTransportFrameCallback)0) {
                    cb(&s_rx_msg);
                }
            } else if (st == FW_SYSEX_ERR_CRC) {
                g_transport_stats.rx_crc_errors++;
                (void)fw_transport_send_frame(FW_MSG_NACK, 0U, (const uint8_t []){0x00U, (uint8_t)st}, 2U);
            } else {
                g_transport_stats.rx_framing_errors++;
                (void)fw_transport_send_frame(FW_MSG_NACK, 0U, (const uint8_t []){0x00U, (uint8_t)st}, 2U);
            }
        }
    }
}

bool fw_transport_send_frame(uint8_t msg_type, uint8_t seq, const uint8_t *payload, uint16_t payload_len) {
    static uint8_t s_tx_frame[FW_SYSEX_MAX_FRAME_BYTES];
    uint32_t frame_len = 0U;
    FwSysExStatus st;

    if (g_transport_ops.tx_write == (bool (*)(void *, const uint8_t *, uint32_t))0) {
        return false;
    }

    st = fw_sysex_encode_frame(
        msg_type,
        seq,
        payload,
        payload_len,
        s_tx_frame,
        (uint32_t)sizeof(s_tx_frame),
        &frame_len);
    if (st != FW_SYSEX_OK) {
        return false;
    }

    if (g_transport_ops.tx_write(g_transport_ops.ctx, s_tx_frame, frame_len)) {
        g_transport_stats.tx_frames++;
        return true;
    }
    return false;
}

const FwTransportStats *fw_transport_get_stats(void) {
    return &g_transport_stats;
}
