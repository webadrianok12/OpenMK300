/*
 * Linker script inicial para AC792N (pi32v2) — FW-01
 *
 * Evidencias (docs/HARDWARE.md / isd_config.ini / app.bin):
 * - SDRAM DDR1 (8 MiB) mapeada em 0x18000000
 * - Ponto de entrada de app.bin: 0x18000120
 * - Particao PRCT na Flash: 0x144000 bytes (1,327,104 B)
 */

ENTRY(_start)

MEMORY
{
    SDRAM (rwx) : ORIGIN = 0x18000120, LENGTH = 0x007FFEDE
}

SECTIONS
{
    .text : ALIGN(4)
    {
        *(.text._start)
        *(.text*)
    } > SDRAM

    .rodata : ALIGN(4)
    {
        *(.rodata*)
    } > SDRAM

    .data : ALIGN(4)
    {
        __data_start = .;
        *(.data*)
        __data_end = .;
    } > SDRAM

    .bss (NOLOAD) : ALIGN(4)
    {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end = .;
    } > SDRAM

    __sdram_image_end = .;
}
