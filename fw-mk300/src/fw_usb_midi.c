#include "fw_usb_midi.h"

#define FW_USB_MIDI_RX_RING_SIZE 2048U
#define FW_USB_MIDI_RX_RING_MASK (FW_USB_MIDI_RX_RING_SIZE - 1U)

/* Evidencia literal de usb_hid_ota.bin (0x18007b4c): USB 1.1, EP0=64, VID=0x4C4A, PID=0x4155 */
static const uint8_t g_usb_device_descriptor[18] = {
    0x12U, 0x01U, 0x10U, 0x01U, 0x00U, 0x00U, 0x00U, 0x40U,
    0x4AU, 0x4CU, 0x55U, 0x41U, 0x00U, 0x01U, 0x01U, 0x02U,
    0x00U, 0x01U
};

/* Evidencia literal de app.bin (0x180f8234) e usb_hid_ota.bin (0x18007aea): MIDIStreaming 01/03, 2 EPs */
static const uint8_t g_usb_ms_interface_header[16] = {
    0x09U, 0x04U, 0x00U, 0x00U, 0x02U, 0x01U, 0x03U, 0x00U,
    0x00U, 0x07U, 0x24U, 0x01U, 0x00U, 0x01U, 0x41U, 0x00U
};

static const FwUsbMidiDescriptorInfo g_desc_info = {
    FW_USB_MIDI_VID,
    FW_USB_MIDI_PID,
    FW_USB_MIDI_IF_CLASS,
    FW_USB_MIDI_IF_SUBCLASS,
    FW_USB_MIDI_NUM_ENDPOINTS,
    FW_USB_MIDI_EP0_MPS,
    FW_USB_MIDI_PRODUCT_STRING,
    false
};

static FwUsbMidiHwOps g_hw_ops;
static FwUsbMidiStats g_stats;
static uint8_t g_rx_ring[FW_USB_MIDI_RX_RING_SIZE];
static uint32_t g_rx_head;
static uint32_t g_rx_tail;

static uint32_t rx_ring_used(void) {
    return (g_rx_head - g_rx_tail) & FW_USB_MIDI_RX_RING_MASK;
}

static uint32_t rx_ring_free(void) {
    return (FW_USB_MIDI_RX_RING_SIZE - 1U) - rx_ring_used();
}

static void rx_ring_push(uint8_t byte) {
    g_rx_ring[g_rx_head & FW_USB_MIDI_RX_RING_MASK] = byte;
    g_rx_head = (g_rx_head + 1U) & FW_USB_MIDI_RX_RING_MASK;
}

void fw_usb_midi_init(void) {
    g_hw_ops.name = "none";
    g_hw_ops.ctx = (void *)0;
    g_hw_ops.init = (bool (*)(void *))0;
    g_hw_ops.rx_read_packet = (bool (*)(void *, uint8_t *))0;
    g_hw_ops.tx_write_packet = (bool (*)(void *, const uint8_t *))0;
    g_hw_ops.is_connected = (bool (*)(void *))0;

    g_stats.rx_packets = 0U;
    g_stats.tx_packets = 0U;
    g_stats.rx_bytes = 0U;
    g_stats.tx_bytes = 0U;
    g_stats.rx_dropped_packets = 0U;
    g_stats.tx_errors = 0U;
    g_stats.hw_registered = false;
    g_stats.hw_ready = false;

    g_rx_head = 0U;
    g_rx_tail = 0U;
}

void fw_usb_midi_register_hw(const FwUsbMidiHwOps *ops) {
    fw_usb_midi_init();
    if (ops == (const FwUsbMidiHwOps *)0) {
        return;
    }
    g_hw_ops.name = ops->name;
    g_hw_ops.ctx = ops->ctx;
    g_hw_ops.init = ops->init;
    g_hw_ops.rx_read_packet = ops->rx_read_packet;
    g_hw_ops.tx_write_packet = ops->tx_write_packet;
    g_hw_ops.is_connected = ops->is_connected;
    g_stats.hw_registered = true;
    if (g_hw_ops.init != (bool (*)(void *))0) {
        g_stats.hw_ready = g_hw_ops.init(g_hw_ops.ctx);
    } else {
        g_stats.hw_ready = (g_hw_ops.rx_read_packet != (bool (*)(void *, uint8_t *))0 ||
                            g_hw_ops.tx_write_packet != (bool (*)(void *, const uint8_t *))0);
    }
}

