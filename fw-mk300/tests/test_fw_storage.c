#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "dsp_nam_ref_model.h"
#include "fw_audio.h"
#include "fw_control.h"
#include "fw_flash.h"
#include "fw_hal.h"
#include "fw_sfc.h"
#include "fw_store.h"
#include "fw_sysex.h"
#include "fw_transport.h"
#include "fw_upload.h"

/* ---------- Flash NOR simulada em RAM (semantica 1->0 so por erase) ---------- */
static uint8_t g_flash[8UL * 1024UL * 1024UL];
static int g_fail_program_after = -1; /* >=0: falha a partir da N-esima chamada */
static uint32_t g_prog_calls;
static uint32_t g_erase_calls;

static bool sim_read(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len) {
    (void)ctx;
    assert((uint64_t)addr + len <= sizeof(g_flash));
    memcpy(dst, &g_flash[addr], len);
    return true;
}

static bool sim_program(void *ctx, uint32_t addr, const uint8_t *src, uint32_t len) {
    uint32_t i;
    (void)ctx;
    if (g_fail_program_after >= 0 && (int)g_prog_calls >= g_fail_program_after) {
        g_prog_calls++;
        return false;
    }
    g_prog_calls++;
    assert((uint64_t)addr + len <= sizeof(g_flash));
    for (i = 0U; i < len; ++i) {
        assert((uint8_t)(g_flash[addr + i] & src[i]) == src[i]); /* nunca reescrever sem apagar */
        g_flash[addr + i] = (uint8_t)(g_flash[addr + i] & src[i]);
    }
    return true;
}

static bool sim_erase(void *ctx, uint32_t addr) {
    (void)ctx;
    assert((addr % 4096U) == 0U);
    g_erase_calls++;
    memset(&g_flash[addr], 0xFF, 4096U);
    return true;
}

static void flash_attach(void) {
    FwFlashOps ops;
    memset(g_flash, 0xFF, sizeof(g_flash));
    g_fail_program_after = -1;
    g_prog_calls = 0U;
    g_erase_calls = 0U;
    ops.ctx = (void *)0;
    ops.read = sim_read;
    ops.program = sim_program;
    ops.erase_sector = sim_erase;
    fw_flash_register(&ops);
}

/* ---------- Transporte mock ---------- */
typedef struct {
    uint8_t rx_buf[8192];
    uint32_t rx_head, rx_tail;
    uint8_t tx_buf[8192];
    uint32_t tx_len;
} Mock;
static Mock g_mock;

static bool mock_pop(void *ctx, uint8_t *b) {
    Mock *m = (Mock *)ctx;
    if (m->rx_head >= m->rx_tail) {
        return false;
    }
    *b = m->rx_buf[m->rx_head++];
    return true;
}

static bool mock_tx(void *ctx, const uint8_t *d, uint32_t n) {
    Mock *m = (Mock *)ctx;
    assert(m->tx_len + n <= sizeof(m->tx_buf));
    memcpy(&m->tx_buf[m->tx_len], d, n);
    m->tx_len += n;
    return true;
}

static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void wrf(uint8_t *p, float f) {
    union { uint32_t u; float f; } c;
    c.f = f;
    wr32(p, c.u);
}

static void env_reset(bool with_flash) {
    static FwTransportOps ops;
    ops.name = "mock";
    ops.ctx = &g_mock;
    ops.rx_pop_byte = mock_pop;
    ops.tx_write = mock_tx;
    memset(&g_mock, 0, sizeof(g_mock));
    fw_flash_unregister();
    if (with_flash) {
        flash_attach();
    }
    fw_audio_init();
    fw_transport_init();
    fw_transport_register(&ops);
    fw_control_init();
    fw_upload_init();
}

/* Envia 1 frame e devolve tipo da resposta (ACK/NACK) e codigo de erro. */
static uint8_t send_frame(uint8_t type, uint8_t seq, const uint8_t *pl, uint16_t len, uint8_t *err) {
    uint8_t frame[1300];
    uint32_t flen = 0U;
    FwSysExMessage reply;
    g_mock.rx_head = g_mock.rx_tail = 0U;
    g_mock.tx_len = 0U;
    assert(fw_sysex_encode_frame(type, seq, pl, len, frame, sizeof(frame), &flen) == FW_SYSEX_OK);
    memcpy(g_mock.rx_buf, frame, flen);
    g_mock.rx_tail = flen;
    for (int k = 0; k < 16 && g_mock.tx_len == 0U; ++k) { /* poll tem orcamento de 256 B/chamada */
        fw_control_poll();
    }
    assert(fw_sysex_decode_frame(g_mock.tx_buf, g_mock.tx_len, &reply) == FW_SYSEX_OK);
    assert(reply.seq == seq);
    if (err != (uint8_t *)0) {
        *err = (reply.payload_len >= 2U) ? reply.payload[1] : 0U;
    }
    return reply.msg_type;
}

