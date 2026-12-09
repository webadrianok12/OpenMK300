#include "fw_upload.h"

#include "fw_audio.h"
#include "fw_flash.h"
#include "fw_store.h"
#include "dsp_amp_nam.h"
#include "dsp_cab_ir.h"

#define MKNAM_MAGIC0 'M'
#define MKNAM_MAGIC1 'K'
#define MKNAM_MAGIC2 'N'
#define MKNAM_MAGIC3 'M'
#define MKNAM_FIXED_HDR 32U

typedef enum { SES_NONE = 0, SES_NAM = 1, SES_IR = 2 } SesKind;

typedef struct {
    SesKind  kind;
    uint32_t total;
    uint32_t received;
    uint16_t next_idx;
    uint16_t crc;
    bool     has_crc;
    uint16_t expect_crc;
    uint32_t meta_count; /* NAM: pesos; IR: amostras */
    uint8_t  meta_arch;
} Session;

typedef struct {
    uint32_t arch;
    uint32_t layers;
    uint32_t ch;
    uint32_t kernel;
    uint32_t gated;
    uint32_t dil[DSP_NAM_WN_MAX_LAYERS];
    uint32_t nweights;
    uint32_t weights_off;
} NamInfo;

static Session g_ses;
static FwUploadStats g_stats;

static uint8_t g_nam_buf[FW_UPLOAD_NAM_MAX_BYTES];
static uint32_t g_nam_len;
static bool g_nam_pending;
static bool g_nam_persist;

static uint8_t g_ir_buf[FW_UPLOAD_IR_MAX_SAMPLES * 4UL];
static uint32_t g_ir_len;
static bool g_ir_pending;
static bool g_ir_persist;

static dsp_nam_model_t g_model;
static float g_ir_f32[FW_UPLOAD_IR_MAX_SAMPLES];

