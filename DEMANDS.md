# DEMANDS.md — Fila de Execução

Legenda: `[ ]` Pendente | `[~]` Em andamento | `[x]` Concluída | `[!]` Bloqueada | `[HITL]` Parar para validação humana ao concluir

## Fase 1 — Descoberta de Hardware (Trilha B)
- [x] `HW-01` Criar/executar script de triagem `.fwsc` sobre o firmware oficial em `firmware_dump/` e gerar `docs/FW_TRIAGE_REPORT.md` (Spec: `specs/SPEC_FASE_1.md` | Skill: `skills/fw-triage/SKILL.md`)
- [x] `HW-01b` Análise estrutural e desempacotamento 100% *read-only* do container `JLUFW` em `firmware_dump/MK300.fwsc` (`scripts/unpack_jlufw.py` + `docs/FW_STRUCTURE_REPORT.md`)
- [x] `HW-01c` Análise estática *read-only* de arquitetura/ISA, drivers e caminhos SDK em `app.bin` e `usb_hid_ota.bin` (`scripts/inspect_appbin.py` + `docs/APPBIN_HARDWARE_CLUES.md`)
- [x] `HW-01d` Validação da toolchain `pi32v2` (Linux x86-64), disassembly de `app.bin`/`usb_hid_ota.bin` e smoke test C99 `f32` com FPU em hardware (`docs/TOOLCHAIN_REPORT.md`)
- [x] `HW-02` Consolidar `docs/HARDWARE.md` sem abrir a PCB física (evidências de firmware/toolchain + lacunas explícitas) e decisão Go/No-Go da toolchain (`pi32v2 -mcpu=r3` C99 freestanding)

