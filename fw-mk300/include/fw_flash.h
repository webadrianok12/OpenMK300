#ifndef FW_FLASH_H
#define FW_FLASH_H

#include <stdbool.h>
#include <stdint.h>

#include "fw_config.h"

/*
 * Camada abstrata de Flash (FW-04). Enderecos sao offsets absolutos na Flash SPI
 * NOR de 8 MiB (mesmo espaco de docs/HARDWARE.md 1.2). O backend fisico (driver
 * SFC) NAO existe ainda: sem evidencia de registradores/comandos, nada e inventado.
 * Enquanto nenhum backend for registrado, fw_flash_available() == false e toda a
 * persistencia cai em valores padrao seguros. Gravacao real exige confirmacao humana.
 */
typedef struct {
    void *ctx;
    bool (*read)(void *ctx, uint32_t addr, uint8_t *dst, uint32_t len);
    bool (*program)(void *ctx, uint32_t addr, const uint8_t *src, uint32_t len);
    bool (*erase_sector)(void *ctx, uint32_t sector_addr);
} FwFlashOps;

void fw_flash_register(const FwFlashOps *ops);
void fw_flash_unregister(void);
bool fw_flash_available(void);

/* Acesso restrito a VM e USR; qualquer outro endereco (ex.: PRCT/app) e rejeitado. */
bool fw_flash_region_allowed(uint32_t addr, uint32_t len);
bool fw_flash_read(uint32_t addr, uint8_t *dst, uint32_t len);
bool fw_flash_program(uint32_t addr, const uint8_t *src, uint32_t len);
bool fw_flash_erase(uint32_t addr, uint32_t len); /* alinhado a setor */

#endif /* FW_FLASH_H */
