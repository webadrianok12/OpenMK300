#include "fw_store.h"

#include "fw_sysex.h"

#define KIND_GLOB   1U
#define KIND_PRESET 2U

#define SECTOR ((uint32_t)FW_FLASH_SECTOR_BYTES)

#define NAM_SLOT_BYTES (17UL * 4096UL)
#define IR_SLOT_BYTES  (3UL * 4096UL)
#define USR_NAM_A ((uint32_t)FW_USR_BASE_ADDR)
#define USR_NAM_B (USR_NAM_A + (uint32_t)NAM_SLOT_BYTES)
#define USR_IR_A  (USR_NAM_B + (uint32_t)NAM_SLOT_BYTES)
#define USR_IR_B  (USR_IR_A + (uint32_t)IR_SLOT_BYTES)

typedef struct {
    uint8_t  kind;
    uint8_t  index;
    uint32_t seq;
    uint32_t len;
    uint16_t crc;
} Hdr;

static uint32_t rd32(const uint8_t *p) {
    return ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static float rdf(const uint8_t *p) {
    union { uint32_t u; float f; } c;
    c.u = rd32(p);
    return c.f;
}

static void wrf(uint8_t *p, float v) {
    union { uint32_t u; float f; } c;
    c.f = v;
    wr32(p, c.u);
}

static bool f32_finite(float v) {
    union { uint32_t u; float f; } c;
    c.f = v;
    return ((c.u >> 23) & 0xFFU) != 0xFFU;
}

/* CRC cobre bytes 0..15 do cabecalho (tudo exceto o campo CRC) + payload. */
static void hdr_serialize(uint8_t *h, const Hdr *x) {
    uint32_t i;
    for (i = 0U; i < FW_STORE_HDR_BYTES; ++i) {
        h[i] = 0U;
    }
    wr32(&h[0], (uint32_t)FW_STORE_MAGIC);
    h[4] = x->kind;
    h[5] = (uint8_t)FW_STORE_VERSION;
    h[6] = x->index;
    wr32(&h[8], x->seq);
    wr32(&h[12], x->len);
    h[16] = (uint8_t)(x->crc & 0xFFU);
    h[17] = (uint8_t)((x->crc >> 8) & 0xFFU);
}

/* Le e valida um slot. Se dst != NULL copia payload (len <= cap). */
static bool slot_validate(uint32_t addr, uint32_t slot_bytes, uint8_t kind, uint8_t index,
                          uint8_t *dst, uint32_t cap, Hdr *out) {
    uint8_t h[FW_STORE_HDR_BYTES];
    uint8_t buf[64];
    Hdr x;
    uint16_t crc;
    uint32_t done = 0U;

    if (!fw_flash_read(addr, h, FW_STORE_HDR_BYTES)) {
        return false;
    }
    if (rd32(&h[0]) != (uint32_t)FW_STORE_MAGIC || h[4] != kind || h[5] != (uint8_t)FW_STORE_VERSION ||
        h[6] != index) {
        return false;
    }
    x.kind = h[4];
    x.index = h[6];
    x.seq = rd32(&h[8]);
    x.len = rd32(&h[12]);
    x.crc = (uint16_t)((uint16_t)h[16] | ((uint16_t)h[17] << 8));
    if (x.len == 0U || x.len > slot_bytes - FW_STORE_HDR_BYTES || (dst != (uint8_t *)0 && x.len > cap)) {
        return false;
    }
    crc = fw_crc16_ccitt_false_update(0xFFFFU, h, 16U);
    while (done < x.len) {
        uint32_t n = x.len - done;
        uint8_t *tgt = (dst != (uint8_t *)0) ? &dst[done] : buf;
        if (n > sizeof(buf)) {
            n = (uint32_t)sizeof(buf);
        }
        if (!fw_flash_read(addr + FW_STORE_HDR_BYTES + done, tgt, n)) {
            return false;
        }
        crc = fw_crc16_ccitt_false_update(crc, tgt, n);
        done += n;
    }
    if (crc != x.crc) {
        return false;
    }
    if (out != (Hdr *)0) {
        *out = x;
    }
    return true;
}

static bool seq_newer(uint32_t a, uint32_t b) {
    return (int32_t)(a - b) > 0;
}

static FwStoreStatus rec_load(uint32_t a, uint32_t b, uint32_t slot_bytes, uint8_t kind, uint8_t index,
                              uint8_t *dst, uint32_t cap, uint32_t *out_len) {
    Hdr ha;
    Hdr hb;
    bool va;
    bool vb;
    if (!fw_flash_available()) {
        return FW_STORE_NO_FLASH;
    }
    va = slot_validate(a, slot_bytes, kind, index, (uint8_t *)0, cap, &ha);
    vb = slot_validate(b, slot_bytes, kind, index, (uint8_t *)0, cap, &hb);
    if (!va && !vb) {
        return FW_STORE_DEFAULTED;
    }
    if (va && (!vb || seq_newer(ha.seq, hb.seq))) {
        if (!slot_validate(a, slot_bytes, kind, index, dst, cap, &ha)) {
            return FW_STORE_IO_ERROR;
        }
        *out_len = ha.len;
    } else {
        if (!slot_validate(b, slot_bytes, kind, index, dst, cap, &hb)) {
            return FW_STORE_IO_ERROR;
        }
        *out_len = hb.len;
    }
    return FW_STORE_OK;
}

static FwStoreStatus rec_save(uint32_t a, uint32_t b, uint32_t slot_bytes, uint8_t kind, uint8_t index,
                              const uint8_t *payload, uint32_t len) {
    Hdr ha;
    Hdr hb;
    Hdr nx;
    bool va;
    bool vb;
    uint32_t target;
    uint8_t h[FW_STORE_HDR_BYTES];
    uint32_t total = FW_STORE_HDR_BYTES + len;
    uint32_t erase_len = ((total + SECTOR - 1U) / SECTOR) * SECTOR;

    if (payload == (const uint8_t *)0 || len == 0U || len > slot_bytes - FW_STORE_HDR_BYTES) {
        return FW_STORE_BAD_ARG;
    }
    if (!fw_flash_available()) {
        return FW_STORE_NO_FLASH;
    }
    va = slot_validate(a, slot_bytes, kind, index, (uint8_t *)0, 0xFFFFFFFFUL, &ha);
    vb = slot_validate(b, slot_bytes, kind, index, (uint8_t *)0, 0xFFFFFFFFUL, &hb);
    if (va && (!vb || seq_newer(ha.seq, hb.seq))) {
        target = b;
        nx.seq = ha.seq + 1U;
    } else if (vb) {
        target = a;
        nx.seq = hb.seq + 1U;
    } else {
        target = a;
        nx.seq = 1U;
    }
    nx.kind = kind;
    nx.index = index;
    nx.len = len;
    /* CRC: cabecalho (sem campo CRC) + payload. */
    nx.crc = 0U;
    hdr_serialize(h, &nx);
    nx.crc = fw_crc16_ccitt_false_update(0xFFFFU, h, 16U);
    nx.crc = fw_crc16_ccitt_false_update(nx.crc, payload, len);
    hdr_serialize(h, &nx);

    if (!fw_flash_erase(target, erase_len)) {
        return FW_STORE_IO_ERROR;
    }
    if (!fw_flash_program(target + FW_STORE_HDR_BYTES, payload, len)) {
        return FW_STORE_IO_ERROR;
    }
    if (!fw_flash_program(target, h, FW_STORE_HDR_BYTES)) { /* cabecalho por ultimo */
        return FW_STORE_IO_ERROR;
    }
    if (!slot_validate(target, slot_bytes, kind, index, (uint8_t *)0, 0xFFFFFFFFUL, (Hdr *)0)) {
        return FW_STORE_IO_ERROR;
    }
    return FW_STORE_OK;
}

/* ---------------- VM: GLOB e presets ---------------- */

static uint32_t vm_slot(uint32_t sector_idx) {
    return (uint32_t)FW_VM_BASE_ADDR + sector_idx * SECTOR;
}

FwStoreStatus fw_store_save_glob(const FwGlobalConfig *g) {
    uint8_t b[FW_STORE_GLOB_BYTES];
    if (g == (const FwGlobalConfig *)0 || g->expr_dest != (uint8_t)FW_EXPR_DEST_POST_VOLUME ||
        g->expr_invert > 1U || g->last_preset >= FW_PRESET_COUNT || g->last_scene >= FW_NUM_SCENES) {
        return FW_STORE_BAD_ARG;
    }
    b[0] = g->last_preset;
    b[1] = g->last_scene;
    b[2] = g->expr_dest;
    b[3] = g->expr_invert;
    return rec_save(vm_slot(0U), vm_slot(1U), SECTOR, KIND_GLOB, 0U, b, FW_STORE_GLOB_BYTES);
}

FwStoreStatus fw_store_load_glob(FwGlobalConfig *out) {
    uint8_t b[FW_STORE_GLOB_BYTES];
    uint32_t n = 0U;
    FwStoreStatus st;
    if (out == (FwGlobalConfig *)0) {
        return FW_STORE_BAD_ARG;
    }
    fw_control_default_global(out);
    st = rec_load(vm_slot(0U), vm_slot(1U), SECTOR, KIND_GLOB, 0U, b, (uint32_t)sizeof(b), &n);
    if (st != FW_STORE_OK) {
        return st;
    }
    if (n != FW_STORE_GLOB_BYTES) {
        return FW_STORE_DEFAULTED;
    }
    {
        FwGlobalConfig g;
        g.last_preset = b[0];
        g.last_scene = b[1];
        g.expr_dest = b[2];
        g.expr_invert = b[3];
        if (g.expr_dest != (uint8_t)FW_EXPR_DEST_POST_VOLUME || g.expr_invert > 1U ||
            g.last_preset >= FW_PRESET_COUNT || g.last_scene >= FW_NUM_SCENES) {
            return FW_STORE_DEFAULTED;
        }
        *out = g;
    }
    return FW_STORE_OK;
}

static uint32_t preset_serialize(const FwPresetData *p, uint8_t *b) {
    uint32_t pos = 0U;
    uint32_t i;
    uint32_t sc;
    uint32_t s;
    uint32_t k;
    for (i = 0U; i < FW_PRESET_NAME_LEN; ++i) {
        b[pos++] = (uint8_t)p->name[i];
    }
    b[pos++] = p->active_scene;
    for (i = 0U; i < DSP_MAX_SLOTS; ++i) {
        b[pos++] = p->slot_type[i];
    }
    for (i = 0U; i < DSP_MAX_SLOTS; ++i) {
        b[pos++] = p->slot_lane[i];
    }
    for (sc = 0U; sc < FW_NUM_SCENES; ++sc) {
        for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
            b[pos++] = p->scenes[sc].bypassed[s] ? 1U : 0U;
            b[pos++] = p->scenes[sc].param_count[s];
            for (k = 0U; k < FW_MAX_SLOT_PARAMS; ++k) {
                wrf(&b[pos], p->scenes[sc].params[s][k]);
                pos += 4U;
            }
        }
    }
    return pos;
}