uint32_t fw_usb_midi_pack_sysex(
    uint8_t cable_num,
    const uint8_t *data,
    uint32_t data_len,
    uint8_t *out_packets,
    uint32_t out_packet_cap)
{
    uint32_t needed;
    uint32_t pos = 0U;
    uint32_t pkt_idx = 0U;
    uint8_t cable = (uint8_t)(cable_num & 0x0FU);

    if (data == (const uint8_t *)0 || data_len == 0U || out_packets == (uint8_t *)0) {
        return 0U;
    }

    needed = (data_len + 2U) / 3U;
    if (needed > out_packet_cap) {
        return 0U;
    }

    while (pos < data_len) {
        uint32_t rem = data_len - pos;
        uint8_t *pkt = &out_packets[pkt_idx * FW_USB_MIDI_PACKET_SIZE];

        if (rem > 3U) {
            pkt[0] = (uint8_t)((cable << 4) | FW_USB_MIDI_CIN_SYSEX_CONT);
            pkt[1] = data[pos];
            pkt[2] = data[pos + 1U];
            pkt[3] = data[pos + 2U];
            pos += 3U;
        } else if (rem == 3U) {
            pkt[0] = (uint8_t)((cable << 4) | FW_USB_MIDI_CIN_SYSEX_END_3);
            pkt[1] = data[pos];
            pkt[2] = data[pos + 1U];
            pkt[3] = data[pos + 2U];
            pos += 3U;
        } else if (rem == 2U) {
            pkt[0] = (uint8_t)((cable << 4) | FW_USB_MIDI_CIN_SYSEX_END_2);
            pkt[1] = data[pos];
            pkt[2] = data[pos + 1U];
            pkt[3] = 0x00U;
            pos += 2U;
        } else {
            pkt[0] = (uint8_t)((cable << 4) | FW_USB_MIDI_CIN_SYSEX_END_1);
            pkt[1] = data[pos];
            pkt[2] = 0x00U;
            pkt[3] = 0x00U;
            pos += 1U;
        }
        pkt_idx++;
    }

    return pkt_idx;
}

uint32_t fw_usb_midi_unpack_packet(
    const uint8_t pkt[4],
    uint8_t *out_cable,
    uint8_t out_bytes[3])
{
    uint8_t cin;

    if (pkt == (const uint8_t *)0 || out_bytes == (uint8_t *)0) {
        return 0U;
    }

    if (out_cable != (uint8_t *)0) {
        *out_cable = (uint8_t)((pkt[0] >> 4) & 0x0FU);
    }

    cin = (uint8_t)(pkt[0] & 0x0FU);
    switch (cin) {
        case FW_USB_MIDI_CIN_SYSEX_CONT:
            out_bytes[0] = pkt[1];
            out_bytes[1] = pkt[2];
            out_bytes[2] = pkt[3];
            return 3U;
        case FW_USB_MIDI_CIN_SYSEX_END_1:
            out_bytes[0] = pkt[1];
            return 1U;
        case FW_USB_MIDI_CIN_SYSEX_END_2:
            out_bytes[0] = pkt[1];
            out_bytes[1] = pkt[2];
            return 2U;
        case FW_USB_MIDI_CIN_SYSEX_END_3:
            out_bytes[0] = pkt[1];
            out_bytes[1] = pkt[2];
            out_bytes[2] = pkt[3];
            return 3U;
        default:
            return 0U;
    }
}

