#ifndef FW_TRANSPORT_H
#define FW_TRANSPORT_H

#include "fw_sysex.h"

typedef struct {
    const char *name;
    void       *ctx;
    bool      (*rx_pop_byte)(void *ctx, uint8_t *out_byte);
    bool      (*tx_write)(void *ctx, const uint8_t *data, uint32_t len);
} FwTransportOps;

typedef struct {
    uint32_t rx_frames_ok;
    uint32_t rx_crc_errors;
    uint32_t rx_framing_errors;
    uint32_t tx_frames;
} FwTransportStats;

typedef void (*FwTransportFrameCallback)(const FwSysExMessage *msg);

void fw_transport_init(void);
void fw_transport_register(const FwTransportOps *ops);
void fw_transport_poll(FwTransportFrameCallback cb);
bool fw_transport_send_frame(uint8_t msg_type, uint8_t seq, const uint8_t *payload, uint16_t payload_len);
const FwTransportStats *fw_transport_get_stats(void);

#endif /* FW_TRANSPORT_H */
