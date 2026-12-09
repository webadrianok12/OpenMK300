# PROGRESS.md — Memória Operacional do Loop

> Mantenha este arquivo enxuto e factual. Registre apenas decisões, métricas reais e bloqueios para evitar context-rot entre sessões.

## Estado Atual
- **Fase ativa:** Fase 3 — Firmware Customizado MK-300 (`fw-mk300/`)
- **Última demanda concluída:** `FW-10` **[HITL]** (auditoria final integrada offline aprovada em `./scripts/verify.sh FW-10` cobrindo `fw-mk300`, `core-dsp` e `web-editor`, com `0x000000–0x005FFF` preservado byte a byte e prontidão física mantida em `NO-GO` aguardando decisão humana explícita)
- **Bloqueios abertos:** **Gravação física `NO-GO`** (sem confirmação humana explícita e sem abrir a carcaça): drivers físicos de hardware real pendentes (registradores/bitfields de `ALNK`/`AUDIO_ADC`/`AUDIO_DAC`/DMA, `SFC` e endpoints/registradores físicos `USB-MIDI`, além de confirmação de codec/pinos/JEDEC ID e risco de *brick*); portão `[HITL]` `UI-01` e conferência humana de `WEB-01..WEB-03` pendentes

## Log de Iterações
### [2026-12-08] `FW-10` [HITL] — Iteração 1/6
- **Hipótese / Ação:** Adicionado o alvo `FW-10` em `scripts/verify.sh` para executar a auditoria final integrada *offline* (`fw-mk300` + `core-dsp` + `web-editor`) sem qualquer acesso físico/USB/serial/SPI à MK-300. Consolidada a matriz de prontidão e decisão `HITL` mantendo `NO-GO` para gravação física. `core-dsp/` intacto.
- **Comando de verificação:** `./scripts/verify.sh FW-10`
- **Resultado:** PASS (`exit 0`; `app.bin` `48.860 B` / `1.302.240 B` [`3.75%`], `crc=0x59d7`, `sha256=7fea6106…669be520`; `.text=46.724 B`, `.rodata=2.117 B`, `.data=16 B`, `.bss=3.315.148 B`, SDRAM `3.364.005 B` / `8.388.320 B` [`40.10%`]; `.ufw` `75.264 B` `sha256=5a30e806…36c501189d`; `.fwsc` `75.284 B` `sha256=e47a97fa…691a0d2`, `0x000000–0x005FFF` preservado byte a byte e re-pack determinístico; `nm` 0 símbolos proibidos/indefinidos, FPU HW `(f)` ativa; `test_fw_usb_midi`, `test_fw_audio`, `test_fw_storage`, `test_fw_protocol`, `test_core_dsp`, `pc-harness` `live_rig` + bench 10s `49 ms` < `200 ms`, `vitest` `5/5` arquivos / `30/30` testes PASS e `tsc --noEmit && vite build` OK; readiness física = `NO-GO`).
- **Próximo passo:** **PARAR no portão `[HITL]` (`FW-10`)** aguardando decisão humana explícita; **NUNCA** flashar sem autorização escrita.
### [2026-12-08] `FW-09` — Iteração 1/6
- **Hipótese / Ação:** (1) Criados `fw-mk300/include/fw_usb_midi.h` e `fw-mk300/src/fw_usb_midi.c` com empacotamento/desempacotamento USB-MIDI 1.0 de 4 bytes (CIN `0x04`, `0x05`, `0x06`, `0x07`), interface desacoplada `FwUsbMidiHwOps`, adaptador `fw_usb_midi_as_transport_ops()` conectado ao `FwTransportOps`/`FwSysExStreamParser` e descritores confirmados (`Sinco-Midi`, interface `01/03`, `VID=0x4C4A`, `PID=0x4155`, `endpoints_confirmed=false`). (2) Adicionado `fw_control_service(bool emit_tuner_telemetry)` em `fw_control.[ch]` e conectado ao `fw_main()` em `main.c` (drenando RX USB-MIDI, aplicando `.mknam` `MKNM` e `.wav` IR fora do áudio, emitindo `TUNER_TELEMETRY` e respondendo `PING/PONG`, `PARAM_SET_LIVE`, `CHAIN_SYNC`, `PRESET_DUMP` e 4 cenas). (3) Criados `fw-mk300/tests/test_fw_usb_midi.c` (incluindo modo `--usb-midi-pipe`), `web-editor/tests/fw09_usb_midi_integration.test.ts` e alvo `FW-09` em `scripts/verify.sh`. `core-dsp/` intacto; nenhuma gravação em hardware.
- **Comando de verificação:** `./scripts/verify.sh FW-09`
- **Resultado:** PASS (`exit 0`; `app.bin` `48.860 B` `crc=0x59d7`; `.fwsc` `75.284 B` `sha256=e47a97fa…1a0d2`, `0x000000–0x005FFF` preservado byte a byte; `nm` 0 símbolos proibidos/indefinidos, FPU HW `(f)` ativa; `test_fw_usb_midi`, `test_fw_audio`, `test_fw_storage`, `test_fw_protocol`, `core-dsp` e `vitest` `5/5` arquivos / `30/30` testes PASS; readiness física = `NO-GO`).
- **Próximo passo:** **PARAR** antes de `FW-10` conforme escopo travado de `FW-09`.
### [2026-12-08] `FW-08` — Iteração 1/6
- **Hipótese / Ação:** (1) Adicionado `FW_SDRAM_CLK_HZ` (`250 MHz`) em `fw_config.h` e `FwBootClockSdramInfo` (`fw_hal_get_boot_clocks()`) em `fw_hal.[ch]` preservando os parâmetros preparados pelo boot (`360 MHz`, `DDR1 250 MHz`, `0x18000120`, `8 MiB`). (2) Implementada interface desacoplada `FwAudioHwOps` (`start_stream`, `stop_stream`, `dma_read_block`, `dma_write_block`), `fw_audio_register_hw`, `fw_audio_start`/`stop` e `fw_audio_service_dma_block()` em `fw_audio.[ch]` (`48000 Hz`, `64` amostras `f32`, buffer DMA estático, zero `malloc`/`libc`/locks, cadeia 16 slots + split/merge A/B + rampa anti-click de volume pós-cadeia + sanitização `NaN`/`Inf`). (3) Criada suíte `fw-mk300/tests/test_fw_audio.c` e alvo `FW-08` em `scripts/verify.sh`. `core-dsp/` intacto; nenhuma gravação em hardware.
- **Comando de verificação:** `./scripts/verify.sh FW-08`
- **Resultado:** PASS (`exit 0`; `app.bin` `47.760 B` `crc=0xf052`; `.fwsc` `74.260 B` `sha256=4a0c21a6…347a`, `0x000000–0x005FFF` preservado byte a byte; `nm` 0 símbolos proibidos/indefinidos, FPU HW `(f)` ativa; `test_fw_audio`, `test_fw_storage`, `test_fw_protocol`, `core-dsp` PASS; readiness física = `NO-GO`).
- **Próximo passo:** **PARAR** antes de `FW-09` conforme escopo travado de `FW-08`.
### [2026-12-08] `FW-07` — Iteração 1/6
- **Hipótese / Ação:** (1) `fw-mk300/tools/pack_fwsc.py` e `fw-mk300/Makefile` atualizados (`--base-fwsc firmware_dump/MK300.fwsc`) para extrair e preservar byte a byte `0x000000–0x005FFF` (`uboot.boot` + `isd_config.ini`), regenerando apenas `SYD` (`0x006000`) e `app.bin` (`0x006120+`); `fw-mk300/tools/validate_image.py` passou a validar a igualdade byte a byte dessa região protegida. (2) Criada camada SFC `fw-mk300/include/fw_sfc.h` e `fw-mk300/src/fw_sfc.c` (`256 B` página / `0x81`, `4096 B` setor / `0x20`, limites `VM` `84×4096 B` e `USR` `699×4096 B`, MMIOs `0x00FE0200`/`0x00FE0224`/`0x00FE0404` isolados em `FwSfcBusOps`, adaptador `fw_sfc_as_flash_ops` e bloqueio físico `flash_write_blocked=true` ativo por padrão). (3) Testes adicionados em `fw-mk300/tests/test_fw_storage.c` e alvo `FW-07` em `scripts/verify.sh`. `core-dsp/` intacto; nenhuma gravação em hardware.
- **Comando de verificação:** `./scripts/verify.sh FW-07`
- **Resultado:** PASS (`exit 0`; `app.bin` `47.368 B` `crc=0x3cad`; `.fwsc` `74.260 B` `sha256=5a692923…d909`, `0x000000–0x005FFF` preservado byte a byte e re-pack determinístico; `nm` 0 símbolos proibidos/indefinidos, FPU HW `(f)` ativa; `test_fw_storage`, `test_fw_protocol`, `core-dsp` PASS; readiness física = `NO-GO`).
- **Próximo passo:** **PARAR** antes de `FW-08` conforme escopo travado de `FW-07`.
### [2026-12-08] `FW-06` — Iteração 1/6
- **Hipótese / Ação:** Análise estática 100% *read-only* sobre `00_flash.bin`, `app.bin` e `usb_hid_ota.bin` via Python e disassembly `pi32v2` (`objdump -d -mcpu=r3`), consolidada em `docs/FW_DRIVER_DISCOVERY.md` e `docs/HARDWARE.md` (classificando `CONFIRMED` vs `ASSUMPTION / OPEN`). `core-dsp/` intacto; nenhuma gravação ou I/O de hardware executada.
- **Evidências principais (`CONFIRMED`):**
  - **Flash/SFC (`FW-07`):** `0x000000–0x005F4F` contém `uboot.boot` + `isd_config.ini`; `0x006000` contém diretório `SYD`; rotina `ota_erase` (`0x1800272a..0x180027e4`) usa comandos SPI NOR `0x81` (**página `256` B**) e `0x20` (**setor `4096` B**); `vm_sfc.c` (`0x1805e148`) e `0x00fe0200`/`0x00fe0224`/`0x00fe0404` identificados.
  - **Startup/Áudio (`FW-08`):** entrada `0x18000120` ajusta `sp`/`ssp=0x00104f2c`, aciona `0x00fe0e00`, copia seções SDRAM/SRAM e salta para `setup_arch`; `48000 Hz` (`0xbb80`), `DBG_ALNK`, `DBG_AUDIO_DAC`, `DBG_AUDIO_ADC` confirmados; clocks/SDRAM configurados antes por `uboot`+`isd_config`.
  - **USB-MIDI (`FW-09`):** descritores `MIDIStreaming` (`01/03`, 2 EPs) em `app.bin` (`0x180f8234`) e `ota.bin` (`0x18007aea`), `Sinco-Midi` UTF-16LE (`0x18007be2`), `VID=0x4c4a PID=0x4155` (OTA), handlers `[SYSEX]`/`SYSEX_SNAP`, `PEDAL1`/`PEDAL2` + `DBG_GPADC`.