static bool preset_deserialize(const uint8_t *b, uint32_t n, FwPresetData *p) {
    uint32_t pos = 0U;
    uint32_t i;
    uint32_t sc;
    uint32_t s;
    uint32_t k;
    if (n != FW_STORE_PRESET_BYTES) {
        return false;
    }
    for (i = 0U; i < FW_PRESET_NAME_LEN; ++i) {
        uint8_t c = b[pos++];
        p->name[i] = (c >= 0x20U && c < 0x7FU) ? (char)c : '\0';
    }
    p->name[FW_PRESET_NAME_LEN - 1U] = '\0';
    p->active_scene = b[pos++];
    if (p->active_scene >= FW_NUM_SCENES) {
        return false;
    }
    for (i = 0U; i < DSP_MAX_SLOTS; ++i) {
        p->slot_type[i] = b[pos++];
        if (p->slot_type[i] > (uint8_t)DSP_SLOT_MERGE) {
            return false;
        }
    }
    for (i = 0U; i < DSP_MAX_SLOTS; ++i) {
        p->slot_lane[i] = b[pos++];
        if (p->slot_lane[i] > 2U) {
            return false;
        }
    }
    for (sc = 0U; sc < FW_NUM_SCENES; ++sc) {
        for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
            uint8_t byp = b[pos++];
            uint8_t cnt = b[pos++];
            if (byp > 1U || cnt > FW_MAX_SLOT_PARAMS) {
                return false;
            }
            p->scenes[sc].bypassed[s] = (byp != 0U);
            p->scenes[sc].param_count[s] = cnt;
            for (k = 0U; k < FW_MAX_SLOT_PARAMS; ++k) {
                float v = rdf(&b[pos]);
                pos += 4U;
                if (!f32_finite(v)) {
                    return false;
                }
                p->scenes[sc].params[s][k] = v;
            }
        }
    }
    return pos == FW_STORE_PRESET_BYTES;
}

