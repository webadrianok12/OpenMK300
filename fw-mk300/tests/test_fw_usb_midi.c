#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fw_audio.h"
#include "fw_config.h"
#include "fw_control.h"
#include "fw_hal.h"
#include "fw_sfc.h"
#include "fw_store.h"
#include "fw_sysex.h"
#include "fw_transport.h"
#include "fw_upload.h"
#include "fw_usb_midi.h"

typedef struct {
    uint8_t rx_pkts[1024][4];
    uint32_t rx_head;
    uint32_t rx_tail;

    uint8_t tx_pkts[1024][4];
    uint32_t tx_count;
    bool connected;
} MockUsbMidiHw;

static bool mock_usb_init(void *ctx) {
    MockUsbMidiHw *m = (MockUsbMidiHw *)ctx;
    m->connected = true;
    return true;
}

static bool mock_usb_is_connected(void *ctx) {
    MockUsbMidiHw *m = (MockUsbMidiHw *)ctx;
    return m->connected;
}

static bool mock_usb_rx_read(void *ctx, uint8_t out_pkt[4]) {
    MockUsbMidiHw *m = (MockUsbMidiHw *)ctx;
    if (m->rx_tail >= m->rx_head) {
        return false;
    }
    memcpy(out_pkt, m->rx_pkts[m->rx_tail], 4U);
    m->rx_tail++;
    return true;
}

static bool mock_usb_tx_write(void *ctx, const uint8_t pkt[4]) {
    MockUsbMidiHw *m = (MockUsbMidiHw *)ctx;
    if (m->tx_count >= 1024U) {
        return false;
    }
    memcpy(m->tx_pkts[m->tx_count], pkt, 4U);
    m->tx_count++;
    return true;
}

static void mock_usb_push_frame(MockUsbMidiHw *m, const uint8_t *frame, uint32_t frame_len) {
    uint8_t pkts[512][4];
    uint32_t count = fw_usb_midi_pack_sysex(0U, frame, frame_len, &pkts[0][0], 512U);
    uint32_t i;
    assert(count > 0U);
    for (i = 0U; i < count; ++i) {
        assert(m->rx_head < 1024U);
        memcpy(m->rx_pkts[m->rx_head], pkts[i], 4U);
        m->rx_head++;
    }
}

static uint32_t mock_usb_unpack_tx_stream(
    const MockUsbMidiHw *m,
    uint32_t start_pkt,
    uint8_t *out_bytes,
    uint32_t out_cap)
{
    uint32_t i;
    uint32_t pos = 0U;
    for (i = start_pkt; i < m->tx_count; ++i) {
        uint8_t tmp[3];
        uint32_t n = fw_usb_midi_unpack_packet(m->tx_pkts[i], (uint8_t *)0, tmp);
        assert(pos + n <= out_cap);
        if (n > 0U) {
            memcpy(&out_bytes[pos], tmp, n);
            pos += n;
        }
    }
    return pos;
}

static void write_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static void write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static void write_f32_le(uint8_t *p, float v) {
    union {
        uint32_t u;
        float f;
    } c;
    c.f = v;
    write_u32_le(p, c.u);
}