- **Próximo passo:** **PARAR** antes de `FW-07` conforme escopo travado de `FW-06`.
### [2026-12-08] Alinhamento `.mknam` (`web-editor/`) + Base HAL (`fw-mk300/`) + `FW-06..FW-10` — Iteração 1/6
- **Hipótese / Ação:** (1) `web-editor/src/model/tone3000Validators.ts` passou a empacotar `.nam` (WaveNet/LSTM) no formato binário `.mknam` (`MKNM` + versão + arch + 48 kHz + topologia/dilatações + pesos `f32` finitos, total `<= 65.536 B` / `<= 16.384` pesos); `buildNamUploadMetaFrame` e `main.ts` incluem CRC-16/CCITT-FALSE no `NAM_UPLOAD_META`. (2) Criada camada abstrata `fw-mk300/include/fw_hal.h` e `fw-mk300/src/fw_hal.c` (`FwHalOps`, proteção explícita de `0x0000–0x5FFF` via `fw_hal_flash_write_allowed`, `flash_write_blocked=true` por padrão, zero registradores/pinos inventados) integrada a `fw_main()` e testada em `fw-mk300/tests/test_fw_storage.c`. (3) Cadastradas demandas `FW-06..FW-10` em `DEMANDS.md`. `core-dsp/` intacto; nenhuma gravação em hardware.
- **Comando de verificação:** `npm run build` (`web-editor/`) e `./scripts/verify.sh FW-05`
- **Resultado:** PASS (`exit 0`; `web-editor` `tsc --noEmit && vite build` OK + `29/29` testes Vitest PASS; `app.bin` `46,596 B` `crc=0x3308`, `.fwsc` `73,460 B` `sha256=9c941d9a…e48ea`, `nm` 0 símbolos proibidos/indefinidos, FPU HW `(f)` ativa; `test_fw_protocol`, `test_fw_storage`, `core-dsp` PASS; readiness física permanece `NO-GO`).
- **Próximo passo:** **PARAR** sem gravar/flashar na MK-300; aguardar direcionamento humano para `FW-06` (descoberta *read-only* sem abrir carcaça).
### [2026-12-08] `FW-03` — Iteração 1/6
- **Hipótese / Ação:** Implementado protocolo SysEx 7-bit (`0xF0 0x7D 0x4D 0x4B ... 0xF7`) + CRC-16/CCITT-FALSE em `fw-mk300/include/fw_sysex.h` e `fw-mk300/src/fw_sysex.c`; camada de transporte abstrata (`FwTransportOps`) em `fw-mk300/include/fw_transport.h` e `fw-mk300/src/fw_transport.c`; despachante de mensagens (`PING`/`PONG`, `PARAM_SET_LIVE`, `SLOT_BYPASS`, `SLOT_REORDER` in-place sem `memcpy`, `SLOT_SET_TYPE`, `SCENE_SELECT`, `CHAIN_SYNC`, `PRESET_DUMP_REQ`/`DATA`, `ACK`/`NACK`), 4 cenas preservando topologia, pedal de expressão pós-cadeia suavizado em `fw_audio.c` e `TUNER_TELEMETRY` em `fw-mk300/include/fw_control.h` e `fw-mk300/src/fw_control.c`; suíte unitária em `fw-mk300/tests/test_fw_protocol.c` e alvo `FW-03` em `scripts/verify.sh`. `core-dsp/` intacto; nenhuma gravação em hardware executada.
- **Comando de verificação:** `./scripts/verify.sh FW-03`
- **Resultado:** PASS (`exit 0`; `app.bin` `38,412 B` / `1,302,240 B` [`2.95%`]; SDRAM `3,203,383 B` / `8 MiB` [`38.19%`]; `mk300_custom.fwsc` `65,044 B` `crc=0xe648`; `nm` 0 símbolos proibidos/indefinidos; FPU HW `(f)` ativa; `All fw-mk300 protocol/scenes/telemetry tests passed`; `All core-dsp unit tests passed`).
- **Próximo passo:** **PARAR** antes de `FW-04` conforme escopo travado de `FW-03`.
### [2026-12-08] `FW-02` — Iteração 1/6
- **Hipótese / Ação:** Integrado `core-dsp/` (todos os 9 fontes C99) ao `fw-mk300/`: criados `fw-mk300/include/fw_audio.h` e `fw-mk300/src/fw_audio.c` (`fw_audio_init`, `fw_audio_reset`, `fw_audio_process_block` a `48000 Hz`/`f32`/64 amostras com sanitização `NaN`/`Inf` e cadeia de 16 slots `Gate -> Comp -> Split(A: SubOctaver | B: GainEQ) -> Merge -> AmpNAM -> CabIR -> Tuner`), atualizado `fw-mk300/src/main.c` e `fw-mk300/Makefile` para compilar e linkar `core-dsp` + `fw-mk300` em `pi32v2 -mcpu=r3`, criado `fw-mk300/tools/audit_footprint.py` e documentada a auditoria de memória/CPU em `docs/FW_MEMORY_CPU_AUDIT.md`, além do alvo `FW-02` em `scripts/verify.sh`. `core-dsp/` permaneceu intacto e nenhuma gravação em hardware foi executada.
- **Comando de verificação:** `./scripts/verify.sh FW-02`
- **Resultado:** PASS (`exit 0`; `app.bin` `32,860` B / `1,302,240` B [`2.52%`]; `.text=30,796 B`, `.rodata=2,045 B`, `.data=16 B`, `.bss=3,156,188 B` [`g_dsp_chain ~3,081.9 KiB`]; SDRAM total `3,189,045 B` / `8 MiB` [`38.02%`]; `mk300_custom.fwsc` `59,412` B `crc=0x0a7e`; `nm` 0 símbolos proibidos/indefinidos; FPU HW `(f)` ativa; `All core-dsp unit tests passed`).
- **Próximo passo:** **PARAR** antes de `FW-03` conforme escopo travado de `FW-02`.
### [2026-12-08] `FW-01` — Iteração 1/6
- **Hipótese / Ação:** Criada a base freestanding em `fw-mk300/`: `include/fw_config.h` (constantes factuais `AC792N` `360 MHz`, SDRAM `0x18000000`/`8 MiB`, `48000 Hz`/64 amostras), `linker/ac792n_sdram.ld` (`ENTRY(_start)` em `0x18000120`), `src/startup.c` (zera `.bss` e chama `fw_main`), `src/main.c` (estado inicial e sanity check `f32` em FPU hardware), `tools/pack_fwsc.py` (empacotamento offline `JLUFW`/`.fwsc` com LFSR `0x1021` + `CRC-16/XMODEM` e verificação round-trip), `Makefile` (`clang -target pi32v2 -mcpu=r3`, auditoria `nm` e `objdump`), `README.md` e alvo `FW-01` em `scripts/verify.sh`. `core-dsp/` intacto; nenhuma gravação em hardware executada.
- **Comando de verificação:** `./scripts/verify.sh FW-01`
- **Resultado:** PASS (`exit 0`; `app.bin` `132` B `CRC=0xefe4`; `mk300_custom.ufw` `26,624` B; `mk300_custom.fwsc` `26,644` B `sha256=2f03f59cb8d6b6cc...`; `nm` 0 símbolos proibidos/indefinidos; `objdump -mcpu=r3` com FPU hardware `(f)` ativa).
- **Próximo passo:** **PARAR** antes de `FW-02` conforme escopo travado de `FW-01`.
### [2026-12-08] `HW-02` — Iteração 1/6
- **Hipótese / Ação:** Consolidado `docs/HARDWARE.md` sem abertura física da MK-300 a partir das evidências literais de `MK300.fwsc`, `isd_config.ini`, `isd_config_offline`, `app.bin`, `usb_hid_ota.bin` e validação `pi32v2` (`HW-01`..`HW-01d`), separando explicitamente fatos comprovados (SoC `AC792N`/`WL83`, `pi32v2` `-mcpu=r3` FPU `f32`, `360 MHz`, DDR1 `8 MiB @ 250 MHz` em `0x18000000`, Flash `8 MiB`, `uC/OS`, subsistemas `ALNK`/`AUDIO_DAC`/`AUDIO_ADC`/`LVGL`/`JLVG`/`wl83_usb_midi.c`/`wl83_usb_audio.c`) de lacunas sem evidência literal (codec externo vs. interno, controlador LCD, pinout `IO_PORT*`, part numbers físicos, Mask-ROM/`uboot.boot`). Cadastradas demandas `FW-01`..`FW-05` em `DEMANDS.md` mantendo o bloqueio de flash/gravação sem confirmação humana. `fw-mk300/` e `core-dsp/` intactos.
- **Comando de verificação:** Revisão documental (`docs/HARDWARE.md`, `DEMANDS.md`, `PROGRESS.md`) e checagem `git status` (sem alteração em código ou hardware).
- **Resultado:** PASS (`docs/HARDWARE.md` criado; `HW-02` marcada `[x]`; `FW-01`..`FW-05` registradas).
- **Próximo passo:** **PARAR** antes de escrever código em `fw-mk300/` e aguardar direcionamento humano para `FW-01` (ou `UI-01`).
### [2026-12-08] `WEB-03` — Iteração 1/6
- **Hipótese / Ação:** Evoluído `web-editor/` mantendo `core-dsp/` e `fw-mk300/` intactos: criado `src/model/presetSerializer.ts` (`exportPresetJson`/`importPresetJson` com validação de 16 slots, split A/B e 4 cenas), adicionados `renameScene`/`resetScene` em `src/model/chainState.ts`, `PRESET_DUMP_REQ`/`PRESET_DUMP_DATA` em `src/protocol/messages.ts`, confirmação de transferência `.nam`/`.wav` e round-trip de preset em `src/transport/MockTransport.ts`, e UI integrada em `src/main.ts` + `src/styles.css` (Export/Import/Pull/Push, renomear/resetar cenas, seleção de porta MIDI, painel de diagnóstico SysEx com contador de erros CRC/timeout e responsividade `@media (max-width: 960px)`).
- **Comando de verificação:** `cd web-editor && npm run test && npm run build`
- **Resultado:** PASS (`exit 0`; `vitest run`: 4 arquivos, 28/28 testes PASS em 455 ms; `tsc --noEmit && vite build`: `dist/index.html` 0.41 kB, CSS 11.60 kB, JS 82.28 kB em 281 ms).
- **Próximo passo:** **PARAR** para conferência humana da demanda `WEB-03`.