void fw_store_default_preset(FwPresetData *out) {
    uint32_t i;
    uint32_t sc;
    uint32_t s;
    uint32_t k;
    if (out == (FwPresetData *)0) {
        return;
    }
    for (i = 0U; i < FW_PRESET_NAME_LEN; ++i) {
        out->name[i] = '\0';
    }
    out->active_scene = 0U;
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        out->slot_type[s] = (uint8_t)DSP_SLOT_EMPTY;
        out->slot_lane[s] = 0U;
    }
    for (sc = 0U; sc < FW_NUM_SCENES; ++sc) {
        for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
            out->scenes[sc].bypassed[s] = false;
            out->scenes[sc].param_count[s] = 0U;
            for (k = 0U; k < FW_MAX_SLOT_PARAMS; ++k) {
                out->scenes[sc].params[s][k] = 0.0f;
            }
        }
    }
}

FwStoreStatus fw_store_save_preset(uint8_t idx, const FwPresetData *p) {
    uint8_t b[FW_STORE_PRESET_BYTES];
    uint32_t n;
    uint32_t sc;
    uint32_t s;
    uint32_t k;
    if (p == (const FwPresetData *)0 || idx >= FW_PRESET_COUNT || p->active_scene >= FW_NUM_SCENES) {
        return FW_STORE_BAD_ARG;
    }
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        if (p->slot_type[s] > (uint8_t)DSP_SLOT_MERGE || p->slot_lane[s] > 2U) {
            return FW_STORE_BAD_ARG;
        }
    }
    for (sc = 0U; sc < FW_NUM_SCENES; ++sc) {
        for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
            if (p->scenes[sc].param_count[s] > FW_MAX_SLOT_PARAMS) {
                return FW_STORE_BAD_ARG;
            }
            for (k = 0U; k < FW_MAX_SLOT_PARAMS; ++k) {
                if (!f32_finite(p->scenes[sc].params[s][k])) {
                    return FW_STORE_BAD_ARG;
                }
            }
        }
    }
    n = preset_serialize(p, b);
    return rec_save(vm_slot(2U + 2U * (uint32_t)idx), vm_slot(3U + 2U * (uint32_t)idx), SECTOR,
                    KIND_PRESET, idx, b, n);
}