static uint8_t send_chunks(uint8_t type, const uint8_t *data, uint32_t len, uint32_t chunk, uint8_t *err) {
    uint8_t pl[2 + 256];
    uint32_t off = 0U;
    uint16_t idx = 0U;
    uint8_t r = FW_MSG_ACK;
    while (off < len) {
        uint32_t n = len - off;
        if (n > chunk) {
            n = chunk;
        }
        pl[0] = (uint8_t)idx;
        pl[1] = (uint8_t)(idx >> 8);
        memcpy(&pl[2], &data[off], n);
        r = send_frame(type, (uint8_t)(idx & 0x7FU), pl, (uint16_t)(n + 2U), err);
        if (r != FW_MSG_ACK) {
            return r;
        }
        off += n;
        idx++;
    }
    return r;
}

/* ---------- Construcao de .mknam a partir do modelo de referencia ---------- */
static uint32_t build_mknam(uint8_t *out, float scale) {
    uint32_t pos = 0U;
    uint32_t i;
    memcpy(out, "MKNM", 4U);
    wr32(&out[4], 1U);
    wr32(&out[8], 1U);
    wr32(&out[12], 48000U);
    wr32(&out[16], DSP_NAM_REF_NUM_LAYERS);
    wr32(&out[20], DSP_NAM_REF_CHANNELS);
    wr32(&out[24], DSP_NAM_REF_KERNEL_SIZE);
    wr32(&out[28], DSP_NAM_REF_NUM_WEIGHTS);
    pos = 32U;
    wr32(&out[pos], DSP_NAM_REF_GATED);
    pos += 4U;
    for (i = 0U; i < DSP_NAM_REF_NUM_LAYERS; ++i) {
        wr32(&out[pos], k_dsp_nam_ref_dilations[i]);
        pos += 4U;
    }
    for (i = 0U; i < DSP_NAM_REF_NUM_WEIGHTS; ++i) {
        wrf(&out[pos], k_dsp_nam_ref_weights[i] * scale);
        pos += 4U;
    }
    return pos;
}

static void nam_meta(uint8_t *m, uint32_t weights, uint32_t total) {
    m[0] = 1U;
    wr32(&m[1], weights);
    wr32(&m[5], total);
}

static DspSlot *slot_of(DspSlotType t) {
    uint32_t s;
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        if (fw_audio_get_chain()->slots[s].type == t) {
            return &fw_audio_get_chain()->slots[s];
        }
    }
    return (DspSlot *)0;
}

/* ================= Testes ================= */