### [2026-12-08] `WEB-02` — Iteração 2/6
- **Hipótese / Ação:** Reforçado `WebMidiTransport` (`src/transport/WebMidiTransport.ts`) com `listPorts()`, `selectPorts()` e remontagem de SysEx fragmentado (`0xF0..0xF7`), e ampliados os testes unitários em `tests/web02_sync_and_transport.test.ts` cobrindo envio/recepção SysEx 7-bit + CRC-16/CCITT-FALSE em `WebMidiTransport` e `WebSerialTransport` (incluindo frames fragmentados), fallback para `MockTransport` quando sem dispositivo, rejeição de `.nam` > 16.384 pesos, resample IR `44.1 kHz -> 48 kHz` e debounce `LiveParamScheduler`. `core-dsp/` e `fw-mk300/` intactos.
- **Comando de verificação:** `cd web-editor && npm run test && npm run build`
- **Resultado:** PASS (`exit 0`; `vitest run`: 3 arquivos, 21/21 testes PASS em 417 ms; `tsc --noEmit && vite build`: `dist/index.html` 0.41 kB, CSS 10.29 kB, JS 71.10 kB em 233 ms).
- **Próximo passo:** **PARAR** antes de `WEB-03` conforme escopo travado de `WEB-02`.

### [2026-12-08] `WEB-02` — Iteração 1/6
- **Hipótese / Ação:** Evoluído `web-editor/` mantendo `core-dsp/` e `fw-mk300/` intactos: adicionado `TransportManager` (`src/transport/TransportManager.ts`) com reconexão, hot-plug `onstatechange` no `WebMidiTransport` e fallback automático/explícito para `MockTransport`; `LiveParamScheduler` (`src/protocol/liveParamScheduler.ts`) com *debounce/rate-limit* de 25 ms para `PARAM_SET_LIVE`; `CHAIN_SYNC`, `NAM_UPLOAD_META/CHUNK` e `IR_UPLOAD_META/CHUNK` em `src/protocol/messages.ts`; overrides por cena preservando topologia em `src/model/chainState.ts`; conversor/resampler `.wav` IR `44.1 kHz -> 48 kHz` (`src/model/irResampler.ts`) e barra de orçamento `.nam` (`<= 16.384` pesos) + envio em blocos na UI (`src/main.ts`, `src/styles.css`).
- **Comando de verificação:** `cd web-editor && npm run test && npm run build`
- **Resultado:** PASS (`exit 0`; `vitest run`: 3 arquivos, 17/17 testes PASS em 401 ms; `tsc --noEmit && vite build`: `dist/index.html` 0.41 kB, CSS 10.54 kB, JS 43.65 kB em 217 ms).
- **Próximo passo:** **PARAR** antes de `WEB-03` conforme escopo travado de `WEB-02`.

