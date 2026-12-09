#ifndef FW_STORE_H
#define FW_STORE_H

#include <stdbool.h>
#include <stdint.h>

#include "fw_control.h"
#include "fw_flash.h"

/*
 * Persistencia (FW-04) sobre fw_flash. Cada registro tem cabecalho de 20 B
 * (magic, tipo, versao, indice, seq, tamanho, CRC-16/CCITT-FALSE) e e gravado em
 * dois slots A/B alternados: apaga o slot inativo, grava payload, grava cabecalho
 * por ultimo e confere por releitura. Queda de energia deixa o slot anterior valido.
 *
 * Mapa:
 *   VM : setores 0/1 = GLOB (A/B); preset p = setores 2+2p / 3+2p (p < 8)
 *   USR: NAM A/B (17 setores cada) em +0 e +69632; IR A/B (3 setores cada)
 *        em +139264 e +151552
 */
#define FW_STORE_HDR_BYTES      20U
#define FW_STORE_MAGIC          0x54534B4DUL /* "MKST" little-endian */
#define FW_STORE_VERSION        1U

#define FW_STORE_NAM_MAX_BYTES  65536UL /* .mknam <= 64 KB */
#define FW_STORE_IR_MAX_BYTES   8192UL  /* 2048 amostras f32 */

#define FW_STORE_PRESET_BYTES   2225U
#define FW_STORE_GLOB_BYTES     4U

typedef enum {
    FW_STORE_OK = 0,
    FW_STORE_DEFAULTED,  /* nenhum registro valido: padrao seguro aplicado */
    FW_STORE_NO_FLASH,
    FW_STORE_IO_ERROR,
    FW_STORE_BAD_ARG
} FwStoreStatus;

typedef enum {
    FW_BLOB_NAM = 3,
    FW_BLOB_IR = 4
} FwBlobKind;

void fw_store_default_preset(FwPresetData *out);

FwStoreStatus fw_store_save_glob(const FwGlobalConfig *g);
FwStoreStatus fw_store_load_glob(FwGlobalConfig *out);

FwStoreStatus fw_store_save_preset(uint8_t idx, const FwPresetData *p);
FwStoreStatus fw_store_load_preset(uint8_t idx, FwPresetData *out);

FwStoreStatus fw_store_save_blob(FwBlobKind kind, const uint8_t *data, uint32_t len);
FwStoreStatus fw_store_load_blob(FwBlobKind kind, uint8_t *dst, uint32_t cap, uint32_t *out_len);

/* Conveniencias sobre o estado vivo de fw_control. */
FwStoreStatus fw_store_save_current_preset(uint8_t idx, const char *name);
FwStoreStatus fw_store_recall_preset(uint8_t idx);
FwStoreStatus fw_store_save_current_global(void);
/* Boot: carrega GLOB (ou padrao), aplica; carrega preset last_preset se valido. */
FwStoreStatus fw_store_restore_boot(void);

#endif /* FW_STORE_H */
