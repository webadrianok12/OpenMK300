# Skill: fw-triage (Análise Read-Only de Firmware `.fwsc`)

## Quando usar
Ao executar `HW-01` ou analisar qualquer arquivo de atualização `.fwsc` / `.bin` da M-VAVE.

## Regras estritas
- Operação **100% read-only**. Nunca invoque ferramentas de gravação USB/serial.
- Reporte apenas evidências literais com offsets em hexadecimal. Não especule o chip sem prova.

## Procedimento
1. Liste os arquivos em `firmware_dump/` e calcule `sha256sum` e tamanho em bytes.
2. Escreva ou execute um script Python curto em `scripts/triage_fwsc.py` que:
   - Imprime o hexdump dos primeiros 512 bytes e últimos 128 bytes.
   - Calcula entropia de Shannon em blocos de 4096 bytes e resume faixas (min, média, max e blocos < 7.0 vs > 7.8).
   - Busca strings ASCII (min 5 chars) e UTF-16LE relevantes (`AC79`, `WL82`, `JL`, `pi32`, `FreeRTOS`, `STM32`, `M-VAVE`, `MK-300`, `NAM`, `OCTAVE`, `COMP`, `GATE`).
   - Procura assinaturas mágicas conhecidas (`7f 45 4c 46` ELF, `1f 8b` gzip, `50 4b 03 04` zip, `5d 00 00` lzma, headers JieLi).
3. Se `binwalk` estiver instalado, rode `binwalk <arquivo>` e anexe o resumo.
4. Salve o resultado consolidado em `docs/FW_TRIAGE_REPORT.md` e sinalize parada no portão `[HITL]` (`HW-02`).