static void test_usb_midi_descriptors_and_packet_cin(void) {
    const FwUsbMidiDescriptorInfo *info = fw_usb_midi_get_descriptor_info();
    uint32_t dev_len = 0U;
    uint32_t ms_len = 0U;
    const uint8_t *dev = fw_usb_midi_get_device_descriptor(&dev_len);
    const uint8_t *ms = fw_usb_midi_get_ms_interface_header(&ms_len);

    /* Descritores confirmados sem assumir endpoints nao comprovados */
    assert(info->vid == 0x4C4AU);
    assert(info->pid == 0x4155U);
    assert(info->interface_class == 0x01U);
    assert(info->interface_subclass == 0x03U);
    assert(info->num_endpoints == 2U);
    assert(info->ep0_mps == 64U);
    assert(strcmp(info->product_string, "Sinco-Midi") == 0);
    assert(info->endpoints_confirmed == false);

    assert(dev_len == 18U);
    assert(dev[8] == 0x4AU && dev[9] == 0x4CU);   /* VID 0x4C4A LE */
    assert(dev[10] == 0x55U && dev[11] == 0x41U); /* PID 0x4155 LE */
    assert(ms_len == 16U);
    assert(ms[5] == 0x01U && ms[6] == 0x03U);     /* Audio / MIDIStreaming */

    /* Teste de comprimentos mod 3 == 1 (CIN 0x05), mod 3 == 2 (CIN 0x06), mod 3 == 0 (CIN 0x07) */
    {
        const uint8_t in7[7] = {0xF0U, 0x7DU, 0x4DU, 0x4BU, 0x01U, 0x02U, 0xF7U};
        const uint8_t in8[8] = {0xF0U, 0x7DU, 0x4DU, 0x4BU, 0x01U, 0x02U, 0x03U, 0xF7U};
        const uint8_t in9[9] = {0xF0U, 0x7DU, 0x4DU, 0x4BU, 0x01U, 0x02U, 0x03U, 0x04U, 0xF7U};
        uint8_t pkts[4][4];
        uint8_t out[12];
        uint32_t npkt;
        uint32_t i;
        uint32_t pos;
        uint8_t cable = 99U;

        /* 7 bytes -> 2x CIN 0x04 + 1x CIN 0x05 */
        npkt = fw_usb_midi_pack_sysex(2U, in7, 7U, &pkts[0][0], 4U);
        assert(npkt == 3U);
        assert(pkts[0][0] == 0x24U);
        assert(pkts[1][0] == 0x24U);
        assert(pkts[2][0] == 0x25U && pkts[2][1] == 0xF7U);
        pos = 0U;
        for (i = 0U; i < npkt; ++i) {
            uint32_t n = fw_usb_midi_unpack_packet(pkts[i], &cable, &out[pos]);
            assert(cable == 2U);
            pos += n;
        }
        assert(pos == 7U && memcmp(out, in7, 7U) == 0);

        /* 8 bytes -> 2x CIN 0x04 + 1x CIN 0x06 */
        npkt = fw_usb_midi_pack_sysex(0U, in8, 8U, &pkts[0][0], 4U);
        assert(npkt == 3U);
        assert(pkts[0][0] == 0x04U);
        assert(pkts[1][0] == 0x04U);
        assert(pkts[2][0] == 0x06U && pkts[2][2] == 0xF7U);
        pos = 0U;
        for (i = 0U; i < npkt; ++i) {
            pos += fw_usb_midi_unpack_packet(pkts[i], (uint8_t *)0, &out[pos]);
        }
        assert(pos == 8U && memcmp(out, in8, 8U) == 0);

        /* 9 bytes -> 2x CIN 0x04 + 1x CIN 0x07 */
        npkt = fw_usb_midi_pack_sysex(1U, in9, 9U, &pkts[0][0], 4U);
        assert(npkt == 3U);
        assert(pkts[0][0] == 0x14U);
        assert(pkts[1][0] == 0x14U);
        assert(pkts[2][0] == 0x17U && pkts[2][3] == 0xF7U);
        pos = 0U;
        for (i = 0U; i < npkt; ++i) {
            pos += fw_usb_midi_unpack_packet(pkts[i], &cable, &out[pos]);
            assert(cable == 1U);
        }
        assert(pos == 9U && memcmp(out, in9, 9U) == 0);

        /* CIN nao-SysEx (ex: Note On 0x09) deve ser ignorado com seguranca */
        {
            const uint8_t note_on[4] = {0x09U, 0x90U, 60U, 100U};
            uint8_t dummy[3];
            assert(fw_usb_midi_unpack_packet(note_on, &cable, dummy) == 0U);
        }
    }
}

