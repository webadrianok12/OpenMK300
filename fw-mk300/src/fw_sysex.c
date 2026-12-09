#include "fw_sysex.h"

uint16_t fw_crc16_ccitt_false(const uint8_t *data, uint32_t len) {
    return fw_crc16_ccitt_false_update(0xFFFFU, data, len);
}

uint16_t fw_crc16_ccitt_false_update(uint16_t crc, const uint8_t *data, uint32_t len) {
    uint32_t i;
    for (i = 0U; i < len; ++i) {
        uint8_t bit;
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x8000U) != 0U) {
                crc = (uint16_t)((crc << 1) ^ 0x1021U);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

uint32_t fw_sysex_pack7(const uint8_t *in8, uint32_t in_len, uint8_t *out7, uint32_t out_cap) {
    uint32_t in_idx = 0U;
    uint32_t out_idx = 0U;

    while (in_idx < in_len) {
        uint32_t rem = in_len - in_idx;
        uint32_t group_len = (rem < 7U) ? rem : 7U;
        uint32_t msb_pos = out_idx;
        uint8_t msb_byte = 0U;
        uint32_t i;

        if (out_idx + 1U + group_len > out_cap) {
            return 0U;
        }
        out_idx++;
        for (i = 0U; i < group_len; ++i) {
            uint8_t b = in8[in_idx++];
            if ((b & 0x80U) != 0U) {
                msb_byte |= (uint8_t)(1U << i);
            }
            out7[out_idx++] = (uint8_t)(b & 0x7FU);
        }
        out7[msb_pos] = msb_byte;
    }

    return out_idx;
}

FwSysExStatus fw_sysex_unpack7(
    const uint8_t *in7,
    uint32_t in_len,
    uint8_t *out8,
    uint32_t out_cap,
    uint32_t *out_len)
{
    uint32_t idx = 0U;
    uint32_t w = 0U;

    for (idx = 0U; idx < in_len; ++idx) {
        if ((in7[idx] & 0x80U) != 0U) {
            return FW_SYSEX_ERR_7BIT;
        }
    }

    idx = 0U;
    while (idx < in_len) {
        uint8_t msb_byte = in7[idx++];
        uint32_t remaining = in_len - idx;
        uint32_t group_len;
        uint32_t i;

        if (remaining == 0U) {
            return FW_SYSEX_ERR_SHORT;
        }
        group_len = (remaining < 7U) ? remaining : 7U;
        if (w + group_len > out_cap) {
            return FW_SYSEX_ERR_OVERFLOW;
        }
        for (i = 0U; i < group_len; ++i) {
            uint8_t low7 = in7[idx++];
            uint8_t msb = ((msb_byte & (1U << i)) != 0U) ? 0x80U : 0x00U;
            out8[w++] = (uint8_t)(low7 | msb);
        }
    }

    *out_len = w;
    return FW_SYSEX_OK;
}

FwSysExStatus fw_sysex_encode_frame(
    uint8_t msg_type,
    uint8_t seq,
    const uint8_t *payload,
    uint16_t payload_len,
    uint8_t *out_frame,
    uint32_t out_cap,
    uint32_t *out_frame_len)
{
    static uint8_t s_raw_tx[FW_SYSEX_MAX_RAW_BYTES + 4U];
    uint32_t raw_len;
    uint16_t crc;
    uint32_t packed_len;
    uint32_t i;

    if (payload_len > FW_SYSEX_MAX_RAW_BYTES) {
        return FW_SYSEX_ERR_OVERFLOW;
    }

    s_raw_tx[0] = msg_type;
    s_raw_tx[1] = seq;
    for (i = 0U; i < payload_len; ++i) {
        s_raw_tx[2U + i] = payload[i];
    }

    raw_len = 2U + (uint32_t)payload_len;
    crc = fw_crc16_ccitt_false(s_raw_tx, raw_len);
    s_raw_tx[raw_len]     = (uint8_t)((crc >> 8) & 0xFFU);
    s_raw_tx[raw_len + 1U] = (uint8_t)(crc & 0xFFU);
    raw_len += 2U;

    if (out_cap < FW_SYSEX_HEADER_LEN + 2U) {
        return FW_SYSEX_ERR_OVERFLOW;
    }

    out_frame[0] = FW_SYSEX_START;
    out_frame[1] = FW_SYSEX_MFG_ID;
    out_frame[2] = FW_SYSEX_TAG_0;
    out_frame[3] = FW_SYSEX_TAG_1;

    packed_len = fw_sysex_pack7(
        s_raw_tx,
        raw_len,
        &out_frame[FW_SYSEX_HEADER_LEN],
        out_cap - FW_SYSEX_HEADER_LEN - 1U);
    if (packed_len == 0U) {
        return FW_SYSEX_ERR_OVERFLOW;
    }

    out_frame[FW_SYSEX_HEADER_LEN + packed_len] = FW_SYSEX_END;
    *out_frame_len = FW_SYSEX_HEADER_LEN + packed_len + 1U;
    return FW_SYSEX_OK;
}

FwSysExStatus fw_sysex_decode_frame(
    const uint8_t *frame,
    uint32_t frame_len,
    FwSysExMessage *out_msg)
{
    static uint8_t s_raw_rx[FW_SYSEX_MAX_RAW_BYTES + 4U];
    uint32_t raw_len = 0U;
    uint16_t expected_crc;
    uint16_t calc_crc;
    FwSysExStatus st;
    uint32_t i;

    if (frame_len < FW_SYSEX_HEADER_LEN + 3U) {
        return FW_SYSEX_ERR_SHORT;
    }
    if (frame[0] != FW_SYSEX_START ||
        frame[1] != FW_SYSEX_MFG_ID ||
        frame[2] != FW_SYSEX_TAG_0 ||
        frame[3] != FW_SYSEX_TAG_1) {
        return FW_SYSEX_ERR_HEADER;
    }
    if (frame[frame_len - 1U] != FW_SYSEX_END) {
        return FW_SYSEX_ERR_END;
    }

    st = fw_sysex_unpack7(
        &frame[FW_SYSEX_HEADER_LEN],
        frame_len - FW_SYSEX_HEADER_LEN - 1U,
        s_raw_rx,
        (uint32_t)sizeof(s_raw_rx),
        &raw_len);
    if (st != FW_SYSEX_OK) {
        return st;
    }
    if (raw_len < 4U) {
        return FW_SYSEX_ERR_SHORT;
    }

    expected_crc = (uint16_t)(((uint16_t)s_raw_rx[raw_len - 2U] << 8) | (uint16_t)s_raw_rx[raw_len - 1U]);
    calc_crc = fw_crc16_ccitt_false(s_raw_rx, raw_len - 2U);
    if (expected_crc != calc_crc) {
        return FW_SYSEX_ERR_CRC;
    }

    out_msg->msg_type = s_raw_rx[0];
    out_msg->seq = s_raw_rx[1];
    out_msg->payload_len = (uint16_t)(raw_len - 4U);
    for (i = 0U; i < out_msg->payload_len; ++i) {
        out_msg->payload[i] = s_raw_rx[2U + i];
    }
    return FW_SYSEX_OK;
}

void fw_sysex_parser_init(FwSysExStreamParser *p) {
    p->len = 0U;
    p->in_frame = false;
    p->overflow = false;
}

bool fw_sysex_parser_push_byte(
    FwSysExStreamParser *p,
    uint8_t byte,
    FwSysExMessage *out_msg,
    FwSysExStatus *out_status)
{
    if (byte == FW_SYSEX_START) {
        p->len = 1U;
        p->buf[0] = FW_SYSEX_START;
        p->in_frame = true;
        p->overflow = false;
        return false;
    }

    if (!p->in_frame) {
        return false;
    }

    if (p->len < FW_SYSEX_MAX_FRAME_BYTES) {
        p->buf[p->len++] = byte;
    } else {
        p->overflow = true;
    }

    if (byte == FW_SYSEX_END) {
        FwSysExStatus st;
        p->in_frame = false;
        if (p->overflow) {
            p->overflow = false;
            p->len = 0U;
            *out_status = FW_SYSEX_ERR_OVERFLOW;
            return true;
        }
        st = fw_sysex_decode_frame(p->buf, p->len, out_msg);
        p->len = 0U;
        *out_status = st;
        return true;
    }

    return false;
}
