#ifndef FW_CONFIG_H
#define FW_CONFIG_H

#include <stdint.h>

/*
 * Parametros factuais do hardware AC792N / WL83 consolidados em docs/HARDWARE.md.
 * Nenhum registrador, pino ou endereco de periferico nao comprovado e definido aqui.
 */
#define FW_SOC_NAME            "AC792N"
#define FW_SYS_CLK_HZ          360000000UL
#define FW_LSB_CLK_HZ          60000000UL
#define FW_SFC_CLK_HZ          96000000UL
#define FW_SDRAM_CLK_HZ        250000000UL

#define FW_SDRAM_BASE          0x18000000UL
#define FW_SDRAM_SIZE_BYTES    (8UL * 1024UL * 1024UL)
#define FW_APP_ENTRY_ADDR      0x18000120UL

#define FW_FLASH_SIZE_BYTES    (8UL * 1024UL * 1024UL)
#define FW_PRCT_PART_SIZE      0x00144000UL
#define FW_APP_AREA_OFFSET     0x00006120UL
#define FW_APP_MAX_BIN_BYTES   (FW_PRCT_PART_SIZE - FW_APP_AREA_OFFSET)

/*
 * Particoes de Flash SPI NOR usadas pela persistencia (docs/HARDWARE.md 1.2):
 * VM (variaveis/configuracoes) e USR (recursos do usuario). O tamanho de setor
 * de apagamento (4 KiB) e uma premissa de alinhamento: todas as particoes
 * documentadas sao multiplos de 4096 B. Nenhum comando/registrador do
 * controlador SFC e definido aqui; o acesso fisico entra via FwFlashOps.
 */
#define FW_VM_BASE_ADDR        0x00146000UL
#define FW_VM_SIZE_BYTES       344064UL
#define FW_USR_BASE_ADDR       0x00204000UL
#define FW_USR_SIZE_BYTES      2863104UL
#define FW_FLASH_SECTOR_BYTES  4096UL

#define FW_AUDIO_SAMPLE_RATE   48000U
#define FW_AUDIO_BLOCK_FRAMES  64U

typedef struct {
    uint32_t boot_magic;
    uint32_t sample_rate_hz;
    uint32_t block_frames;
    float    fpu_sanity;
} FwRuntimeInfo;

void fw_main(void);
const FwRuntimeInfo *fw_get_runtime_info(void);

#endif /* FW_CONFIG_H */