FwStoreStatus fw_store_load_preset(uint8_t idx, FwPresetData *out) {
    uint8_t b[FW_STORE_PRESET_BYTES];
    uint32_t n = 0U;
    FwStoreStatus st;
    if (out == (FwPresetData *)0 || idx >= FW_PRESET_COUNT) {
        return FW_STORE_BAD_ARG;
    }
    fw_store_default_preset(out);
    st = rec_load(vm_slot(2U + 2U * (uint32_t)idx), vm_slot(3U + 2U * (uint32_t)idx), SECTOR, KIND_PRESET,
                  idx, b, (uint32_t)sizeof(b), &n);
    if (st != FW_STORE_OK) {
        return st;
    }
    if (!preset_deserialize(b, n, out)) {
        fw_store_default_preset(out); /* registro com CRC ok mas conteudo invalido */
        return FW_STORE_DEFAULTED;
    }
    return FW_STORE_OK;
}

/* ---------------- USR: blobs NAM / IR ---------------- */

FwStoreStatus fw_store_save_blob(FwBlobKind kind, const uint8_t *data, uint32_t len) {
    if (kind == FW_BLOB_NAM) {
        if (len > (uint32_t)FW_STORE_NAM_MAX_BYTES) {
            return FW_STORE_BAD_ARG;
        }
        return rec_save(USR_NAM_A, USR_NAM_B, (uint32_t)NAM_SLOT_BYTES, (uint8_t)FW_BLOB_NAM, 0U, data, len);
    }
    if (kind == FW_BLOB_IR) {
        if (len > (uint32_t)FW_STORE_IR_MAX_BYTES) {
            return FW_STORE_BAD_ARG;
        }
        return rec_save(USR_IR_A, USR_IR_B, (uint32_t)IR_SLOT_BYTES, (uint8_t)FW_BLOB_IR, 0U, data, len);
    }
    return FW_STORE_BAD_ARG;
}