static void test_crc_incremental(void) {
    const uint8_t v[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    uint16_t c = fw_crc16_ccitt_false_update(0xFFFFU, v, 4U);
    c = fw_crc16_ccitt_false_update(c, &v[4], 5U);
    assert(c == 0x29B1U);
    assert(c == fw_crc16_ccitt_false(v, 9U));
}

static void test_flash_guards_and_fallback(void) {
    FwGlobalConfig g;
    FwPresetData p;
    uint8_t buf[8];
    uint32_t n;

    /* Sem backend: nada grava, padroes seguros */
    env_reset(false);
    assert(!fw_flash_available());
    assert(fw_store_save_glob(&(FwGlobalConfig){0U, 0U, 0U, 0U}) == FW_STORE_NO_FLASH);
    assert(fw_store_load_glob(&g) == FW_STORE_NO_FLASH);
    assert(g.expr_dest == FW_EXPR_DEST_POST_VOLUME && g.last_preset == 0U && g.expr_invert == 0U);
    assert(fw_store_load_preset(0U, &p) == FW_STORE_NO_FLASH);
    assert(fw_store_load_blob(FW_BLOB_NAM, buf, sizeof(buf), &n) == FW_STORE_NO_FLASH);
    assert(fw_store_restore_boot() == FW_STORE_NO_FLASH);

    /* Regioes permitidas: apenas VM e USR */
    flash_attach();
    assert(!fw_flash_region_allowed(0x00000000UL, 16U));              /* PRCT/app: proibido */
    assert(!fw_flash_region_allowed(FW_VM_BASE_ADDR - 1U, 2U));
    assert(fw_flash_region_allowed(FW_VM_BASE_ADDR, 16U));
    assert(!fw_flash_region_allowed(FW_VM_BASE_ADDR + FW_VM_SIZE_BYTES - 8U, 16U));
    assert(fw_flash_region_allowed(FW_USR_BASE_ADDR + FW_USR_SIZE_BYTES - 16U, 16U));
    assert(!fw_flash_region_allowed(0x7FF000UL, 16U));                /* key_mac: proibido */
    assert(!fw_flash_erase(0x00001000UL, 4096U));
    assert(!fw_flash_erase(FW_VM_BASE_ADDR + 1U, 4096U));             /* desalinhado */

    /* Flash virgem (0xFF): sem registro valido => padrao */
    assert(fw_store_load_glob(&g) == FW_STORE_DEFAULTED);
    assert(fw_store_load_preset(3U, &p) == FW_STORE_DEFAULTED);
    assert(p.active_scene == 0U && p.slot_type[0] == (uint8_t)DSP_SLOT_EMPTY);
}

static void test_glob_roundtrip_ab_and_corruption(void) {
    FwGlobalConfig g, r;
    uint32_t a = FW_VM_BASE_ADDR;
    uint32_t b = FW_VM_BASE_ADDR + 4096U;

    env_reset(true);
    g.last_preset = 2U; g.last_scene = 3U; g.expr_dest = FW_EXPR_DEST_POST_VOLUME; g.expr_invert = 1U;
    assert(fw_store_save_glob(&g) == FW_STORE_OK);
    assert(fw_store_load_glob(&r) == FW_STORE_OK);
    assert(r.last_preset == 2U && r.last_scene == 3U && r.expr_invert == 1U);

    g.last_preset = 5U;
    assert(fw_store_save_glob(&g) == FW_STORE_OK);       /* vai para slot B */
    assert(fw_store_load_glob(&r) == FW_STORE_OK && r.last_preset == 5U);

    /* Corrompe o mais novo (B) => volta ao anterior valido (A) */
    g_flash[b + FW_STORE_HDR_BYTES] ^= 0x01U;
    assert(fw_store_load_glob(&r) == FW_STORE_OK && r.last_preset == 2U);

    /* Corrompe ambos => padrao seguro */
    g_flash[a + FW_STORE_HDR_BYTES] ^= 0x01U;
    assert(fw_store_load_glob(&r) == FW_STORE_DEFAULTED);
    assert(r.expr_dest == FW_EXPR_DEST_POST_VOLUME && r.last_preset == 0U && r.expr_invert == 0U);

    /* Entradas invalidas sao rejeitadas na escrita */
    g.expr_dest = 7U;
    assert(fw_store_save_glob(&g) == FW_STORE_BAD_ARG);
    g.expr_dest = 0U; g.last_preset = 9U;
    assert(fw_store_save_glob(&g) == FW_STORE_BAD_ARG);
}

static void test_preset_roundtrip_and_apply(void) {
    FwPresetData r;
    FwGlobalConfig g;
    uint32_t i;

    env_reset(true);
    assert(fw_control_select_scene(1U));
    assert(fw_control_set_param(6U, 0U, 0.85f));
    assert(fw_control_select_scene(2U));
    assert(fw_control_set_param(6U, 0U, 0.20f));
    assert(fw_control_set_slot_bypass(1U, true));
    assert(fw_store_save_current_preset(4U, "Bass Slap") == FW_STORE_OK);
    g.last_preset = 4U; g.last_scene = 2U; g.expr_dest = 0U; g.expr_invert = 1U;
    assert(fw_store_save_glob(&g) == FW_STORE_OK);

    /* Simula novo boot: estado limpo, mesma flash */
    {
        static uint8_t keep[8UL * 1024UL * 1024UL];
        memcpy(keep, g_flash, sizeof(g_flash));
        env_reset(true);
        memcpy(g_flash, keep, sizeof(g_flash));
    }
    assert(fw_store_load_preset(4U, &r) == FW_STORE_OK);
    assert(strcmp(r.name, "Bass Slap") == 0);
    assert(fabsf(r.scenes[1].params[6][0] - 0.85f) < 1e-6f);
    assert(fabsf(r.scenes[2].params[6][0] - 0.20f) < 1e-6f);
    assert(r.scenes[2].bypassed[1]);

    assert(fw_store_restore_boot() == FW_STORE_OK);
    assert(fw_control_get_state()->active_scene == 2U);
    assert(fabsf(fw_audio_get_chain()->slots[6].params.merge.mix_b - 0.20f) < 1e-4f);
    assert(fw_audio_get_chain()->slots[1].bypassed);
    /* destino do pedal = volume pos-cadeia, invertido: pedal 1.0 => ganho 0 */
    fw_control_get_global(&g);
    assert(g.expr_dest == FW_EXPR_DEST_POST_VOLUME && g.expr_invert == 1U);
    fw_control_set_expr_pedal(1.0f);
    assert(fw_audio_get_stats()->post_gain_target < 1e-6f);
    fw_control_set_expr_pedal(0.0f);
    assert(fw_audio_get_stats()->post_gain_target > 0.999f);

    /* Preset com CRC valido mas conteudo invalido (tipo de slot 99) => fallback + estado vivo intacto */
    for (i = 0U; i < 2U; ++i) {
        uint32_t addr = FW_VM_BASE_ADDR + (2U + 2U * 4U + i) * 4096U;
        uint8_t h[FW_STORE_HDR_BYTES];
        uint8_t pl[FW_STORE_PRESET_BYTES];
        uint16_t crc;
        memcpy(h, &g_flash[addr], sizeof(h));
        if (h[0] != 0x4DU) { /* 'M' do magic */
            continue;
        }
        memcpy(pl, &g_flash[addr + FW_STORE_HDR_BYTES], sizeof(pl));
        pl[17] = 99U; /* slot_type[0] invalido */
        h[16] = h[17] = 0U;
        crc = fw_crc16_ccitt_false_update(0xFFFFU, h, 16U);
        crc = fw_crc16_ccitt_false_update(crc, pl, sizeof(pl));
        h[16] = (uint8_t)crc; h[17] = (uint8_t)(crc >> 8);
        memset(&g_flash[addr], 0xFF, 4096U); /* regrava inteiro com crc coerente */
        memcpy(&g_flash[addr], h, sizeof(h));
        memcpy(&g_flash[addr + FW_STORE_HDR_BYTES], pl, sizeof(pl));
    }
    {
        DspSlotType before = fw_audio_get_chain()->slots[0].type;
        assert(fw_store_recall_preset(4U) == FW_STORE_DEFAULTED);
        assert(fw_audio_get_chain()->slots[0].type == before);
    }
    assert(fw_store_save_preset(8U, &r) == FW_STORE_BAD_ARG);
}

static void test_power_loss_keeps_previous(void) {
    FwGlobalConfig g, r;
    env_reset(true);
    g.last_preset = 1U; g.last_scene = 1U; g.expr_dest = 0U; g.expr_invert = 0U;
    assert(fw_store_save_glob(&g) == FW_STORE_OK);

    /* Falha durante a gravacao do payload (apos erase) */
    g.last_preset = 6U;
    g_fail_program_after = (int)g_prog_calls;
    assert(fw_store_save_glob(&g) == FW_STORE_IO_ERROR);
    g_fail_program_after = -1;
    assert(fw_store_load_glob(&r) == FW_STORE_OK && r.last_preset == 1U);

    /* Falha so no cabecalho (payload gravado, cabecalho nao) */
    g_fail_program_after = (int)g_prog_calls + 1;
    assert(fw_store_save_glob(&g) == FW_STORE_IO_ERROR);
    g_fail_program_after = -1;
    assert(fw_store_load_glob(&r) == FW_STORE_OK && r.last_preset == 1U);

    assert(fw_store_save_glob(&g) == FW_STORE_OK);
    assert(fw_store_load_glob(&r) == FW_STORE_OK && r.last_preset == 6U);
}

static void test_nam_transfer_apply_persist_restore(void) {
    static uint8_t mk[FW_STORE_NAM_MAX_BYTES];
    uint8_t meta[11];
    uint32_t len;
    uint8_t err = 0U;
    uint16_t crc;
    float w0_default;
    DspSlot *nam;

    env_reset(true);
    nam = slot_of(DSP_SLOT_AMP_NAM);
    assert(nam != (DspSlot *)0);
    w0_default = nam->params.amp_nam.weights[0];

    len = build_mknam(mk, 0.5f);
    assert(len <= 65536U);
    crc = fw_crc16_ccitt_false(mk, len);

    nam_meta(meta, DSP_NAM_REF_NUM_WEIGHTS, len);
    meta[9] = (uint8_t)crc;
    meta[10] = (uint8_t)(crc >> 8);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 1U, meta, 11U, &err) == FW_MSG_ACK);
    assert(send_chunks(FW_MSG_NAM_UPLOAD_CHUNK, mk, len, 128U, &err) == FW_MSG_ACK);
    /* Ultimo chunk ja foi seguido pelo apply_pending do poll */
    assert(!fw_upload_nam_pending());
    assert(fw_upload_get_stats()->nam_applied == 1U);
    assert(fw_upload_get_stats()->persist_ok == 1U);
    assert(fabsf(nam->params.amp_nam.weights[0] - w0_default * 0.5f) < 1e-6f ||
           fabsf(w0_default) < 1e-9f);
    assert(fabsf(nam->params.amp_nam.weights[10] - k_dsp_nam_ref_weights[10] * 0.5f) < 1e-6f);

    /* Audio continua finito com o modelo novo */
    {
        float blk[64];
        uint32_t i, b;
        for (b = 0U; b < 8U; ++b) {
            for (i = 0U; i < 64U; ++i) {
                blk[i] = 0.3f * sinf(2.0f * 3.14159265f * 110.0f * (float)(b * 64U + i) / 48000.0f);
            }
            fw_audio_process_block(blk, 64U);
            for (i = 0U; i < 64U; ++i) {
                assert(isfinite(blk[i]));
            }
        }
    }

    /* Reboot: novo estado (flash mantida) restaura o modelo do USR */
    {
        static uint8_t keep[8UL * 1024UL * 1024UL];
        memcpy(keep, g_flash, sizeof(g_flash));
        env_reset(true);
        memcpy(g_flash, keep, sizeof(g_flash));
    }
    nam = slot_of(DSP_SLOT_AMP_NAM);
    assert(fabsf(nam->params.amp_nam.weights[10] - k_dsp_nam_ref_weights[10]) < 1e-6f);
    assert(fw_upload_restore_from_flash() == 1U);
    assert(fabsf(nam->params.amp_nam.weights[10] - k_dsp_nam_ref_weights[10] * 0.5f) < 1e-6f);
}