### [2026-12-08] `WEB-01` — Iteração 1/6
- **Hipótese / Ação:** Criada a base do Editor Web em `web-editor/` (Vite + TypeScript + CSS escuro minimalista inspirado no Darkglass Anagram): protocolo SysEx 7-bit (`0xF0 0x7D 0x4D 0x4B ... 0xF7`) com CRC-16/CCITT-FALSE em `src/protocol/{crc16.ts,sysex7bit.ts,messages.ts}`, camada `TransportAdapter` com `MockTransport` (ativo por padrão offline), `WebMidiTransport` e `WebSerialTransport` em `src/transport/`, cadeia livre de 16 slots + Split/Merge paralelo A/B + 4 cenas em `src/model/{dspSchema.ts,chainState.ts}`, validadores Tone3000 (`.nam` Lite/Feather/Nano e `.wav` IR 48 kHz) em `src/model/tone3000Validators.ts`, e UI contextual com disparo `PARAM_SET_LIVE` em `src/main.ts` e `src/styles.css`. `core-dsp/` e `fw-mk300/` intactos.
- **Comando de verificação:** `cd web-editor && npm run test && npm run build`
- **Resultado:** PASS (`exit 0`; `vitest run`: 2 arquivos, 11/11 testes PASS em 368 ms; `tsc --noEmit && vite build`: `dist/index.html` 0.41 kB, `dist/assets/*.css` 10.19 kB, `dist/assets/*.js` 33.51 kB em 189 ms).
- **Próximo passo:** **PARAR** antes de `WEB-02` conforme escopo travado de `WEB-01`.