## Fase 2 — Motor DSP Livre em C99 `pi32v2`-ready no PC (Trilha A)
- [x] `DSP-01` Bootstrap C99 freestanding (`core-dsp/` + `pc-harness/` CLI WAV) + passar `./scripts/verify.sh DSP-01` (Spec: `specs/SPEC_FASE_2.md`)
- [x] `DSP-02` Motor de cadeia livre com 16 slots + split paralelo A/B com mix dry/wet e inversão de fase + passar `./scripts/verify.sh DSP-02`
- [x] `DSP-03` Bloco `NoiseGate` com histerese (open/close threshold), hold e rampa anti-click + passar `./scripts/verify.sh DSP-03`
- [x] `DSP-04` Bloco `Compressor` óptico/VCA otimizado para graves (com sidechain HPF opcional para preservar subgrave) + passar `./scripts/verify.sh DSP-04`
- [x] `DSP-05` **[HITL]** Bloco `SubOctaver` estilo analógico (OC-2 / MXR) validado em `./scripts/verify.sh DSP-05` + pronto para escuta humana
- [x] `DSP-06` **[HITL]** Bloco `PitchShifter` monofônico (YIN + PSOLA) para oitava acima (+12) e drop tuning (-1 a -5 semitons) + passar `./scripts/verify.sh DSP-06`
- [x] `DSP-07` **[HITL]** Bloco `BassSynth` monofônico (oscilador Saw/Square PolyBLEP + Sub -1 + filtro Ladder ressonante controlado por envelope)
- [x] `DSP-08` Bloco `CabIR` (convolução particionada de IR 48 kHz em `f32` usando KissFFT em C puro com buffers estáticos, zero `malloc`, para arquivos `.wav` de gabinetes do Tone3000 de 1024 a 2048 amostras)
- [x] `DSP-09` **[HITL]** Bloco `AmpNAM` (inferência `.nam` Lite / Feather / Nano do Tone3000 em kernel C99 puro, `f32`, zero `malloc`, zero `Eigen`, compatível com WaveNet / LSTM Lite/Nano, carregando pesos convertidos em array/binário compacto para teste no `pc-harness`)
- [x] `DSP-10` Bloco `Tuner` (afinador cromático de alta precisão para contrabaixo usando YIN / MPM em C99 puro, faixa 28 Hz a 1000 Hz, precisão < ±1 cent no E1 41.2 Hz e B0 30.8 Hz, retorno de nota + desvio em *cents* + confiança, modo `Mute / Bypass` e calibração `A4` 432..445 Hz)
- [x] `DSP-11` Modo live em tempo real no `pc-harness` (48 kHz / 64 samples) com seleção de cadeia (`Gate -> Comp -> SubOctaver`) e troca de parâmetros via terminal
- [~] `UI-01` **[HITL]** Especificação (`docs/UI_ANAGRAM.md`) e base C99 *freestanding* da UI minimalista estilo **Anagram** (`fw-mk300/include/fw_ui.h`, `fw-mk300/src/fw_ui.c`): tema escuro de alto contraste, apenas blocos presentes na cadeia (incluindo divisão `A/B`), estado ativo vs. bypass, Preset + Cena (`1`..`4`), zero indicador de volume na tela, `TUNER_TELEMETRY` sob demanda e backend `FwUiDisplayOps`/`FwUiInputEvent` desacoplado sem pinos/controlador LCD não confirmados (aguardando validação `[HITL]` / confirmação física)
- [x] `UI-02` Prévia visual e simulador interativo da UI minimalista estilo **Anagram** no `web-editor/` (`src/model/anagramUiModel.ts`, `src/ui/anagramPreview.ts`, `tests/ui02_anagram_preview.test.ts`): apenas blocos presentes na cadeia (com/sem `A/B`), alternância Ativo/Bypass, Cenas `1`..`4`, exemplos de cadeia, Afinador sob demanda e zero indicador de volume na tela
- [x] `UI-02b` Redesign visual fiel ao estilo **Darkglass Anagram** (`web-editor/` + alinhamento `docs/UI_ANAGRAM.md` e `fw-mk300/src/fw_ui.c`): fluxo de sinal real com bifurcação `A/B` entre linhas conectoras (omitindo `SPLIT`/`MERGE`/`TUNER` da cadeia principal), cards minimalistas com ícones vetoriais e LED/borda ativa sem texto `ON`/`BYP`, cabeçalho Preset + `S1..S4` e moldura `480×320` com controles alinhados abaixo da tela (zero volume)
- [x] `UI-02c` Reutilização dos pedais/blocos SVG reais do editor web (`renderPedalSvg` de `pedalArtwork.ts`) na prévia estilo Anagram e remoção da barra de rolagem horizontal inferior (`overflow: hidden` dentro da moldura `480×320`)
- [x] `UI-02d` Organização da cadeia em 2 linhas na prévia estilo Anagram (`splitBlocksIntoTwoRows` + conector contínuo entre linhas) com pedais, `AMP NAM` e `CAB` maiores e mais legíveis, mantendo bifurcação `A/B`, Preset + `S1..S4`, afinador sob demanda e zero indicador de volume/rolagem
- [x] `UI-02e` Janela adaptativa para 4 footswitches (`FS1`/`FS4` navegam janelas, `FS2`/`FS3` alternam Active/Bypass dos blocos em foco) e enquadramento por largura/tipo (`pair` de 2 compactos, `single-wide` para `Bass Synth`, `amp-cab-stack` para `AMP` em cima + `CAB` embaixo) em `web-editor/` + `docs/UI_ANAGRAM.md`
- [x] `UI-02f` Exibição pareada do `Split A/B` (trilha A em cima, trilha B embaixo, incluindo linha limpa `Direct A`/`Direct B` quando vazia) com capacidade adaptativa de `1+1` até o máximo de `4+4` blocos por janela na prévia Anagram (`web-editor/` + `docs/UI_ANAGRAM.md`)
- [x] `UI-02g` Acesso direto ao **Tuner** pelo cabeçalho da tela simulada (`TUNER` ao lado de `S1..S4`) e por **hold** (450 ms) no footswitch `FS4`, com visualização dedicada `480×320` (nota, desvio em cents `-50c..+50c`, status `IN TUNE`/`FLAT`/`SHARP`, seletor de amostra e botão `Back to Chain`, zero volume)

## Fase 2.5 — Editor Web (Substituto do M-EFCS)
- [x] `WEB-01` Bootstrap `web-editor/` + protocolo binário/SysEx 7-bit com CRC-16 + `MockTransport` (Spec: `specs/SPEC_WEB_EDITOR.md`)
- [x] `WEB-02` **[HITL]** Interface de Cadeia Livre (16 slots + drag-and-drop + Split Paralelo A/B + 4 Cenas + Zoom do Pedal + aba `GLOB`) rodando no navegador
- [x] `WEB-03` Gerenciador de upload `.nam` / IR `.wav` (com validação/resample 48 kHz no browser), export/import JSON e adaptadores `WebMidiTransport` / `WebSerialTransport`