static void test_nam_rejections(void) {
    static uint8_t mk[FW_STORE_NAM_MAX_BYTES];
    uint8_t meta[11];
    uint8_t chunk[2 + 16];
    uint32_t len;
    uint8_t err = 0U;
    uint16_t crc;

    env_reset(true);
    len = build_mknam(mk, 1.0f);

    /* Limites no META */
    nam_meta(meta, DSP_NAM_REF_NUM_WEIGHTS, 65537U);                      /* > 64 KB */
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 1U, meta, 9U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);
    nam_meta(meta, 16385U, len);                                          /* > orcamento de pesos */
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 1U, meta, 9U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);
    nam_meta(meta, 0U, len);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 1U, meta, 9U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);
    nam_meta(meta, DSP_NAM_REF_NUM_WEIGHTS, len);
    meta[0] = 9U;                                                         /* arch invalida */
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 1U, meta, 9U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 1U, meta, 5U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_PAYLOAD);

    /* CHUNK sem sessao */
    chunk[0] = 0U; chunk[1] = 0U;
    assert(send_frame(FW_MSG_NAM_UPLOAD_CHUNK, 2U, chunk, 18U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_SEQUENCE);

    /* Chunk fora de ordem */
    nam_meta(meta, DSP_NAM_REF_NUM_WEIGHTS, len);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 3U, meta, 9U, &err) == FW_MSG_ACK);
    chunk[0] = 1U; /* esperado 0 */
    assert(send_frame(FW_MSG_NAM_UPLOAD_CHUNK, 4U, chunk, 18U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_SEQUENCE);

    /* Retransmissao do mesmo chunk e idempotente */
    memcpy(&chunk[2], mk, 16U);
    chunk[0] = 0U;
    assert(send_frame(FW_MSG_NAM_UPLOAD_CHUNK, 5U, chunk, 18U, &err) == FW_MSG_ACK);
    assert(send_frame(FW_MSG_NAM_UPLOAD_CHUNK, 6U, chunk, 18U, &err) == FW_MSG_ACK);
    assert(fw_upload_get_stats()->chunks_ok == 2U);

    /* CRC-16 do conteudo divergente => NACK CRC e nada aplicado */
    crc = (uint16_t)(fw_crc16_ccitt_false(mk, len) ^ 0x0101U);
    nam_meta(meta, DSP_NAM_REF_NUM_WEIGHTS, len);
    meta[9] = (uint8_t)crc; meta[10] = (uint8_t)(crc >> 8);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 7U, meta, 11U, &err) == FW_MSG_ACK);
    assert(send_chunks(FW_MSG_NAM_UPLOAD_CHUNK, mk, len, 200U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_CRC);
    assert(fw_upload_get_stats()->nam_applied == 0U && !fw_upload_nam_pending());

    /* Conteudo com magic errado => NACK CONTENT */
    mk[0] = 'X';
    nam_meta(meta, DSP_NAM_REF_NUM_WEIGHTS, len);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 8U, meta, 9U, &err) == FW_MSG_ACK);
    assert(send_chunks(FW_MSG_NAM_UPLOAD_CHUNK, mk, len, 200U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_CONTENT);
    mk[0] = 'M';

    /* Peso NaN => NACK CONTENT */
    wr32(&mk[len - 4U], 0x7FC00000UL);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 9U, meta, 9U, &err) == FW_MSG_ACK);
    assert(send_chunks(FW_MSG_NAM_UPLOAD_CHUNK, mk, len, 200U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_CONTENT);

    /* Chunk maior que o limite e dados alem do total */
    nam_meta(meta, DSP_NAM_REF_NUM_WEIGHTS, len);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 10U, meta, 9U, &err) == FW_MSG_ACK);
    {
        uint8_t big[2 + 300];
        memset(big, 0, sizeof(big));
        assert(send_frame(FW_MSG_NAM_UPLOAD_CHUNK, 11U, big, 302U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);
    }

    /* Nada foi persistido apos tantas rejeicoes */
    assert(fw_upload_get_stats()->persist_ok == 0U && g_erase_calls == 0U);
}