### [2026-12-08] `DSP-11` — Iteração 1/6
- **Hipótese / Ação:** Incorporado `miniaudio.h` em `pc-harness/third_party/miniaudio.h` e criados `pc-harness/src/live_audio.h` e `pc-harness/src/live_audio.c` com stream duplex em tempo real (`48000 Hz`, buffer configurável `--buffer 64`, `--list-devices`, `--in-dev`, `--out-dev`, `--preset`, `--nam`, `--ir`, `--duration`, `--dummy`), comunicação *lock-free* via `__atomic_*` entre thread de áudio e TUI CLI (~18 Hz) exibindo afinador (`DspTuner`), medidores dBFS/clip/CPU e cadeia ativa (`live_rig`: `Gate -> Comp -> OC-5 -> Pitch -> Synth -> AmpNAM -> CabIR -> Tuner`) com atalhos ao vivo (`1`..`9` bypass, `t` tuner mute, `p` trocar preset, `n` recarregar, `q` sair).
- **Comando de verificação:** `./scripts/verify.sh DSP-11`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 9 objetos, 0 símbolos proibidos/indefinidos; unit tests PASS; `verify_dsp.py live_rig`: `peak=0.985`, `rms_dry=0.19775`, `rms_wet=0.48252`, `latency_ms=5.0`, `f0_ratio=1.0`; `--list-devices` OK; smoke test `--live --dummy --preset live_rig --buffer 64 --duration 1`: `cpu_last=2.32%`, saída limpa; bench 10s: `51 ms` < `200 ms`).
- **Próximo passo:** Motor DSP Fase 2 (`DSP-01`..`DSP-11`) 100% concluído; pronto para o usuário plugar o contrabaixo ou seguir para `UI-01` / `WEB-01`.

### [2026-12-08] `DSP-10` — Iteração 1/6
- **Hipótese / Ação:** Criados `core-dsp/include/dsp_tuner.h` e `core-dsp/src/dsp_tuner.c` (`DspTuner` C99 freestanding `f32` com detector YIN 8x decimado @ 6000 Hz + refinamento full-rate @ 48000 Hz e interpolação parabólica para faixa `28..1000 Hz`, retorno de `freq_hz`, `midi_note`, `note_name`, `cents` `-50..+50`, `confidence` `0..1`, `mute_when_active` e calibração `a4_hz` `432..445 Hz`), integrados em `DspChain` (`DSP_SLOT_TUNER`), `pc-harness` (`--preset tuner`), `scripts/verify.sh` (`DSP-10`) e `test_core_dsp.c` (precisão `< ±1 cent` em B0 `30.87 Hz`, E1 `41.20 Hz`, A1 `55.00 Hz`, A5 `880 Hz`, calibração `A4=432 Hz`, mute e `NaN/Inf`). Corrigida cópia explícita de struct para evitar `memcpy` implícito no `pi32v2`.
- **Comando de verificação:** `./scripts/verify.sh DSP-10` + `./out/pc-harness bench --preset tuner --seconds 10`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 9 objetos, 0 símbolos proibidos/indefinidos; unit tests PASS; `pc-harness` em `fixtures/bass_a1_55hz.wav`: `note=A1 midi=33 freq=55.06Hz cents=1.88 conf=0.907`; `verify_dsp.py tuner`: `peak=0.5831`, `rms_dry=0.19775`, `rms_wet=0.19775`, `latency_ms=0.0`; bench 10s: `49 ms` [`verify.sh`] / `84 ms` [`--preset tuner`] < `200 ms`).
- **Próximo passo:** Pronto para iniciar `DSP-11` (modo live em tempo real no `pc-harness`).

### [2026-12-08] `DSP-09` — Iteração 1/6
- **Hipótese / Ação:** Criados `core-dsp/include/dsp_amp_nam.h`, `core-dsp/src/dsp_amp_nam.c`, `core-dsp/include/dsp_nam_ref_model.h` e `scripts/convert_nam.py` (`DspAmpNam` C99 freestanding `f32` sem alocação dinâmica nem `Eigen`, com suporte a WaveNet Lite/Feather/Nano e LSTM Lite/Nano até `hidden_size=24`, orçamento estático de 64 KB / 16384 pesos, `input_gain_db`, tonestack pós-amp 3 bandas `bass_db`/`mid_db`/`treble_db`, `output_db` e `mix`; conversor `.nam` JSON -> `.mknam` + header C com validação de orçamento `AC792N` e modelo de referência WaveNet Lite de preamp/drive de baixo), integrados em `DspChain` (`DSP_SLOT_AMP_NAM`), `pc-harness` (`--preset nam`, `--preset nam_cab`, `--nam <arquivo.mknam>`), `scripts/verify.sh` (`DSP-09`) e `test_core_dsp.c` (WaveNet Lite, LSTM Lite, silêncio sem DC/oscilação e `NaN/Inf`).
- **Comando de verificação:** `./scripts/verify.sh DSP-09` + render `nam_cab` + bench `--preset nam`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 8 objetos, 0 símbolos proibidos/indefinidos; unit tests PASS; `verify_dsp.py nam` em `out/amp_nam_a1.wav`: `peak=0.985`, `rms_dry=0.19775`, `rms_wet=0.59619`, `latency_ms=0.29`, `f0_dry_hz=55.05`, `f0_wet_hz=55.05`, `f0_ratio=1.0`; `out/amp_nam_cab_a1.wav`: `peak=0.985`, `rms_wet=0.4608`, `latency_ms=5.0`; bench 10s: `49 ms` [`verify.sh`] / `161 ms` [`--preset nam`] < `200 ms`).
- **Próximo passo:** **PARAR no portão `[HITL]` (`DSP-09`)** para audição humana de `out/amp_nam_a1.wav` e `out/amp_nam_cab_a1.wav`.