## Fase 3 — Firmware Customizado MK-300 (`fw-mk300/`)
> **Regra de Segurança:** Nenhuma demanda abaixo autoriza gravação/flash na pedaleira física sem confirmação humana explícita (`AGENTS.md`).
- [x] `FW-01` Base de compilação, *linker script*, *startup* e empacotamento `JLUFW`/`.fwsc` offline para `AC792N` (`clang -target pi32v2 -mcpu=r3`, zero *soft-float*/libc) sem tocar no hardware
- [x] `FW-02` Integração do motor `core-dsp/` (`48000 Hz`, `f32`, blocos de 32/64 amostras, cadeia de 16 slots + split/merge A/B) ao subsistema de áudio do `AC792N` + auditoria de orçamento SRAM/SDRAM e ciclos CPU
- [x] `FW-03` Parser e despachante do protocolo SysEx 7-bit + CRC-16/CCITT-FALSE (`0xF0 0x7D 0x4D 0x4B ... 0xF7`) sobre USB-MIDI (`Sinco-Midi`) / WebSerial (`PARAM_SET_LIVE`, `CHAIN_SYNC`, 4 cenas e `TUNER_TELEMETRY`)
- [x] `FW-04` Persistência em Flash (`VM`/`USR`) de presets, 4 cenas, configurações globais (`GLOB`) e carregamento em blocos de modelos `.nam` (`.mknam` <= 64 KB) e `.wav` IR (<= 2048 amostras)
- [x] `FW-05` **[HITL]** (concluída como validação offline + plano; gravação física `NO-GO` aguardando decisão humana) Validação final de imagem `.fwsc` e plano de teste/gravação segura (bloqueio obrigatório: **NUNCA** flashar na pedaleira sem confirmação humana explícita)
- [x] `FW-06` Descoberta factual *read-only* de `uboot.boot`, `isd_config.ini` e `app.bin` para mapear clocks, SDRAM e registradores SFC/Flash do `AC792N` sem abrir a carcaça e sem inventar pinos (`docs/FW_DRIVER_DISCOVERY.md`)
- [x] `FW-07` Driver físico/camada SFC (`FwFlashOps` para `VM`/`USR`, página `256 B` `0x81` / setor `4096 B` `0x20`) + empacotamento/atualização preservando o *boot* oficial (`0x0000–0x5FFF` protegido) ao atualizar apenas a área de aplicação
- [x] `FW-08` Inicialização de sistema (`startup`/clock/SDRAM `360/250 MHz` @ `0x18000120`) e camada desacoplada de áudio (`FwAudioHwOps` para `ALNK`/`AUDIO_ADC`/`AUDIO_DAC` @ `48000 Hz`, `f32`, DMA blocos 64) integrada à cadeia DSP e volume pós-cadeia
- [x] `FW-09` Driver USB-MIDI (`Sinco-Midi` / `wl83_usb_midi`) conectado ao `FwTransportOps` e validação ponta a ponta com `web-editor/` (incluindo `.mknam` + IR)
- [x] `FW-10` **[HITL]** (concluída como validação HITL offline; gravação física `NO-GO` até decisão humana explícita) Validação final integrada da imagem completa (com *boot* preservado) e plano de gravação segura em hardware real (bloqueio obrigatório: **NUNCA** flashar sem confirmação humana explícita)
- [x] `FW-11` Descoberta *read-only* avançada (`app.bin`, `usb_hid_ota.bin`, `MK300.fwsc`) para destravar pendências de silício (`USB-MIDI` `EP4` IN/OUT `0x84`/`0x04`, `SFC` `0x00fe0200`..`0x00fe0414`, `.fwsc`/OTA e auditoria `ALNK`/`AUDIO_ADC`/`AUDIO_DAC`) sem abrir a carcaça e sem gravar em hardware (`NO-GO`)
- [x] `FW-12` Descoberta *read-only* de caminho de áudio indireto (`rodata` vtables, SRAM `0x00100000`, `IIC`/`GPADC`) e gatilho OTA (`00_flash.bin`, `uboot.boot`, `isd_config`, `update.c` `0x5a0d`) sem abrir a carcaça e sem gravar em hardware (`NO-GO`)
- [ ] `FW-13` Matriz de roteamento e mixer de áudio (`XLR L/R`, `P10 L/R` e áudio `USB`, ex.: `USB` → `P10 L/R` e instrumento → `XLR L/R`, ou balanço/mix interno), **condicionada** à confirmação de canais/DMA/`ALNK` independentes no silício do `AC792N` (caminho físico de áudio `OPEN`; gravação física `NO-GO`)