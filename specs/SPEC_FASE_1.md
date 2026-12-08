# SPEC_FASE_1 — Triagem de Firmware (`.fwsc`) e Hardware da MK-300

## Objetivo
Identificar arquitetura do SoC, formato de empacotamento `.fwsc`, presença de criptografia/assinatura e viabilidade de firmware custom **sem tocar na pedaleira**.

## Entrada
- Arquivo `.fwsc` oficial da M-VAVE MK-300 colocado em `firmware_dump/`.

## Passos Autônomos (`HW-01`)
1. Calcular hash SHA-256 e tamanho exato de cada `.fwsc` em `firmware_dump/`.
2. Extrair hexdump dos primeiros 512 bytes (`xxd -l 512`) e dos últimos 128 bytes (busca por magic bytes, CRC, tabela de seções).
3. Calcular entropia de Shannon em janelas de 4 KB (entropia > 7.8 sugere criptografia ou compressão forte; < 7.0 sugere código/dados em claro).
4. Extrair strings ASCII e UTF-16LE buscando assinaturas conhecidas:
   - Família JieLi: `AC79`, `WL82`, `JL`, `pi32`, `FreeRTOS`, `uC/OS`, `sdk`, `M-VAVE`, `MK-300`
   - Família ARM/Outros: `STM32`, `Cortex`, `NXP`, `ESP32`, `SHARC`, `DSP`
   - Tabelas de nomes de efeitos/presets/menu (evidência de payload em claro).
5. Comparar a estrutura do cabeçalho com o formato `.fwsc` conhecido da família JieLi AC79 (Tank-G / Black Box / FM1).
6. Gerar `docs/FW_TRIAGE_REPORT.md` com:
   - Fatos comprovados (citando offsets literais)
   - Tabela de entropia por região
   - Veredito preliminar (Payload em claro vs. Comprimido/Criptografado)
   - Lista exata de CIs a fotografar na PCB para `HW-02` (SoC principal, Flash SPI 8-pinos, PSRAM/SDRAM, Codec de áudio, Driver LCD 3.5").

## Critério de Pronto (`HW-01`)
- `docs/FW_TRIAGE_REPORT.md` criado e preenchido exclusivamente com evidências reais.
- **PARAR NO PORTÃO `[HITL]` (`HW-02`)** aguardando foto da PCB e aprovação humana.
