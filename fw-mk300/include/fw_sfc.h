#ifndef FW_SFC_H
#define FW_SFC_H

#include <stdbool.h>
#include <stdint.h>

#include "fw_config.h"
#include "fw_flash.h"

/*
 * Camada SFC / Flash SPI NOR para VM (0x146000) e USR (0x204000) — FW-07.
 *
 * Evidencias confirmadas em FW-06 (docs/FW_DRIVER_DISCOVERY.md):
 * - Alinhamento SPI NOR observado em usb_hid_ota.bin (ota_erase):
 *   pagina de 256 B (comando 0x81) e setor de 4096 B (comando 0x20).
 * - Particoes VM (344.064 B = 84 x 4096 B) e USR (2.863.104 B = 699 x 4096 B).
 * - Enderecos MMIO observados na regiao vm_sfc de app.bin: 0x00FE0200,
 *   0x00FE0224 e 0x00FE0404 (bitfields exatos ainda pendentes -> isolados
 *   em FwSfcBusOps sem inventar registradores).
 */
#define FW_SFC_PAGE_BYTES         256U
#define FW_SFC_SECTOR_BYTES       4096U
#define FW_SFC_CMD_PAGE_ERASE     0x81U
#define FW_SFC_CMD_SECTOR_ERASE   0x20U

#define FW_SFC_MMIO_BASE_0        0x00FE0200UL
#define FW_SFC_MMIO_AUX_0         0x00FE0224UL
#define FW_SFC_MMIO_BASE_1        0x00FE0404UL

#define FW_VM_SECTORS             (FW_VM_SIZE_BYTES / FW_SFC_SECTOR_BYTES)   /* 84 */
#define FW_USR_SECTORS            (FW_USR_SIZE_BYTES / FW_SFC_SECTOR_BYTES)  /* 699 */

typedef struct {
    void *ctx;
    uint32_t mmio_base; /* Referencia factual (ex.: FW_SFC_MMIO_BASE_0); 0 se simulado */
    bool (*read_bytes)(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len);
    bool (*page_program)(void *ctx, uint32_t addr, const uint8_t *src, uint32_t len);
    bool (*erase_cmd)(void *ctx, uint8_t cmd, uint32_t addr);
} FwSfcBusOps;

typedef struct {
    uint32_t reads;
    uint32_t pages_programmed;
    uint32_t page_erases_0x81;
    uint32_t sector_erases_0x20;
    uint32_t rejected_ops;
} FwSfcStats;

void fw_sfc_init(void);
void fw_sfc_register_bus(const FwSfcBusOps *ops);
bool fw_sfc_available(void);

bool fw_sfc_read(uint32_t addr, uint8_t *dst, uint32_t len);
/* Divide automaticamente em paginas de <= 256 B sem cruzar fronteira de pagina. */
bool fw_sfc_program(uint32_t addr, const uint8_t *src, uint32_t len);
/* Apaga usando 0x81 (256 B) ate alinhar em 4096 B e 0x20 (4096 B) nos setores inteiros. */
bool fw_sfc_erase_range(uint32_t addr, uint32_t len);

/* Adapta a camada SFC para FwFlashOps (usada por fw_flash / fw_store). */
void fw_sfc_as_flash_ops(FwFlashOps *out);
const FwSfcStats *fw_sfc_get_stats(void);

#endif /* FW_SFC_H */