uint32_t fw_usb_midi_poll_rx(uint32_t max_packets) {
    uint32_t count = 0U;
    uint8_t pkt[4];
    uint8_t bytes[3];

    if (!g_stats.hw_ready || g_hw_ops.rx_read_packet == (bool (*)(void *, uint8_t *))0) {
        return 0U;
    }
    if (g_hw_ops.is_connected != (bool (*)(void *))0 && !g_hw_ops.is_connected(g_hw_ops.ctx)) {
        return 0U;
    }

    while (count < max_packets && rx_ring_free() >= 3U) {
        uint32_t nbytes;
        uint32_t i;
        if (!g_hw_ops.rx_read_packet(g_hw_ops.ctx, pkt)) {
            break;
        }
        g_stats.rx_packets++;
        nbytes = fw_usb_midi_unpack_packet(pkt, (uint8_t *)0, bytes);
        if (nbytes == 0U) {
            g_stats.rx_dropped_packets++;
            count++;
            continue;
        }
        for (i = 0U; i < nbytes; ++i) {
            rx_ring_push(bytes[i]);
        }
        g_stats.rx_bytes += nbytes;
        count++;
    }

    return count;
}

static bool usb_midi_rx_pop_byte(void *ctx, uint8_t *out_byte) {
    (void)ctx;
    if (out_byte == (uint8_t *)0) {
        return false;
    }
    if (rx_ring_used() == 0U) {
        (void)fw_usb_midi_poll_rx(16U);
    }
    if (rx_ring_used() == 0U) {
        return false;
    }
    *out_byte = g_rx_ring[g_rx_tail & FW_USB_MIDI_RX_RING_MASK];
    g_rx_tail = (g_rx_tail + 1U) & FW_USB_MIDI_RX_RING_MASK;
    return true;
}

static bool usb_midi_tx_write(void *ctx, const uint8_t *data, uint32_t len) {
    uint32_t pos = 0U;
    (void)ctx;

    if (data == (const uint8_t *)0 || len == 0U) {
        return false;
    }
    if (!g_stats.hw_ready || g_hw_ops.tx_write_packet == (bool (*)(void *, const uint8_t *))0) {
        return false;
    }
    if (g_hw_ops.is_connected != (bool (*)(void *))0 && !g_hw_ops.is_connected(g_hw_ops.ctx)) {
        return false;
    }

    while (pos < len) {
        uint8_t pkt[4];
        uint32_t rem = len - pos;
        uint32_t step = (rem > 3U) ? 3U : rem;

        if (fw_usb_midi_pack_sysex(0U, &data[pos], step, pkt, 1U) != 1U) {
            g_stats.tx_errors++;
            return false;
        }
        /* Se ainda restam mais bytes apos este bloco de 3, usa CIN 0x04 continuo */
        if (rem > 3U) {
            pkt[0] = (uint8_t)FW_USB_MIDI_CIN_SYSEX_CONT;
        }
        if (!g_hw_ops.tx_write_packet(g_hw_ops.ctx, pkt)) {
            g_stats.tx_errors++;
            return false;
        }
        g_stats.tx_packets++;
        g_stats.tx_bytes += step;
        pos += step;
    }

    return true;
}

void fw_usb_midi_as_transport_ops(FwTransportOps *out_ops) {
    if (out_ops == (FwTransportOps *)0) {
        return;
    }
    out_ops->name = FW_USB_MIDI_PRODUCT_STRING;
    out_ops->ctx = (void *)0;
    out_ops->rx_pop_byte = usb_midi_rx_pop_byte;
    out_ops->tx_write = usb_midi_tx_write;
}

const FwUsbMidiDescriptorInfo *fw_usb_midi_get_descriptor_info(void) {
    return &g_desc_info;
}

const uint8_t *fw_usb_midi_get_device_descriptor(uint32_t *out_len) {
    if (out_len != (uint32_t *)0) {
        *out_len = (uint32_t)sizeof(g_usb_device_descriptor);
    }
    return g_usb_device_descriptor;
}

const uint8_t *fw_usb_midi_get_ms_interface_header(uint32_t *out_len) {
    if (out_len != (uint32_t *)0) {
        *out_len = (uint32_t)sizeof(g_usb_ms_interface_header);
    }
    return g_usb_ms_interface_header;
}

const FwUsbMidiStats *fw_usb_midi_get_stats(void) {
    return &g_stats;
}