static uint32_t rd32(const uint8_t *p) {
    return ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static float rdf(const uint8_t *p) {
    union { uint32_t u; float f; } c;
    c.u = rd32(p);
    return c.f;
}

static bool f32_finite(float v) {
    union { uint32_t u; float f; } c;
    c.f = v;
    return ((c.u >> 23) & 0xFFU) != 0xFFU;
}

static bool fail(uint8_t *err, FwUploadErr code) {
    *err = (uint8_t)code;
    g_stats.last_err = (uint8_t)code;
    g_stats.rejected++;
    return false;
}

void fw_upload_init(void) {
    g_ses.kind = SES_NONE;
    g_nam_len = 0U;
    g_ir_len = 0U;
    g_nam_pending = false;
    g_ir_pending = false;
    g_nam_persist = false;
    g_ir_persist = false;
    g_stats.meta_ok = 0U;
    g_stats.chunks_ok = 0U;
    g_stats.rejected = 0U;
    g_stats.nam_applied = 0U;
    g_stats.ir_applied = 0U;
    g_stats.persist_ok = 0U;
    g_stats.persist_fail = 0U;
    g_stats.last_err = 0U;
}

/* Valida .mknam; espelha os limites de dsp_amp_nam_load_model. */
static bool nam_parse(const uint8_t *b, uint32_t len, NamInfo *info) {
    uint32_t pos = MKNAM_FIXED_HDR;
    uint32_t i;
    if (len < MKNAM_FIXED_HDR || len > FW_UPLOAD_NAM_MAX_BYTES) {
        return false;
    }
    if (b[0] != (uint8_t)MKNAM_MAGIC0 || b[1] != (uint8_t)MKNAM_MAGIC1 || b[2] != (uint8_t)MKNAM_MAGIC2 ||
        b[3] != (uint8_t)MKNAM_MAGIC3 || rd32(&b[4]) != 1U || rd32(&b[12]) != FW_UPLOAD_IR_RATE_HZ) {
        return false;
    }
    info->arch = rd32(&b[8]);
    info->layers = rd32(&b[16]);
    info->ch = rd32(&b[20]);
    info->kernel = rd32(&b[24]);
    info->nweights = rd32(&b[28]);
    info->gated = 0U;
    if (info->nweights == 0U || info->nweights > DSP_NAM_MAX_WEIGHTS) {
        return false;
    }
    if (info->arch == (uint32_t)DSP_NAM_ARCH_WAVENET) {
        if (info->layers == 0U || info->layers > DSP_NAM_WN_MAX_LAYERS || info->ch == 0U ||
            info->ch > DSP_NAM_WN_MAX_CHANNELS || info->kernel == 0U || info->kernel > DSP_NAM_WN_MAX_KERNEL) {
            return false;
        }
        if (len < pos + 4U + 4U * info->layers) {
            return false;
        }
        info->gated = rd32(&b[pos]);
        if (info->gated > 1U) {
            return false;
        }
        pos += 4U;
        for (i = 0U; i < info->layers; ++i) {
            info->dil[i] = rd32(&b[pos]);
            pos += 4U;
            if (info->dil[i] == 0U || info->dil[i] * (info->kernel - 1U) >= DSP_NAM_WN_RING_LEN) {
                return false;
            }
        }
    } else if (info->arch == (uint32_t)DSP_NAM_ARCH_LSTM) {
        if (info->layers == 0U || info->layers > DSP_NAM_LSTM_MAX_LAYERS || info->ch == 0U ||
            info->ch > DSP_NAM_LSTM_MAX_HIDDEN) {
            return false;
        }
    } else {
        return false;
    }
    if ((uint64_t)pos + 4ULL * (uint64_t)info->nweights != (uint64_t)len) {
        return false;
    }
    info->weights_off = pos;
    for (i = 0U; i < info->nweights; ++i) {
        if (!f32_finite(rdf(&b[pos + 4U * i]))) {
            return false;
        }
    }
    return true;
}

static bool ir_validate(const uint8_t *b, uint32_t samples) {
    uint32_t i;
    for (i = 0U; i < samples; ++i) {
        if (!f32_finite(rdf(&b[4U * i]))) {
            return false;
        }
    }
    return true;
}

static DspSlot *find_slot(DspSlotType t) {
    DspChain *chain = fw_audio_get_chain();
    uint32_t s;
    for (s = 0U; s < DSP_MAX_SLOTS; ++s) {
        if (chain->slots[s].type == t) {
            return &chain->slots[s];
        }
    }
    return (DspSlot *)0;
}

static bool handle_meta(const FwSysExMessage *msg, bool is_nam, uint8_t *err) {
    const uint8_t *p = msg->payload;
    uint32_t need = is_nam ? 9U : 12U;
    uint32_t total;
    uint32_t count;
    Session s;

    if (msg->payload_len != need && msg->payload_len != need + 2U) {
        return fail(err, FW_UPLOAD_ERR_PAYLOAD);
    }
    if ((is_nam && g_nam_pending) || (!is_nam && g_ir_pending)) {
        return fail(err, FW_UPLOAD_ERR_BUSY);
    }
    s.kind = is_nam ? SES_NAM : SES_IR;
    s.received = 0U;
    s.next_idx = 0U;
    s.crc = 0xFFFFU;
    s.has_crc = (msg->payload_len == need + 2U);
    s.expect_crc = s.has_crc ? (uint16_t)((uint16_t)p[need] | ((uint16_t)p[need + 1U] << 8)) : 0U;
    s.meta_arch = 0U;

    if (is_nam) {
        s.meta_arch = p[0];
        count = rd32(&p[1]);
        total = rd32(&p[5]);
        if ((s.meta_arch != (uint8_t)DSP_NAM_ARCH_WAVENET && s.meta_arch != (uint8_t)DSP_NAM_ARCH_LSTM) ||
            count == 0U || count > DSP_NAM_MAX_WEIGHTS || total < MKNAM_FIXED_HDR ||
            total > FW_UPLOAD_NAM_MAX_BYTES) {
            return fail(err, FW_UPLOAD_ERR_LIMITS);
        }
    } else {
        count = rd32(&p[4]);
        total = rd32(&p[8]);
        if (rd32(&p[0]) != FW_UPLOAD_IR_RATE_HZ || count == 0U || count > FW_UPLOAD_IR_MAX_SAMPLES ||
            total != count * 4U) {
            return fail(err, FW_UPLOAD_ERR_LIMITS);
        }
    }
    s.total = total;
    s.meta_count = count;
    g_ses = s; /* nova META substitui sessao em andamento (retomada limpa) */
    g_stats.meta_ok++;
    return true;
}

static bool finish_session(uint8_t *err) {
    Session *s = &g_ses;
    bool is_nam = (s->kind == SES_NAM);
    const uint8_t *buf = is_nam ? g_nam_buf : g_ir_buf;

    if (s->has_crc && s->crc != s->expect_crc) {
        s->kind = SES_NONE;
        return fail(err, FW_UPLOAD_ERR_CRC);
    }
    if (is_nam) {
        NamInfo info;
        if (!nam_parse(buf, s->total, &info) || info.arch != (uint32_t)s->meta_arch ||
            info.nweights != s->meta_count) {
            s->kind = SES_NONE;
            return fail(err, FW_UPLOAD_ERR_CONTENT);
        }
        if (find_slot(DSP_SLOT_AMP_NAM) == (DspSlot *)0) {
            s->kind = SES_NONE;
            return fail(err, FW_UPLOAD_ERR_NO_SLOT);
        }
        g_nam_len = s->total;
        g_nam_persist = true;
        g_nam_pending = true;
    } else {
        if (!ir_validate(buf, s->meta_count)) {
            s->kind = SES_NONE;
            return fail(err, FW_UPLOAD_ERR_CONTENT);
        }
        if (find_slot(DSP_SLOT_CAB_IR) == (DspSlot *)0) {
            s->kind = SES_NONE;
            return fail(err, FW_UPLOAD_ERR_NO_SLOT);
        }
        g_ir_len = s->total;
        g_ir_persist = true;
        g_ir_pending = true;
    }
    s->kind = SES_NONE;
    return true;
}

static bool handle_chunk(const FwSysExMessage *msg, bool is_nam, uint8_t *err) {
    Session *s = &g_ses;
    uint16_t idx;
    uint32_t dlen;
    uint8_t *buf = is_nam ? g_nam_buf : g_ir_buf;

    if (s->kind != (is_nam ? SES_NAM : SES_IR)) {
        return fail(err, FW_UPLOAD_ERR_SEQUENCE);
    }
    if (msg->payload_len < 3U) {
        return fail(err, FW_UPLOAD_ERR_PAYLOAD);
    }
    idx = (uint16_t)((uint16_t)msg->payload[0] | ((uint16_t)msg->payload[1] << 8));
    dlen = (uint32_t)msg->payload_len - 2U;
    if (dlen > FW_UPLOAD_MAX_CHUNK_BYTES) {
        return fail(err, FW_UPLOAD_ERR_LIMITS);
    }
    if (s->next_idx > 0U && idx == (uint16_t)(s->next_idx - 1U)) {
        g_stats.chunks_ok++; /* retransmissao apos ACK perdido: idempotente */
        return true;
    }
    if (idx != s->next_idx) {
        return fail(err, FW_UPLOAD_ERR_SEQUENCE);
    }
    if (dlen > s->total - s->received) {
        s->kind = SES_NONE;
        return fail(err, FW_UPLOAD_ERR_LIMITS);
    }
    {
        uint32_t i;
        for (i = 0U; i < dlen; ++i) {
            buf[s->received + i] = msg->payload[2U + i];
        }
    }
    s->crc = fw_crc16_ccitt_false_update(s->crc, &msg->payload[2], dlen);
    s->received += dlen;
    s->next_idx++;
    g_stats.chunks_ok++;
    if (s->received == s->total) {
        return finish_session(err);
    }
    return true;
}

bool fw_upload_handle(const FwSysExMessage *msg, uint8_t *err_code) {
    uint8_t dummy = 0U;
    uint8_t *err = (err_code != (uint8_t *)0) ? err_code : &dummy;
    *err = 0U;
    if (msg == (const FwSysExMessage *)0) {
        return fail(err, FW_UPLOAD_ERR_PAYLOAD);
    }
    switch (msg->msg_type) {
        case FW_MSG_NAM_UPLOAD_META:  return handle_meta(msg, true, err);
        case FW_MSG_IR_UPLOAD_META:   return handle_meta(msg, false, err);
        case FW_MSG_NAM_UPLOAD_CHUNK: return handle_chunk(msg, true, err);
        case FW_MSG_IR_UPLOAD_CHUNK:  return handle_chunk(msg, false, err);
        default:                      return fail(err, FW_UPLOAD_ERR_PAYLOAD);
    }
}

static void note_persist(FwStoreStatus st) {
    if (st == FW_STORE_OK) {
        g_stats.persist_ok++;
    } else {
        g_stats.persist_fail++; /* inclui NO_FLASH: modelo segue ativo em RAM */
    }
}

void fw_upload_apply_pending(void) {
    if (g_nam_pending) {
        DspSlot *slot = find_slot(DSP_SLOT_AMP_NAM);
        NamInfo info;
        g_nam_pending = false;
        if (slot != (DspSlot *)0 && nam_parse(g_nam_buf, g_nam_len, &info)) {
            uint32_t i;
            bool was_bypassed = slot->bypassed;
            g_model.arch = (DspNamArch)info.arch;
            g_model.num_layers = info.layers;
            g_model.channels_or_hidden = info.ch;
            g_model.kernel_size = info.kernel;
            g_model.gated = info.gated;
            g_model.num_weights = info.nweights;
            for (i = 0U; i < DSP_NAM_WN_MAX_LAYERS; ++i) {
                g_model.dilations[i] = (i < info.layers && info.arch == (uint32_t)DSP_NAM_ARCH_WAVENET) ? info.dil[i] : 1U;
            }
            for (i = 0U; i < info.nweights; ++i) {
                g_model.weights[i] = rdf(&g_nam_buf[info.weights_off + 4U * i]);
            }
            slot->bypassed = true; /* troca entre blocos: sem estado parcial no audio */
            if (dsp_amp_nam_load_model(&slot->params.amp_nam, &g_model)) {
                g_stats.nam_applied++;
                if (g_nam_persist) {
                    note_persist(fw_store_save_blob(FW_BLOB_NAM, g_nam_buf, g_nam_len));
                }
            } else {
                g_stats.rejected++;
                g_stats.last_err = (uint8_t)FW_UPLOAD_ERR_CONTENT;
            }
            slot->bypassed = was_bypassed;
        }
    }
    if (g_ir_pending) {
        DspSlot *slot = find_slot(DSP_SLOT_CAB_IR);
        g_ir_pending = false;
        if (slot != (DspSlot *)0 && ir_validate(g_ir_buf, g_ir_len / 4U)) {
            uint32_t i;
            uint32_t n = g_ir_len / 4U;
            bool was_bypassed = slot->bypassed;
            for (i = 0U; i < n; ++i) {
                g_ir_f32[i] = rdf(&g_ir_buf[4U * i]);
            }
            slot->bypassed = true;
            dsp_cab_ir_load(&slot->params.cab_ir, g_ir_f32, n);
            slot->bypassed = was_bypassed;
            g_stats.ir_applied++;
            if (g_ir_persist) {
                note_persist(fw_store_save_blob(FW_BLOB_IR, g_ir_buf, g_ir_len));
            }
        }
    }
}

bool fw_upload_nam_pending(void) {
    return g_nam_pending;
}

bool fw_upload_ir_pending(void) {
    return g_ir_pending;
}

uint32_t fw_upload_restore_from_flash(void) {
    uint32_t applied = 0U;
    uint32_t n = 0U;
    uint32_t before;
    if (g_nam_pending || g_ir_pending || g_ses.kind != SES_NONE) {
        return 0U;
    }
    if (fw_store_load_blob(FW_BLOB_NAM, g_nam_buf, (uint32_t)sizeof(g_nam_buf), &n) == FW_STORE_OK) {
        NamInfo info;
        if (nam_parse(g_nam_buf, n, &info)) {
            before = g_stats.nam_applied;
            g_nam_len = n;
            g_nam_persist = false;
            g_nam_pending = true;
            fw_upload_apply_pending();
            applied += g_stats.nam_applied - before;
        }
    }
    if (fw_store_load_blob(FW_BLOB_IR, g_ir_buf, (uint32_t)sizeof(g_ir_buf), &n) == FW_STORE_OK &&
        n >= 4U && (n % 4U) == 0U) {
        before = g_stats.ir_applied;
        g_ir_len = n;
        g_ir_persist = false;
        g_ir_pending = true;
        fw_upload_apply_pending();
        applied += g_stats.ir_applied - before;
    }
    return applied;
}

const FwUploadStats *fw_upload_get_stats(void) {
    return &g_stats;
}
