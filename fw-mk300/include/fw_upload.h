#ifndef FW_UPLOAD_H
#define FW_UPLOAD_H

#include <stdbool.h>
#include <stdint.h>

#include "fw_sysex.h"

/*
 * Recebimento em blocos de .mknam (<= 64 KB) e IR (<= 2048 amostras f32 @ 48 kHz)
 * via META (0x30/0x31) + CHUNK (0x32/0x33):
 *   NAM META : [arch u8][weights u32le][total_bytes u32le][crc16 u16le opcional]
 *   IR  META : [rate u32le][samples u32le][total_bytes u32le][crc16 u16le opcional]
 *   CHUNK    : [index u16le][dados...]  (index sequencial a partir de 0)
 * O CRC-16/CCITT-FALSE opcional cobre o arquivo/dados inteiros. O conteudo NAM e o
 * formato .mknam de scripts/convert_nam.py (magic "MKNM"); IR e f32 little-endian.
 * Ao completar e validar, o modelo fica PENDENTE; fw_upload_apply_pending() (chamada
 * pelo laco de controle, nunca por process_block) o aplica ao slot e persiste.
 */
#define FW_UPLOAD_MAX_CHUNK_BYTES 256U
#define FW_UPLOAD_NAM_MAX_BYTES   65536UL
#define FW_UPLOAD_IR_MAX_SAMPLES  2048UL
#define FW_UPLOAD_IR_RATE_HZ      48000UL

typedef enum {
    FW_UPLOAD_ERR_NONE = 0,
    FW_UPLOAD_ERR_PAYLOAD = 1,   /* payload curto/malformado */
    FW_UPLOAD_ERR_LIMITS = 2,    /* tamanho/amostras/taxa/arch fora do limite */
    FW_UPLOAD_ERR_SEQUENCE = 3,  /* sem sessao ou chunk fora de ordem */
    FW_UPLOAD_ERR_CRC = 4,       /* CRC-16 do conteudo difere do META */
    FW_UPLOAD_ERR_BUSY = 5,      /* modelo anterior ainda pendente */
    FW_UPLOAD_ERR_NO_SLOT = 6,   /* nenhum slot AmpNAM/CabIR na cadeia */
    FW_UPLOAD_ERR_CONTENT = 7    /* conteudo invalido (header .mknam, NaN/Inf) */
} FwUploadErr;

typedef struct {
    uint32_t meta_ok;
    uint32_t chunks_ok;
    uint32_t rejected;
    uint32_t nam_applied;
    uint32_t ir_applied;
    uint32_t persist_ok;
    uint32_t persist_fail;
    uint8_t  last_err;
} FwUploadStats;

void fw_upload_init(void);
/* true => ACK; false => NACK com *err_code preenchido. */
bool fw_upload_handle(const FwSysExMessage *msg, uint8_t *err_code);
void fw_upload_apply_pending(void);
bool fw_upload_nam_pending(void);
bool fw_upload_ir_pending(void);
/* Restaura NAM/IR persistidos (se houver). Retorna quantos modelos foram aplicados. */
uint32_t fw_upload_restore_from_flash(void);
const FwUploadStats *fw_upload_get_stats(void);

#endif /* FW_UPLOAD_H */
