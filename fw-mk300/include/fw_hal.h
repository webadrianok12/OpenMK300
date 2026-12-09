#ifndef FW_HAL_H
#define FW_HAL_H

#include <stdbool.h>
#include <stdint.h>

#include "fw_config.h"

/*
 * Camada abstrata de inicializacao de hardware do AC792N (WL83) — Base para FW-06..FW-09.
 *
 * Regra anti-alucinacao (AGENTS.md / docs/HARDWARE.md §3):
 * - Nenhum registrador MMIO, pino GPIO/ADC ou comando SFC nao comprovado e definido aqui.
 * - Enquanto os drivers reais nao forem implementados com evidencia literal, todas as
 *   flags *_ready permanecem false e a gravacao em Flash permanece bloqueada (NO-GO).
 * - A regiao de boot oficial (0x000000..0x005FFF: uboot.boot, isd_config.ini, cfg_tool.bin)
 *   e protegida por invariante arquitetural em qualquer operacao de atualizacao.
 */
#define FW_BOOT_PROTECTED_BASE 0x000000UL
#define FW_BOOT_PROTECTED_SIZE 0x006000UL
#define FW_APP_AREA_HEAD_OFF   0x006000UL

typedef struct {
    void *ctx;
    bool (*init_clocks_sdram)(void *ctx); /* SYS_CLK=360MHz, DDR1 8MiB @ 250MHz */
    bool (*init_audio_48k)(void *ctx);    /* ALNK / ADC / DAC @ 48000 Hz, blocos 32/64 */
    bool (*init_usb_midi)(void *ctx);     /* Sinco-Midi -> FwTransportOps */
    bool (*init_flash_sfc)(void *ctx);    /* SFC @ 96MHz -> FwFlashOps (VM/USR) */
} FwHalOps;

typedef struct {
    bool clocks_sdram_ready;
    bool audio_hw_ready;
    bool usb_midi_hw_ready;
    bool flash_sfc_ready;
    bool boot_area_protected;
    bool flash_write_blocked;
} FwHalStatus;

typedef struct {
    uint32_t sys_clk_hz;
    uint32_t lsb_clk_hz;
    uint32_t sfc_clk_hz;
    uint32_t sdram_clk_hz;
    uint32_t sdram_base;
    uint32_t sdram_size_bytes;
    uint32_t app_entry_addr;
} FwBootClockSdramInfo;

void fw_hal_init(void);
void fw_hal_register(const FwHalOps *ops);
const FwHalStatus *fw_hal_get_status(void);
const FwBootClockSdramInfo *fw_hal_get_boot_clocks(void);
/* Apenas para testes unitarios/simulacao; em runtime permanece bloqueado (true). */
void fw_hal_set_flash_write_blocked(bool blocked);

/*
 * Verifica se um intervalo [addr, addr+len) pode receber escrita de persistencia:
 * exige desbloqueio explicito, nunca sobrepoe 0x0000..0x5FFF e respeita VM/USR.
 */
bool fw_hal_flash_write_allowed(uint32_t addr, uint32_t len);

#endif /* FW_HAL_H */