static void test_usb_midi_control_loop_and_uploads(void) {
    MockUsbMidiHw hw;
    FwUsbMidiHwOps hw_ops;
    FwTransportOps tr_ops;
    uint8_t frame[FW_SYSEX_MAX_FRAME_BYTES];
    uint32_t flen = 0U;
    uint8_t rx_stream[2048];
    uint32_t rx_len;
    uint32_t tx_cursor = 0U;
    FwSysExMessage msg;
    uint8_t nam_blob[64];
    uint8_t ir_blob[32 * 4];
    uint32_t i;
    uint16_t nam_crc;
    uint16_t ir_crc;
    float audio[FW_AUDIO_BLOCK_FRAMES];

    memset(&hw, 0, sizeof(hw));
    fw_hal_init();
    fw_sfc_init();
    fw_audio_init();
    fw_usb_midi_init();
    fw_transport_init();
    fw_control_init();
    fw_upload_init();

    hw_ops.name = "mock-sinco-midi";
    hw_ops.ctx = &hw;
    hw_ops.init = mock_usb_init;
    hw_ops.rx_read_packet = mock_usb_rx_read;
    hw_ops.tx_write_packet = mock_usb_tx_write;
    hw_ops.is_connected = mock_usb_is_connected;
    fw_usb_midi_register_hw(&hw_ops);

    fw_usb_midi_as_transport_ops(&tr_ops);
    fw_transport_register(&tr_ops);

    /* 1. PING -> PONG via pacotes USB-MIDI 4 bytes */
    assert(fw_sysex_encode_frame(FW_MSG_PING, 1U, (const uint8_t *)0, 0U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    mock_usb_push_frame(&hw, frame, flen);
    fw_control_service(false);

    rx_len = mock_usb_unpack_tx_stream(&hw, tx_cursor, rx_stream, sizeof(rx_stream));
    tx_cursor = hw.tx_count;
    assert(fw_sysex_decode_frame(rx_stream, rx_len, &msg) == FW_SYSEX_OK);
    assert(msg.msg_type == FW_MSG_PONG && msg.seq == 1U && msg.payload_len == 4U);
    assert(memcmp(msg.payload, "MK30", 4U) == 0);

    /* 2. PARAM_SET_LIVE -> ACK + alteracao no slot */
    {
        uint8_t p[6];
        p[0] = 0U;
        p[1] = 0U;
        write_f32_le(&p[2], -42.5f);
        assert(fw_sysex_encode_frame(FW_MSG_PARAM_SET_LIVE, 2U, p, 6U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
        mock_usb_push_frame(&hw, frame, flen);
        fw_control_service(false);

        rx_len = mock_usb_unpack_tx_stream(&hw, tx_cursor, rx_stream, sizeof(rx_stream));
        tx_cursor = hw.tx_count;
        assert(fw_sysex_decode_frame(rx_stream, rx_len, &msg) == FW_SYSEX_OK);
        assert(msg.msg_type == FW_MSG_ACK && msg.payload[0] == FW_MSG_PARAM_SET_LIVE);
    }

    /* 3. SCENE_SELECT (cena 2) + PRESET_DUMP_REQ -> PRESET_DUMP_DATA */
    {
        uint8_t sc = 2U;
        assert(fw_sysex_encode_frame(FW_MSG_SCENE_SELECT, 3U, &sc, 1U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
        mock_usb_push_frame(&hw, frame, flen);
        fw_control_service(false);
        tx_cursor = hw.tx_count;

        assert(fw_sysex_encode_frame(FW_MSG_PRESET_DUMP_REQ, 4U, (const uint8_t *)0, 0U, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
        mock_usb_push_frame(&hw, frame, flen);
        fw_control_service(false);

        rx_len = mock_usb_unpack_tx_stream(&hw, tx_cursor, rx_stream, sizeof(rx_stream));
        tx_cursor = hw.tx_count;
        assert(fw_sysex_decode_frame(rx_stream, rx_len, &msg) == FW_SYSEX_OK);
        assert(msg.msg_type == FW_MSG_PRESET_DUMP_DATA && msg.seq == 4U);
        assert(msg.payload[0] == 2U && msg.payload[1] == DSP_MAX_SLOTS);
    }

    /* 4. Upload .mknam ("MKNM") via USB-MIDI e aplicacao fora do audio */
    memset(nam_blob, 0, sizeof(nam_blob));
    nam_blob[0] = 'M'; nam_blob[1] = 'K'; nam_blob[2] = 'N'; nam_blob[3] = 'M';
    write_u32_le(&nam_blob[4], 1U);     /* version */
    write_u32_le(&nam_blob[8], 2U);     /* LSTM */
    write_u32_le(&nam_blob[12], 48000U);/* sample_rate */
    write_u32_le(&nam_blob[16], 1U);    /* num_layers */
    write_u32_le(&nam_blob[20], 4U);    /* hidden_size */
    write_u32_le(&nam_blob[24], 0U);    /* kernel_size */
    write_u32_le(&nam_blob[28], 8U);    /* weight_count */
    for (i = 0U; i < 8U; ++i) {
        write_f32_le(&nam_blob[32U + i * 4U], 0.05f * (float)(i + 1U));
    }
    nam_crc = fw_crc16_ccitt_false(nam_blob, sizeof(nam_blob));
    {
        uint8_t meta[11];
        uint8_t chunk[2 + sizeof(nam_blob)];
        meta[0] = 2U;
        write_u32_le(&meta[1], 8U);
        write_u32_le(&meta[5], (uint32_t)sizeof(nam_blob));
        write_u16_le(&meta[9], nam_crc);
        assert(fw_sysex_encode_frame(FW_MSG_NAM_UPLOAD_META, 10U, meta, sizeof(meta), frame, sizeof(frame), &flen) == FW_SYSEX_OK);
        mock_usb_push_frame(&hw, frame, flen);

        write_u16_le(&chunk[0], 0U);
        memcpy(&chunk[2], nam_blob, sizeof(nam_blob));
        assert(fw_sysex_encode_frame(FW_MSG_NAM_UPLOAD_CHUNK, 11U, chunk, (uint16_t)sizeof(chunk), frame, sizeof(frame), &flen) == FW_SYSEX_OK);
        mock_usb_push_frame(&hw, frame, flen);

        fw_control_service(false);
        tx_cursor = hw.tx_count;
        assert(!fw_upload_nam_pending());
        assert(fw_upload_get_stats()->nam_applied == 1U);
    }

    /* 5. Upload IR 48 kHz f32 via USB-MIDI e aplicacao fora do audio */
    for (i = 0U; i < 32U; ++i) {
        write_f32_le(&ir_blob[i * 4U], (i == 0U) ? 0.8f : 0.0f);
    }
    ir_crc = fw_crc16_ccitt_false(ir_blob, sizeof(ir_blob));
    {
        uint8_t meta[14];
        uint8_t chunk[2 + sizeof(ir_blob)];
        write_u32_le(&meta[0], 48000U);
        write_u32_le(&meta[4], 32U);
        write_u32_le(&meta[8], (uint32_t)sizeof(ir_blob));
        write_u16_le(&meta[12], ir_crc);
        assert(fw_sysex_encode_frame(FW_MSG_IR_UPLOAD_META, 12U, meta, sizeof(meta), frame, sizeof(frame), &flen) == FW_SYSEX_OK);
        mock_usb_push_frame(&hw, frame, flen);

        write_u16_le(&chunk[0], 0U);
        memcpy(&chunk[2], ir_blob, sizeof(ir_blob));
        assert(fw_sysex_encode_frame(FW_MSG_IR_UPLOAD_CHUNK, 13U, chunk, (uint16_t)sizeof(chunk), frame, sizeof(frame), &flen) == FW_SYSEX_OK);
        mock_usb_push_frame(&hw, frame, flen);

        fw_control_service(false);
        tx_cursor = hw.tx_count;
        assert(!fw_upload_ir_pending());
        assert(fw_upload_get_stats()->ir_applied == 1U);
    }

    /* 6. Processa audio + emite TUNER_TELEMETRY pelo laco nao-real-time */
    for (i = 0U; i < FW_AUDIO_BLOCK_FRAMES; ++i) {
        audio[i] = 0.25f * sinf(2.0f * 3.14159265f * 55.0f * (float)i / 48000.0f);
    }
    fw_audio_process_block(audio, FW_AUDIO_BLOCK_FRAMES);
    fw_control_service(true);

    rx_len = mock_usb_unpack_tx_stream(&hw, tx_cursor, rx_stream, sizeof(rx_stream));
    assert(rx_len > 0U);
    assert(fw_sysex_decode_frame(rx_stream, rx_len, &msg) == FW_SYSEX_OK);
    assert(msg.msg_type == FW_MSG_TUNER_TELEMETRY && msg.payload_len == 17U);

    assert(fw_usb_midi_get_stats()->rx_packets > 0U);
    assert(fw_usb_midi_get_stats()->tx_packets > 0U);
}

static void test_fw_main_boot_wiring(void) {
    fw_main();
    assert(fw_get_runtime_info()->boot_magic == 0x4D4B3330UL);
    assert(fw_get_runtime_info()->sample_rate_hz == 48000U);
    assert(fw_usb_midi_get_stats()->hw_registered == false);
    assert(fw_hal_get_status()->boot_area_protected == true);
    assert(fw_hal_get_status()->flash_write_blocked == true);
}

/*
 * Modo pipe para integracao ponta a ponta com web-editor/:
 * Le linhas hex de pacotes USB-MIDI de 4 bytes da stdin, processa via
 * fw_control_service() e imprime pacotes USB-MIDI TX de 4 bytes em hex na stdout.
 */
static int run_usb_midi_hex_pipe(void) {
    MockUsbMidiHw hw;
    FwUsbMidiHwOps hw_ops;
    FwTransportOps tr_ops;
    char line[128];
    uint32_t tx_cursor = 0U;

    memset(&hw, 0, sizeof(hw));
    fw_hal_init();
    fw_sfc_init();
    fw_audio_init();
    fw_usb_midi_init();
    fw_transport_init();
    fw_control_init();
    fw_upload_init();

    hw_ops.name = "pipe-sinco-midi";
    hw_ops.ctx = &hw;
    hw_ops.init = mock_usb_init;
    hw_ops.rx_read_packet = mock_usb_rx_read;
    hw_ops.tx_write_packet = mock_usb_tx_write;
    hw_ops.is_connected = mock_usb_is_connected;
    fw_usb_midi_register_hw(&hw_ops);
    fw_usb_midi_as_transport_ops(&tr_ops);
    fw_transport_register(&tr_ops);

    while (fgets(line, sizeof(line), stdin) != NULL) {
        unsigned int b0, b1, b2, b3;
        if (strncmp(line, "FLUSH_TUNER", 11) == 0) {
            uint32_t i;
            fw_control_service(true);
            for (i = tx_cursor; i < hw.tx_count; ++i) {
                printf("%02X%02X%02X%02X\n",
                       hw.tx_pkts[i][0], hw.tx_pkts[i][1], hw.tx_pkts[i][2], hw.tx_pkts[i][3]);
            }
            tx_cursor = hw.tx_count;
            fflush(stdout);
            continue;
        }
        if (strncmp(line, "FLUSH", 5) == 0) {
            uint32_t i;
            fw_control_service(false);
            for (i = tx_cursor; i < hw.tx_count; ++i) {
                printf("%02X%02X%02X%02X\n",
                       hw.tx_pkts[i][0], hw.tx_pkts[i][1], hw.tx_pkts[i][2], hw.tx_pkts[i][3]);
            }
            tx_cursor = hw.tx_count;
            fflush(stdout);
            continue;
        }
        if (sscanf(line, "%02x%02x%02x%02x", &b0, &b1, &b2, &b3) == 4) {
            assert(hw.rx_head < 1024U);
            hw.rx_pkts[hw.rx_head][0] = (uint8_t)b0;
            hw.rx_pkts[hw.rx_head][1] = (uint8_t)b1;
            hw.rx_pkts[hw.rx_head][2] = (uint8_t)b2;
            hw.rx_pkts[hw.rx_head][3] = (uint8_t)b3;
            hw.rx_head++;
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--usb-midi-pipe") == 0) {
        return run_usb_midi_hex_pipe();
    }
    test_usb_midi_descriptors_and_packet_cin();
    test_usb_midi_control_loop_and_uploads();
    test_fw_main_boot_wiring();
    printf("All fw-mk300 USB-MIDI Sinco-Midi & integration tests passed.\n");
    return 0;
}