### [2026-12-08] `DSP-08` — Iteração 1/6
- **Hipótese / Ação:** Criados `core-dsp/include/dsp_cab_ir.h` e `core-dsp/src/dsp_cab_ir.c` (`DspCabIR` C99 freestanding `f32`, núcleo KissFFT radix-2 `N=128` estático sem alocação dinâmica, convolução particionada Overlap-Save em blocos de 64 amostras para até 32 partições / 2048 amostras @ 48 kHz, normalização segura, `hpf_hz`/`lpf_hz`/`mix`/`level_db` e IR sintético de caixa de baixo 4x10/8x10 de 1024 amostras), integrados em `DspChain` (`DSP_SLOT_CAB_IR`), `pc-harness` (`--preset cab` + `--ir <cab.wav>`), `scripts/verify.sh` (`DSP-08`) e `test_core_dsp.c` (delta passthrough `< 1e-4` e convolução exata 1024/2048 vs. convolução linear sem aliasing de bloco).
- **Comando de verificação:** `./scripts/verify.sh DSP-08` + `./out/pc-harness bench --preset cab --seconds 10`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 7 objetos, 0 símbolos proibidos/indefinidos; unit tests PASS; `verify_dsp.py cab` em `out/cab_ir_a1.wav`: `peak=0.76`, `rms_dry=0.19775`, `rms_wet=0.16906`, `f0_dry_hz=55.05`, `f0_wet_hz=55.05`, `f0_ratio=1.0`; bench 10s: `47 ms` [`verify.sh`] / `27 ms` [`--preset cab`] < `200 ms`).
- **Próximo passo:** Parar antes de `DSP-09` (`AmpNAM` `[HITL]`) conforme solicitado.

### [2026-12-08] `DSP-07` — Iteração 1/6
- **Hipótese / Ação:** Criados `core-dsp/include/dsp_synth.h` e `core-dsp/src/dsp_synth.c` (`DspBassSynth` monofônico C99 freestanding `f32` com detector YIN 8x decimado + refinamento full-rate 38–400 Hz, seguidor de envelope attack ~4 ms / release `env_decay_ms`, osciladores Saw/Square PolyBLEP + Sub `-1` oitava em `f0/2` filtrado, e VCF Moog Ladder 4 polos 2x oversampled com `cutoff_hz`, `resonance` 0..0.95 e `env_amount` exponencial), integrados em `DspChain` (`DSP_SLOT_BASS_SYNTH`), `pc-harness` (`synth`, `synth_funk`, `synth_sub`) e `test_core_dsp.c` (tracking `55 Hz` A1 e `41.2 Hz` E1, estabilidade Ladder em `resonance=0.95` e `NaN/Inf`).
- **Comando de verificação:** `./scripts/verify.sh DSP-07` + renders `synth_funk` e `synth_sub` + bench `--preset synth`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 6 objetos, 0 símbolos proibidos/indefinidos; unit tests PASS; `verify_dsp.py synth` em `out/synth_funk.wav`: `peak=0.2703`, `rms_dry=0.19775`, `rms_wet=0.15261`, `f0_dry_hz=55.05`, `f0_wet_hz=27.49`, `f0_ratio=0.499`; `out/synth_sub.wav`: `peak=0.1917`, `rms_wet=0.09386`, `f0_wet_hz=27.48`, `f0_ratio=0.499`; bench 10s: `49 ms` [`verify.sh`] / `114 ms` [`--preset synth`] < `200 ms`).
- **Próximo passo:** **PARAR no portão `[HITL]` (`DSP-07`)** para audição humana de `out/synth_funk.wav` e `out/synth_sub.wav`.

### [2026-12-08] `DSP-06` — Iteração 1/6
- **Hipótese / Ação:** Criados `core-dsp/include/dsp_pitch.h` e `core-dsp/src/dsp_pitch.c` (`PitchShifter` `-12` a `+12` semitons, ajuste fino em `cents`, `mix` e `tone_hz` LPF 2ª ordem em `f32` puro com detector YIN 8x decimado + refinamento full-rate, WSOLA síncrono ao pitch com janela Hann e interpolação cúbica Hermite 4 pontos), integrados em `DspChain` e `pc-harness` (`--preset pitch`, `pitch_drop2`, `pitch_fifth`), com testes unitários (`-2`, `+7`, `+12` semitons e `NaN/Inf`).
- **Comando de verificação:** `./scripts/verify.sh DSP-06` + renders `pitch_drop2` e `pitch_fifth`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 5 objetos, 0 símbolos proibidos/indefinidos; unit tests PASS; `verify_dsp.py pitch_up` em `out/pitch_a1.wav`: `peak=0.5302`, `rms_dry=0.19775`, `rms_wet=0.19161`, `f0_dry_hz=55.05`, `f0_wet_hz=110.09`, `f0_ratio=2.0`; `pitch_drop2`: `f0_wet_hz=49.03`, `f0_ratio=0.891`, `peak=0.529`; `pitch_fifth`: `peak=0.5107`, `rms_wet=0.13746`; bench 10s: `49 ms` [`verify.sh`] / `46 ms` [`pitch_drop2`] < `200 ms`).
- **Próximo passo:** **PARAR no portão `[HITL]` (`DSP-06`)** para audição humana dos arquivos em `out/`.

### [2026-12-08] `DSP-05` — Iteração 2/6 (Evolução OC-5)
- **Hipótese / Ação:** Evoluído `core-dsp/include/dsp_octaver.h` e `core-dsp/src/dsp_octaver.c` para oitavador estilo Boss OC-5 (`dsp_octaver_params_t` com `dry_level`, `sub1_level`, `sub2_level`, `oct_up_level`, `mode=VINTAGE|CLEAN`, `tone_hz`) usando detector YIN 8x decimado + refinamento full-rate (38–400 Hz), motor WSOLA síncrono ao pitch com janela Hann e interpolação cúbica Hermite 4 pontos em `Oct +1` (com LPF `tone_hz=5500 Hz`) e `Sub -1` (`CLEAN`), e modo `VINTAGE` com LPF de 4ª ordem rastreado (`2.2*f_sub` em 90–380 Hz via `dsp_biquad_update_lpf`) e envelope suavizado (5 ms / 70 ms). Atualizados `pc-harness` e `test_core_dsp.c`.
- **Comando de verificação:** `./scripts/verify.sh DSP-05` + renders `octaver_up`, `octaver_oc5` e `octaver_up_solo`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 4 objetos, 0 símbolos proibidos/indefinidos; unit tests PASS incluindo `Oct +1` ~110 Hz e `Sub -1/-2`; `verify_dsp.py octaver`: `peak=0.6875`, `rms_dry=0.19775`, `rms_wet=0.21328`, `latency_ms=0.12`, `f0_dry_hz=55.05`, `f0_wet_hz=27.52`, `f0_ratio=0.5`; `octaver_up_solo`: `f0_wet_hz=110.09`, `f0_ratio=2.0`, `peak=0.5302`; bench 10s: `47 ms` [`octaver`] / `53 ms` [`octaver_oc5`] < `200 ms`).
- **Próximo passo:** **PARAR no portão `[HITL]` (`DSP-05`)** para audição humana de `out/octaver_a1.wav`, `out/octaver_up_a1.wav` e `out/octaver_oc5_full.wav`.