FwStoreStatus fw_store_load_blob(FwBlobKind kind, uint8_t *dst, uint32_t cap, uint32_t *out_len) {
    if (dst == (uint8_t *)0 || out_len == (uint32_t *)0) {
        return FW_STORE_BAD_ARG;
    }
    *out_len = 0U;
    if (kind == FW_BLOB_NAM) {
        return rec_load(USR_NAM_A, USR_NAM_B, (uint32_t)NAM_SLOT_BYTES, (uint8_t)FW_BLOB_NAM, 0U, dst, cap, out_len);
    }
    if (kind == FW_BLOB_IR) {
        return rec_load(USR_IR_A, USR_IR_B, (uint32_t)IR_SLOT_BYTES, (uint8_t)FW_BLOB_IR, 0U, dst, cap, out_len);
    }
    return FW_STORE_BAD_ARG;
}

/* ---------------- Conveniencias ---------------- */

FwStoreStatus fw_store_save_current_preset(uint8_t idx, const char *name) {
    FwPresetData p;
    uint32_t i = 0U;
    fw_control_capture_preset(&p);
    if (name != (const char *)0) {
        while (i < FW_PRESET_NAME_LEN - 1U && name[i] != '\0') {
            p.name[i] = name[i];
            ++i;
        }
    }
    return fw_store_save_preset(idx, &p);
}

FwStoreStatus fw_store_recall_preset(uint8_t idx) {
    FwPresetData p;
    FwStoreStatus st = fw_store_load_preset(idx, &p);
    if (st != FW_STORE_OK) {
        return st; /* estado vivo permanece inalterado (fallback seguro) */
    }
    return fw_control_apply_preset(&p) ? FW_STORE_OK : FW_STORE_DEFAULTED;
}

FwStoreStatus fw_store_save_current_global(void) {
    FwGlobalConfig g;
    fw_control_get_global(&g);
    return fw_store_save_glob(&g);
}

FwStoreStatus fw_store_restore_boot(void) {
    FwGlobalConfig g;
    FwStoreStatus st = fw_store_load_glob(&g);
    if (st != FW_STORE_OK) {
        return st;
    }
    (void)fw_control_apply_global(&g);
    if (fw_store_recall_preset(g.last_preset) == FW_STORE_OK) {
        (void)fw_control_select_scene(g.last_scene);
    }
    return FW_STORE_OK;
}
