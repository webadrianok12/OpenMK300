#ifndef FW_USB_MIDI_H
#define FW_USB_MIDI_H

#include <stdbool.h>
#include <stdint.h>

#include "fw_transport.h"

/*
 * Camada USB-MIDI 1.0 ("Sinco-Midi") para AC792N / WL83.
 *
 * Evidencias CONFIRMED (docs/FW_DRIVER_DISCOVERY.md 3.1):
 * - VID = 0x4C4A, PID = 0x4155
 * - Product String = "Sinco-Midi"
 * - Interface Class = 0x01 (Audio), SubClass = 0x03 (MIDIStreaming), 2 endpoints
 *
 * Lacunas OPEN (docs/FW_DRIVER_DISCOVERY.md 3.2):
 * - Numeros exatos dos endpoints Bulk IN/OUT e registradores MMIO/FIFO USB.
 *   Nenhum numero de endpoint ou registrador nao comprovado e definido aqui;
 *   o acesso fisico entra via FwUsbMidiHwOps.
 */
#define FW_USB_MIDI_VID            0x4C4AU
#define FW_USB_MIDI_PID            0x4155U
#define FW_USB_MIDI_PRODUCT_STRING "Sinco-Midi"
#define FW_USB_MIDI_IF_CLASS       0x01U /* Audio */
#define FW_USB_MIDI_IF_SUBCLASS    0x03U /* MIDIStreaming */
#define FW_USB_MIDI_NUM_ENDPOINTS  2U
#define FW_USB_MIDI_EP0_MPS        64U
#define FW_USB_MIDI_PACKET_SIZE    4U

/* USB-MIDI 1.0 Code Index Numbers (CIN) */
#define FW_USB_MIDI_CIN_SYSEX_CONT   0x04U /* SysEx starts or continues (3 bytes) */
#define FW_USB_MIDI_CIN_SYSEX_END_1  0x05U /* SysEx ends with 1 byte (or 1-byte common) */
#define FW_USB_MIDI_CIN_SYSEX_END_2  0x06U /* SysEx ends with 2 bytes */
#define FW_USB_MIDI_CIN_SYSEX_END_3  0x07U /* SysEx ends with 3 bytes */

typedef struct {
    uint16_t    vid;
    uint16_t    pid;
    uint8_t     interface_class;
    uint8_t     interface_subclass;
    uint8_t     num_endpoints;
    uint8_t     ep0_mps;
    const char *product_string;
    bool        endpoints_confirmed; /* false: EPs Bulk IN/OUT seguem OPEN */
} FwUsbMidiDescriptorInfo;

typedef struct {
    const char *name;
    void       *ctx;
    bool      (*init)(void *ctx);
    bool      (*rx_read_packet)(void *ctx, uint8_t out_pkt[4]);
    bool      (*tx_write_packet)(void *ctx, const uint8_t pkt[4]);
    bool      (*is_connected)(void *ctx);
} FwUsbMidiHwOps;

typedef struct {
    uint32_t rx_packets;
    uint32_t tx_packets;
    uint32_t rx_bytes;
    uint32_t tx_bytes;
    uint32_t rx_dropped_packets;
    uint32_t tx_errors;
    bool     hw_registered;
    bool     hw_ready;
} FwUsbMidiStats;

void fw_usb_midi_init(void);
void fw_usb_midi_register_hw(const FwUsbMidiHwOps *ops);
void fw_usb_midi_as_transport_ops(FwTransportOps *out_ops);

const FwUsbMidiDescriptorInfo *fw_usb_midi_get_descriptor_info(void);
const uint8_t *fw_usb_midi_get_device_descriptor(uint32_t *out_len);
const uint8_t *fw_usb_midi_get_ms_interface_header(uint32_t *out_len);
const FwUsbMidiStats *fw_usb_midi_get_stats(void);

/*
 * Empacota um frame MIDI/SysEx em pacotes USB-MIDI 1.0 de 4 bytes
 * (CIN 0x04 continuo, 0x05/0x06/0x07 para 1/2/3 bytes finais).
 * Retorna o numero de pacotes escritos em out_packets.
 */
uint32_t fw_usb_midi_pack_sysex(
    uint8_t cable_num,
    const uint8_t *data,
    uint32_t data_len,
    uint8_t *out_packets,
    uint32_t out_packet_cap);

/*
 * Desempacota 1 pacote USB-MIDI 1.0 de 4 bytes (CIN 0x04..0x07).
 * Retorna quantidade de bytes MIDI validos (0..3) copiados em out_bytes.
 */
uint32_t fw_usb_midi_unpack_packet(
    const uint8_t pkt[4],
    uint8_t *out_cable,
    uint8_t out_bytes[3]);

/* Drena pacotes RX do hardware registrado para o buffer interno de bytes. */
uint32_t fw_usb_midi_poll_rx(uint32_t max_packets);

#endif /* FW_USB_MIDI_H */