### [2026-12-08] `DSP-05` — Iteração 1/6
- **Hipótese / Ação:** Implementados `core-dsp/include/dsp_octaver.h` e `core-dsp/src/dsp_octaver.c` (`SubOctaver` estilo analógico OC-2/MXR em `f32` puro com LPF detector 2 polos 170 Hz, DC block 15 Hz, Schmitt zero-crossing com histerese adaptativa e trava de 160 amostras, flip-flop Sub -1/-2, LPF musical 2 polos e VCA controlado pelo envelope 0.4ms/10ms do sinal seco), integrados em `DspChain` e `--preset octaver`, com testes unitários (`55 Hz A1`, `41.2 Hz E1`, `Sub -2`, NaN/Inf).
- **Comando de verificação:** `./scripts/verify.sh DSP-05`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 4 objetos; unit tests PASS; `verify_dsp.py octaver`: `peak=0.584`, `rms_dry=0.19775`, `rms_wet=0.26396`, `latency_ms=2.25`, `f0_dry_hz=55.05`, `f0_wet_hz=27.51`, `f0_ratio=0.5`; benchmark 10s = `9 ms` < `200 ms`).
- **Próximo passo:** **PARAR no portão `[HITL]` (`DSP-05`)** para audição humana de `out/octaver_a1.wav`.

### [2026-12-08] `DSP-04` — Iteração 1/6
- **Hipótese / Ação:** Criados `core-dsp/include/dsp_comp.h` e `core-dsp/src/dsp_comp.c` (`Compressor` óptico/VCA para graves com sidechain HPF 1ª ordem + piso de pico `0.65*|dry|`, soft knee 6 dB, attack/release independentes e makeup), integrados em `DspChain` e `--preset comp` (`-18 dB, 4.5:1, atk 0.5 ms, rel 120 ms, makeup +4 dB, sc_hpf 90 Hz`), com testes unitários de redução de crest factor e preservação de subgrave `41.2 Hz`.
- **Comando de verificação:** `./scripts/verify.sh DSP-04`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 3 objetos; unit tests PASS; `verify_dsp.py comp`: `peak=0.4047`, `rms_dry=0.19226`, `rms_wet=0.19007`, `latency_ms=0.0`, crest `3.05 -> 2.13`).
- **Próximo passo:** Iniciar `DSP-05` (`SubOctaver` OC-2/MXR `[HITL]`).

### [2026-12-08] `DSP-03` — Iteração 1/6
- **Hipótese / Ação:** Criados `core-dsp/include/dsp_gate.h` e `core-dsp/src/dsp_gate.c` (`NoiseGate` com histerese `open_db`/`close_db`, `hold_ms` e rampa exponencial suave), integrados em `DspChain` e `--preset gate`. Atualizado `scripts/verify.sh` para linkar `ld -r` dos `.o` `pi32v2` antes da checagem `nm -u`.
- **Comando de verificação:** `./scripts/verify.sh DSP-03`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 2 objetos; unit tests PASS; `verify_dsp.py gate`: `peak=0.5836`, `rms_dry=0.19226`, `rms_wet=0.19214`, `latency_ms=0.0`).
- **Próximo passo:** Iniciar `DSP-04` (bloco `Compressor`).

### [2026-12-08] `DSP-02` — Iteração 1/6
- **Hipótese / Ação:** Motor de cadeia livre de 16 slots (`DSP_SLOT_GAIN_EQ`, `SPLIT`, `BRANCH_B`, `MERGE` com `mix_b` e `invert_phase_b`) em `dsp_chain.h`/`.c`, preset `chain_test` no `pc-harness` e testes unitários de soma/cancelamento A/B.
- **Comando de verificação:** `./scripts/verify.sh DSP-02`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 1 objeto; unit tests PASS; `verify_dsp.py chain`: `peak=0.5453`, `rms_dry=0.19226`, `rms_wet=0.18142`, `latency_ms=0.27`).
- **Próximo passo:** Iniciar `DSP-03` (bloco `NoiseGate`).

### [2026-12-08] `DSP-01` — Iteração 1/6
- **Hipótese / Ação:** Bootstrap do workspace C99 freestanding: `core-dsp/include/{dsp_types.h,dsp_math.h,dsp_chain.h}`, `core-dsp/src/dsp_chain.c`, `core-dsp/tests/test_core_dsp.c` e `pc-harness/src/{wav_io.h,wav_io.c,main.c}` (passthrough + CLI `render`/`bench`). Corrigida precisão de `dsp_sinf` com termo `x^9`.
- **Comando de verificação:** `./scripts/verify.sh DSP-01`
- **Resultado:** PASS (`exit 0`; `pi32v2` cross-compile + `nm`: OK 1 objeto; unit tests PASS; `verify_dsp.py passthrough`: `peak=0.5862`, `rms_dry=0.19226`, `rms_wet=0.19226`, `latency_ms=0.0`).
- **Próximo passo:** Iniciar `DSP-02` (cadeia livre 16 slots + split paralelo A/B).

### [2026-12-08] `HW-01d` — Iteração 1/6
- **Hipótese / Ação:** Instalação local da toolchain oficial JieLi Linux x86-64 em `tools/jieli-toolchain/` (`tools/` adicionado ao `.gitignore`), disassembly de `app.bin`/`usb_hid_ota.bin` via `common/bin/objdump` e smoke test C99 freestanding `f32` em `out/hw01d_smoke/dsp_smoke.c` compilado para `pi32v2`.
- **Comando de verificação:** `clang -target pi32v2 -mcpu=r3 -std=c99 -ffreestanding -O2`, `pi32v2/bin/ld`, `objdump -d -mcpu=r3`, `nm`, e `./scripts/verify.sh HW-01`
- **Resultado:** PASS — Toolchain `jieli-linux-toolchains-20260730.1` (`Clang/LLVM 4.0.1`, GNU `ld 2.26.51`) validada; `app_head514.elf` e `ota_head512.elf` desmontados com `0` `<unknown>` em `-mcpu=r3` (incluindo instruções FPU `3f e5` em `app.bin` `0x1807ff4c`); `dsp_smoke.elf` com `0` símbolos indefinidos/libc/soft-float/soft-double, `9` ops FPU hardware `(f)` no loop biquad de 64 amostras e `dsp_smoke.bin` (`240` B) gerado.
- **Próximo passo:** **PARAR no portão `[HITL]`** aguardando fotos da PCB (`HW-02`) e decisão humana sobre C99 vs. Rust em `core-dsp` antes da Fase 2.

