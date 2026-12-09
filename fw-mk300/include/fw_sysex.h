#ifndef FW_SYSEX_H
#define FW_SYSEX_H

#include <stdbool.h>
#include <stdint.h>

#define FW_SYSEX_START          0xF0U
#define FW_SYSEX_END            0xF7U
#define FW_SYSEX_MFG_ID         0x7DU
#define FW_SYSEX_TAG_0          0x4DU /* 'M' */
#define FW_SYSEX_TAG_1          0x4BU /* 'K' */
#define FW_SYSEX_HEADER_LEN     4U

#define FW_SYSEX_MAX_RAW_BYTES   1024U
#define FW_SYSEX_MAX_FRAME_BYTES 1200U

typedef enum {
    FW_MSG_PING             = 0x01,
    FW_MSG_PONG             = 0x02,
    FW_MSG_PARAM_SET_LIVE   = 0x10,
    FW_MSG_SLOT_BYPASS      = 0x11,
    FW_MSG_SLOT_REORDER     = 0x12,
    FW_MSG_SLOT_SET_TYPE    = 0x13,
    FW_MSG_SCENE_SELECT     = 0x20,
    FW_MSG_CHAIN_SYNC       = 0x21,
    FW_MSG_PRESET_DUMP_REQ  = 0x22,
    FW_MSG_PRESET_DUMP_DATA = 0x23,
    FW_MSG_NAM_UPLOAD_META  = 0x30,
    FW_MSG_IR_UPLOAD_META   = 0x31,
    FW_MSG_NAM_UPLOAD_CHUNK = 0x32,
    FW_MSG_IR_UPLOAD_CHUNK  = 0x33,
    FW_MSG_TUNER_TELEMETRY  = 0x40,
    FW_MSG_ACK              = 0x7E,
    FW_MSG_NACK             = 0x7F
} FwMsgType;

typedef enum {
    FW_SYSEX_OK = 0,
    FW_SYSEX_ERR_SHORT,
    FW_SYSEX_ERR_HEADER,
    FW_SYSEX_ERR_END,
    FW_SYSEX_ERR_7BIT,
    FW_SYSEX_ERR_CRC,
    FW_SYSEX_ERR_OVERFLOW
} FwSysExStatus;

typedef struct {
    uint8_t  msg_type;
    uint8_t  seq;
    uint16_t payload_len;
    uint8_t  payload[FW_SYSEX_MAX_RAW_BYTES];
} FwSysExMessage;

typedef struct {
    uint8_t  buf[FW_SYSEX_MAX_FRAME_BYTES];
    uint16_t len;
    bool     in_frame;
    bool     overflow;
} FwSysExStreamParser;

uint16_t fw_crc16_ccitt_false(const uint8_t *data, uint32_t len);
/* Versao incremental: crc inicial 0xFFFF; encadeie o retorno como novo `crc`. */
uint16_t fw_crc16_ccitt_false_update(uint16_t crc, const uint8_t *data, uint32_t len);

uint32_t fw_sysex_pack7(const uint8_t *in8, uint32_t in_len, uint8_t *out7, uint32_t out_cap);
FwSysExStatus fw_sysex_unpack7(const uint8_t *in7, uint32_t in_len, uint8_t *out8, uint32_t out_cap, uint32_t *out_len);

FwSysExStatus fw_sysex_encode_frame(
    uint8_t msg_type,
    uint8_t seq,
    const uint8_t *payload,
    uint16_t payload_len,
    uint8_t *out_frame,
    uint32_t out_cap,
    uint32_t *out_frame_len);

FwSysExStatus fw_sysex_decode_frame(
    const uint8_t *frame,
    uint32_t frame_len,
    FwSysExMessage *out_msg);

void fw_sysex_parser_init(FwSysExStreamParser *p);
bool fw_sysex_parser_push_byte(
    FwSysExStreamParser *p,
    uint8_t byte,
    FwSysExMessage *out_msg,
    FwSysExStatus *out_status);

#endif /* FW_SYSEX_H */