static void test_ir_transfer_and_rejections(void) {
    static uint8_t ir[2048 * 4];
    uint8_t meta[12];
    uint8_t err = 0U;
    uint32_t i;
    DspSlot *cab;
    uint32_t parts_before;

    env_reset(true);
    cab = slot_of(DSP_SLOT_CAB_IR);
    assert(cab != (DspSlot *)0);
    parts_before = cab->params.cab_ir.num_partitions;

    for (i = 0U; i < 2048U; ++i) {
        wrf(&ir[4U * i], (i == 0U) ? 1.0f : 0.5f * expf(-(float)i / 200.0f) * ((i & 1U) ? 1.0f : -1.0f));
    }

    /* Limites no META */
    wr32(&meta[0], 44100U); wr32(&meta[4], 100U); wr32(&meta[8], 400U);
    assert(send_frame(FW_MSG_IR_UPLOAD_META, 1U, meta, 12U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);
    wr32(&meta[0], 48000U); wr32(&meta[4], 2049U); wr32(&meta[8], 2049U * 4U);
    assert(send_frame(FW_MSG_IR_UPLOAD_META, 1U, meta, 12U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);
    wr32(&meta[4], 2048U); wr32(&meta[8], 2048U * 4U - 4U);               /* total inconsistente */
    assert(send_frame(FW_MSG_IR_UPLOAD_META, 1U, meta, 12U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);
    wr32(&meta[4], 0U); wr32(&meta[8], 0U);
    assert(send_frame(FW_MSG_IR_UPLOAD_META, 1U, meta, 12U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_LIMITS);

    /* IR de 2048 amostras (limite exato) aceita, aplica e persiste */
    wr32(&meta[4], 2048U); wr32(&meta[8], 2048U * 4U);
    assert(send_frame(FW_MSG_IR_UPLOAD_META, 2U, meta, 12U, &err) == FW_MSG_ACK);
    assert(send_chunks(FW_MSG_IR_UPLOAD_CHUNK, ir, 2048U * 4U, 128U, &err) == FW_MSG_ACK);
    assert(fw_upload_get_stats()->ir_applied == 1U && fw_upload_get_stats()->persist_ok == 1U);
    assert(cab->params.cab_ir.num_partitions == 32U && parts_before != 32U);

    /* Amostra Inf => NACK CONTENT */
    wr32(&ir[400], 0x7F800000UL);
    assert(send_frame(FW_MSG_IR_UPLOAD_META, 3U, meta, 12U, &err) == FW_MSG_ACK);
    assert(send_chunks(FW_MSG_IR_UPLOAD_CHUNK, ir, 2048U * 4U, 128U, &err) == FW_MSG_NACK && err == FW_UPLOAD_ERR_CONTENT);
    assert(fw_upload_get_stats()->ir_applied == 1U);

    /* Reboot: IR restaurado do USR */
    {
        static uint8_t keep[8UL * 1024UL * 1024UL];
        memcpy(keep, g_flash, sizeof(g_flash));
        env_reset(true);
        memcpy(g_flash, keep, sizeof(g_flash));
    }
    cab = slot_of(DSP_SLOT_CAB_IR);
    assert(cab->params.cab_ir.num_partitions != 32U);
    assert(fw_upload_restore_from_flash() == 1U);
    assert(cab->params.cab_ir.num_partitions == 32U);
}

static void test_upload_without_flash_still_applies(void) {
    static uint8_t mk[FW_STORE_NAM_MAX_BYTES];
    uint8_t meta[9];
    uint8_t err = 0U;
    uint32_t len;

    env_reset(false); /* sem backend de Flash */
    len = build_mknam(mk, 0.25f);
    nam_meta(meta, DSP_NAM_REF_NUM_WEIGHTS, len);
    assert(send_frame(FW_MSG_NAM_UPLOAD_META, 1U, meta, 9U, &err) == FW_MSG_ACK);
    assert(send_chunks(FW_MSG_NAM_UPLOAD_CHUNK, mk, len, 128U, &err) == FW_MSG_ACK);
    assert(fw_upload_get_stats()->nam_applied == 1U);
    assert(fw_upload_get_stats()->persist_ok == 0U && fw_upload_get_stats()->persist_fail == 1U);
    assert(fabsf(slot_of(DSP_SLOT_AMP_NAM)->params.amp_nam.weights[10] -
                 k_dsp_nam_ref_weights[10] * 0.25f) < 1e-6f);
}

static bool hal_mock_true(void *ctx) {
    (void)ctx;
    return true;
}

static void test_hal_defaults_and_boot_protection(void) {
    const FwHalStatus *st;
    FwHalOps ops;

    fw_hal_init();
    st = fw_hal_get_status();
    assert(!st->clocks_sdram_ready);
    assert(!st->audio_hw_ready);
    assert(!st->usb_midi_hw_ready);
    assert(!st->flash_sfc_ready);
    assert(st->boot_area_protected);
    assert(st->flash_write_blocked);

    /* Com flash_write_blocked == true, nenhuma escrita e permitida */
    assert(!fw_hal_flash_write_allowed(FW_BOOT_PROTECTED_BASE, 16U));
    assert(!fw_hal_flash_write_allowed(FW_VM_BASE_ADDR, 16U));
    assert(!fw_hal_flash_write_allowed(FW_USR_BASE_ADDR, 16U));

    /* Mesmo com HAL registrada, regiao de boot (0x0000..0x5FFF) e PRCT seguem bloqueadas */
    ops.ctx = (void *)0;
    ops.init_clocks_sdram = hal_mock_true;
    ops.init_audio_48k = hal_mock_true;
    ops.init_usb_midi = (bool (*)(void *))0;
    ops.init_flash_sfc = hal_mock_true;
    fw_hal_register(&ops);
    st = fw_hal_get_status();
    assert(st->clocks_sdram_ready && st->audio_hw_ready && !st->usb_midi_hw_ready && st->flash_sfc_ready);
    assert(st->boot_area_protected && st->flash_write_blocked);
    assert(!fw_hal_flash_write_allowed(0x00000000UL, 4096U));
    assert(!fw_hal_flash_write_allowed(0x00005FFFUL, 2U));
}

static bool sfc_sim_page_program(void *ctx, uint32_t addr, const uint8_t *src, uint32_t len) {
    assert(len > 0U && len <= FW_SFC_PAGE_BYTES);
    assert((addr / FW_SFC_PAGE_BYTES) == ((addr + len - 1U) / FW_SFC_PAGE_BYTES));
    return sim_program(ctx, addr, src, len);
}

static bool sfc_sim_erase_cmd(void *ctx, uint8_t cmd, uint32_t addr) {
    (void)ctx;
    if (cmd == FW_SFC_CMD_PAGE_ERASE) {
        assert((addr % FW_SFC_PAGE_BYTES) == 0U);
        memset(&g_flash[addr], 0xFF, FW_SFC_PAGE_BYTES);
        return true;
    }
    if (cmd == FW_SFC_CMD_SECTOR_ERASE) {
        return sim_erase(ctx, addr);
    }
    return false;
}

static void test_sfc_geometry_and_adapter(void) {
    FwSfcBusOps bus;
    FwFlashOps fops;
    uint8_t data[150];
    uint8_t readback[150];
    FwGlobalConfig g, r;
    uint32_t i;

    assert(FW_VM_SECTORS == 84U);
    assert(FW_USR_SECTORS == 699U);

    memset(g_flash, 0xFF, sizeof(g_flash));
    fw_hal_init();
    fw_sfc_init();
    assert(!fw_sfc_available());

    bus.ctx = (void *)0;
    bus.mmio_base = FW_SFC_MMIO_BASE_0;
    bus.read_bytes = sim_read;
    bus.page_program = sfc_sim_page_program;
    bus.erase_cmd = sfc_sim_erase_cmd;
    fw_sfc_register_bus(&bus);
    assert(fw_sfc_available());

    for (i = 0U; i < sizeof(data); ++i) {
        data[i] = (uint8_t)(i ^ 0x5AU);
    }

    /* Bloqueio fisico ativo por padrao: escrita/erase em VM/USR sao rejeitados */
    assert(!fw_sfc_erase_range(FW_VM_BASE_ADDR, FW_SFC_SECTOR_BYTES));
    assert(!fw_sfc_program(FW_VM_BASE_ADDR, data, sizeof(data)));

    /* Desbloqueado em simulacao: 0x0000..0x5FFF, PRCT e key_mac continuam protegidos */
    fw_hal_set_flash_write_blocked(false);
    assert(!fw_sfc_erase_range(0x00000000UL, FW_SFC_SECTOR_BYTES));
    assert(!fw_sfc_program(0x00005FF0UL, data, 32U));
    assert(!fw_sfc_erase_range(0x00006000UL, FW_SFC_SECTOR_BYTES));
    assert(!fw_sfc_erase_range(0x007FF000UL, FW_SFC_SECTOR_BYTES));
    assert(!fw_sfc_erase_range(FW_VM_BASE_ADDR + 1U, FW_SFC_PAGE_BYTES)); /* desalinhado */

    /* Escrita cruzando fronteira de pagina (200..349): 2 page_program (56 B + 94 B) */
    assert(fw_sfc_program(FW_VM_BASE_ADDR + 200U, data, (uint32_t)sizeof(data)));
    assert(fw_sfc_get_stats()->pages_programmed == 2U);
    assert(fw_sfc_read(FW_VM_BASE_ADDR + 200U, readback, (uint32_t)sizeof(readback)));
    assert(memcmp(data, readback, sizeof(data)) == 0);

    /* Apagamento hibrido 0x81 (256 B) + 0x20 (4096 B) como ota_erase */
    assert(fw_sfc_erase_range(FW_VM_BASE_ADDR + 3584U, 512U + 4096U));
    assert(fw_sfc_get_stats()->page_erases_0x81 == 2U);
    assert(fw_sfc_get_stats()->sector_erases_0x20 == 1U);

    /* Adaptador FwSfc -> FwFlashOps -> fw_store */
    memset(g_flash, 0xFF, sizeof(g_flash));
    fw_sfc_as_flash_ops(&fops);
    fw_flash_register(&fops);
    g.last_preset = 3U; g.last_scene = 1U; g.expr_dest = FW_EXPR_DEST_POST_VOLUME; g.expr_invert = 0U;
    assert(fw_store_save_glob(&g) == FW_STORE_OK);
    assert(fw_store_load_glob(&r) == FW_STORE_OK);
    assert(r.last_preset == 3U && r.last_scene == 1U);
    fw_flash_unregister();
    fw_hal_set_flash_write_blocked(true);
}

int main(void) {
    test_crc_incremental();
    test_hal_defaults_and_boot_protection();
    test_sfc_geometry_and_adapter();
    test_flash_guards_and_fallback();
    test_glob_roundtrip_ab_and_corruption();
    test_preset_roundtrip_and_apply();
    test_power_loss_keeps_previous();
    test_nam_transfer_apply_persist_restore();
    test_nam_rejections();
    test_ir_transfer_and_rejections();
    test_upload_without_flash_still_applies();
    printf("All fw-mk300 flash persistence / NAM+IR block transfer tests passed.\n");
    return 0;
}