### [2026-12-08] `HW-01c` — Iteração 1/6
- **Hipótese / Ação:** Análise estática 100% *read-only* de `out/hw01b_unpacked/flash/app.bin` e `out/hw01b_unpacked/usb_hid_ota.bin` via `scripts/inspect_appbin.py` (stdlib Python) e consolidação em `docs/APPBIN_HARDWARE_CLUES.md`.
- **Comando de verificação:** `python3 scripts/inspect_appbin.py` e `./scripts/verify.sh HW-01`
- **Resultado:** PASS — ISA **`pi32v2` (`q32s`)** confirmada (`54` cargas 48-bit `0xffc0..0xffef` nos primeiros 4 KB de `app.bin` e `88` em `usb_hid_ota.bin`, regs `usp`/`ssp`/`reti`/`rets`, `DBG_Q32S_*`); **`WL83(AC792N)`** SDK `[wifi_video_master] tag 2024-09-24` sobre **`uC/OS`**, **dual-core** (`cpu1_run...`, `DBG_CPU0/1`), **FPU HW** (`fpu_*_err`), caches L1/L2; áudio interno `ALNK`/`AUDIO_DAC`/`AUDIO_ADC`/`TDM`/`FFT`/`EQ`/`SRC`/`wl83_usb_audio.c` (`u32(48000)` `4x`, `u32(44100)` `9x`); gráfico `LVGL` + `JLVG` + `DMA2D` + `IMB`/`PAP`; `66` caminhos `*.c/*.h` em `app.bin` + `2` em `usb_hid_ota.bin`; `0` nomes literais de codec externo, controlador LCD ou `IO_PORT*`.
- **Próximo passo:** **PARAR no portão `[HITL]` (`HW-02`)** aguardando fotos da PCB e decisão de Go/No-Go da toolchain (`pi32v2` vs. Rust `core-dsp`).

### [2026-12-08] `HW-01b` — Iteração 1/6
- **Hipótese / Ação:** Desempacotamento e análise estrutural 100% *read-only* de `firmware_dump/MK300.fwsc` via `scripts/unpack_jlufw.py` (stdlib Python), gravando artefatos extraídos apenas em `out/hw01b_unpacked/` e consolidando em `docs/FW_STRUCTURE_REPORT.md`.
- **Comando de verificação:** `python3 scripts/unpack_jlufw.py firmware_dump/MK300.fwsc --out out/hw01b_unpacked` e `./scripts/verify.sh HW-01`
- **Resultado:** PASS — Wrapper de `20` bytes removido (`stripped.ufw` = `1,359,648` B); cabeçalho `JLUFW` decodificado (`chip=AC792N`, `ver=0x22ec`, `crc=0x2e8d` MATCH); `10/10` entradas `JLUFW` com CRC-16/XMODEM MATCH usando LFSR `0x1021` (`0xFFFF` nos diretórios e `((addr>>2)^0x980F)` nos payloads); `flash.bin` interno decodificado (`isd_config.ini` `0xfc57` MATCH: `SYS_CLK=360MHz`, `SDRAM_MODE=1` [DDR1] `8M@250MHz`, `LZ4_ENABLE=0`; `app.bin` `1,298,752` B `CRC=0x5c05` MATCH, `H=7.9972->7.1195`, strings `WL83(AC792N)`, `uC/OS`, `MK300_076`, `[NAM] boot A2-Lite` e efeitos MK-300); `ota.bin` (`27,982` B) descomprimido via 10 chunks LZ4 para `usb_hid_ota.bin` (`39,200` B), revelando apenas `CRC-16` (`25x`), `KEY` 16-bit (`3x`) e `VID`/`PID` (`0` ocorrências de `RSA`/`ECDSA`/`SIGN`/`CERT`/`EFUSE`/`SHA`/`AES` no loader OTA).
- **Próximo passo:** **PARAR no portão `[HITL]` (`HW-02`)** aguardando foto da PCB e decisão humana.

### [2026-12-08] `HW-01` — Iteração 1/6
- **Hipótese / Ação:** Triagem estática 100% *read-only* de `firmware_dump/MK300.fwsc` via `scripts/triage_fwsc.py` (stdlib Python) e consolidação de evidências literais em `docs/FW_TRIAGE_REPORT.md`.
- **Comando de verificação:** `./scripts/verify.sh HW-01` (com `.venv/bin` no `PATH` para geração inicial de fixtures em `fixtures/`)
- **Resultado:** PASS (`exit 0` — `PASS: HW-01 (relatorio gerado; aguarde gate HITL HW-02)`). Métricas literais: `1359668` bytes, SHA-256 `ae52fe4d60f40f36e840c82cf9c0b5d05b00a71ce9d24b908b225a7ee89585b9`; entropia em 332 blocos de 4 KB: min `5.106298` (`0x00143000`), média `7.895896`, max `7.959172` (`0x00045000`), `5` blocos `< 7.0`, `10` entre `7.0..7.8`, `317` `> 7.8`; assinaturas literais `hAC792N_STORY` (`0x00000423`), config SDRAM/clock (`0x00006106..0x00006364`), `usb_hid_ota.bin` (`0x001450c4`), `Sinco-Midi` / `Jieli Technolog` / `USB Composite Devic` (UTF-16LE em `0x0014b365..0x0014b60c`) e trailer `JLUFW` (`0x0014bf24`).
- **Próximo passo:** **PARAR no portão `[HITL]` (`HW-02`)** aguardando foto da PCB (SoC, Flash SPI, SDRAM/PSRAM, Codec de áudio, driver LCD) e aprovação humana.

<!-- Modelo de entrada:
### [YYYY-MM-DD] <ID_DEMANDA> — Iteração N/6
- **Hipótese / Ação:** ...
- **Comando de verificação:** `./scripts/verify.sh <ID>`
- **Resultado:** PASS / FAIL (colar métricas principais)
- **Próximo passo:** ...
-->
