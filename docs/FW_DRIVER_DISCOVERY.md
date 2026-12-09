# FW_DRIVER_DISCOVERY.md — Descoberta *Read-Only* para Drivers `AC792N` (`FW-06`)

> **Escopo e Método (`FW-06`):** Análise estática 100% *read-only* sobre `out/hw01b_unpacked/00_flash.bin`, `out/hw01b_unpacked/flash/app.bin` (`1.298.752` B, VMA `0x18000120`), `out/hw01b_unpacked/usb_hid_ota.bin` (`39.200` B, VMA `0x18000000`) e relatórios existentes (`docs/HARDWARE.md`, `docs/FW_STRUCTURE_REPORT.md`, `docs/APPBIN_HARDWARE_CLUES.md`, `docs/TOOLCHAIN_REPORT.md`).
>
> **Regra Anti-Alucinação:** Nenhum pino, registrador ou bitfield foi inventado. Cada item está classificado como **`CONFIRMED`** (evidência literal/disassembly observada) ou **`ASSUMPTION / OPEN`** (lacuna a resolver nas etapas `FW-07..FW-09` sem abrir a carcaça). **Gravação física permanece `NO-GO`.**

---

## 1. Flash / SFC e Preservação de Boot (`FW-07`)

### 1.1 Evidências `CONFIRMED`
- **Layout físico de `00_flash.bin` (`PRCT`):**
  - `0x000000..0x005F4F` (`24.400` B não-`0xFF`): contém `uboot.boot` (com assinatura `AC792N_STORY` em `+0x10`) e `isd_config.ini` (`+0x5CA0..+0x5F4F`, CRC-16/XMODEM `0xfc57`).
  - `0x006000..0x00603F`: diretório `SYD` (`app_area_head` + entrada `app.bin`, ofuscados com LFSR `((off >> 2) ^ 0x980F)`).
  - `0x006120..`: payload `app.bin` ofuscado com `((addr >> 2) ^ 0x980F)`.
- **Granularidade de apagamento (`usb_hid_ota.bin`, `0x1800272a..0x180027e4`):**
  - Disassembly `pi32v2` da rotina de apagamento (`ota_erase`) confirma alinhamento por **página de `256` B** (comando SPI NOR **`0x81`**, `uextra(addr, p:8, l:4)`) até alinhar em `4096` B, seguido de **setor de `4096` B (`4 KiB`)** (comando SPI NOR **`0x20`**).
  - Strings literais associadas em `usb_hid_ota.bin`: `[FS_V2_UPDATE]ERASE_API:addr-%x len:%x align_bytes:%x` (`0x1800646b`), `page erase len 0` (`0x18006900`), `sector erase len 0` (`0x18006930`), `flash_app_area_head adrr:%x` (`0x180064ab`).
- **Camada `vm_sfc.c` e MMIOs na área (`app.bin`):**
  - Caminho literal `.../wl83/vm/vm_sfc.c` (`0x180fc9f9`, XREF em `0x1805e148`), `norflash` (`0x18109878`, XREF em `0x18016150`), `sfc0 mmu exception` / `sfc1 mmu exception` (`0x18109436..0x18109449`).
  - Na região de `vm_sfc` (`0x1805d000..0x1805f000`), há cargas imediatas `imm32` para endereços MMIO `0x00fe0200` (`0x1805e198`), `0x00fe0224` (`0x1805d620`) e `0x00fe0404` (`0x1805e038`). Em `usb_hid_ota.bin` observam-se `0x00fe0228` e `0x00fe0414`.
- **Partições `VM` e `USR` (`HARDWARE.md` §1.2):**
  - `VM`: `0x146000` (`344.064` B = `84 × 4096` B).
  - `USR`: `0x204000` (`2.863.104` B = `699 × 4096` B).
  - Ambas são múltiplos exatos de `4096` B, compatível com o comando `0x20` observado.

### 1.2 Estratégia de Preservação de Boot (`FW-07`)
- **Invariante obrigatória:** Nunca apagar nem sobrescrever `0x000000–0x005FFF` (`uboot.boot` + `isd_config.ini`).
- **Para imagem offline / atualização de aplicação:** partir do `00_flash.bin` oficial (`0x000000–0x005FFF` preservado), regenerar apenas o diretório `SYD` em `0x006000` (`app_area_head` + `app.bin` com novo tamanho e CRC-16/XMODEM) e gravar o novo `app.bin` ofuscado a partir de `0x006120`, mantendo `cfg_tool.bin` e `key_mac` (`0x7FF000`) intactos.
- **Para persistência em runtime (`FwFlashOps`):** `fw_hal_flash_write_allowed()` e `fw_flash_region_allowed()` já restringem escritas às partições `VM` e `USR`.

### 1.3 `ASSUMPTION / OPEN` (`FW-07`)
- Mapeamento exato de cada registrador/bitfield do controlador `SFC` (`0x00fe02xx` / `0x00fe04xx`) para leitura, escrita por página (`256` B) e apagamento (`0x20` / `0x81`) em `app.bin`/`usb_hid_ota.bin` (requer disassembly completo das rotinas chamadas por `0x1800277e` / `0x180027cc` em `usb_hid_ota.bin` e `0x1805e048` em `app.bin`).
- Confirmação de exclusão mútua entre acesso `SFC` (escrita em `VM`/`USR`) e execução XIP/MMU de `sfc0`/`sfc1` (se `app.bin` roda 100% da SDRAM `0x18000120`, a contenção de cache/XIP na Flash pode ser evitada, a confirmar).

---

## 2. Startup, Clock, SDRAM e Áudio `48 kHz` (`FW-08`)

### 2.1 Evidências `CONFIRMED`
- **Sequência de entrada de `app.bin` (`0x18000120..0x18000256`, disassembly `pi32v2`):**
  1. `0x18000124..0x1800012a`: inicializa `sp` (`usp`) e `ssp` em `0x00104f2c` (SRAM interna).
  2. `0x18000130`: `call 0x18000292` (rotina inicial de cache/arquitetura).
  3. `0x18000144..0x1800018e`: configura descritor em SRAM (`0x0011fd70`) e aciona controlador MMIO em `0x00fe0e00` (`[r0+0] |= 0x1`, `[r0+4]=r3`, `[r0+0] |= 0x40`, `|= 0x100`, `csync`, aguarda bit 7 `[r0+0] & 0x80`).
  4. `0x18000192..0x18000250`: copia/zera seções entre SDRAM (`0x18139334`, alias uncached `0x1c136b00`) e SRAM (`0x00100000`, `16.172` B), depois salta (`0x18000256`) para a inicialização C/RTOS (`WL83(AC792N) setup_arch`).
- **Clocks (`isd_config.ini` + `app.bin` `0x180fdaad`):**
  - `OSC_FREQ = 24 MHz`, `SYS_CLK = 360 MHz`, `HSB_DIV = 2`, `LSB_CLK = 60 MHz`, `SFC_CLK = 96 MHz`, `SDRAM_MODE = 1 (DDR1) @ 250 MHz`, `SDRAM_SIZE = 8 MiB` (`0x18000000`).
  - String de diagnóstico em `app.bin`: `sys_clk = %d, %s_clk = %d, hsb_clk = %d, lsb_clk = %d, sfc_clk = %d, eva_clk = %d gpu_clk = %d`.
  - Nota crítica: quem configura inicialmente PLL/SDRAM antes de carregar `app.bin` em `0x18000120` é o estágio `uboot.boot` + `isd_config.ini`.
- **Subsistemas de Áudio e Taxa `48 kHz`:**
  - Módulos internos confirmados na tabela `DBG_*`: `DBG_ALNK` (`0x18108f08`), `DBG_AUDIO_DAC` (`0x18108f11`), `DBG_AUDIO_ADC` (`0x18108f1f`), `DBG_TDM`, `DBG_PLNK`, `DBG_HADC`, `DBG_ANC`, `DBG_FFT`, `DBG_EQ`, `DBG_SRC`, `DBG_DMA_COPY`.
  - Tabela de taxas em `app.bin` (`0x18109ddc..`): `44100` (`0xac44`), **`48000` (`0xbb80`)**, `16000` (`0x3e80`), `32000` (`0x7d00`), além de seleção direta `44100` vs `48000` em `0x1800fcd6` / `0x1800fce0`.
  - **Zero** menções a codecs externos (`es8388`, `es8311`, `ak4*`, `cs42*`, `wm89*`, `tlv320`).

### 2.2 `ASSUMPTION / OPEN` (`FW-08`)
- Endereços MMIO exatos e sequência de registradores de `AUDIO_ADC`, `AUDIO_DAC`, `ALNK` e canais DMA/ISR de áudio em `app.bin`.
- Tamanho físico do buffer DMA de áudio no firmware oficial (no `core-dsp/`/`fw-mk300/` o contrato fixo é `48000 Hz`, `f32`, blocos de `32` ou `64` amostras).
- Confirmação se a MK-300 usa `AUDIO_ADC`/`AUDIO_DAC` internos do `AC792N` ou codec externo via `ALNK`/I2S (lacuna `HARDWARE.md` §3 item 1).

---

## 3. USB-MIDI (`Sinco-Midi`) e Controles (`FW-09`)

### 3.1 Evidências `CONFIRMED`
- **Descritores USB e `Sinco-Midi`:**
  - Em `usb_hid_ota.bin`:
    - Device Descriptor (`0x18007b4c`): `12 01 10 01 00 00 00 40 4a 4c 55 41 00 01 01 02 00 01` → USB 1.1 (`0x0110`), `EP0 MPS = 64` (`0x40`), `VID = 0x4c4a` (`JL`), `PID = 0x4155` (`UA`).
    - String Descriptor UTF-16LE (`0x18007be2`): `16 03 ...` = **`Sinco-Midi`**.
    - MIDIStreaming Interface (`0x18007aea`): `09 04 00 00 02 01 03 00 00 07 24 01 00 01 41 00` (`bNumEndpoints = 2`, `bInterfaceClass = 0x01` Audio, `bInterfaceSubClass = 0x03` MIDIStreaming, CS `MS_HEADER` `wTotalLength = 0x0041` [`65` B]), montada dinamicamente em `0x18000502..0x1800056e` (`midi.c`, `72` bytes de descritor de configuração com AudioControl + MIDIStreaming + IN/OUT Jacks + Bulk IN/OUT).
  - Em `app.bin`:
    - Mesmo cabeçalho `MIDIStreaming` (`09 04 00 00 02 01 03 00 00 07 24 01 00 01 41 00` em `0x180f8234`), além de `AudioControl` (`0x180f7862`) e `AudioStreaming` (`0x180fb354`, `0x180fb388`) para `wl83_usb_audio.c` (`USB Composite Device`).
    - Driver `wl83_usb_midi.c` (`0x0fc888`), `descriptor.c` (`0x0fd18c`) e handler `uac midi set interface_hander` (`0x1809dadc`).
    - MMIO na área de `uac midi`: `0x00ffc600` (`0x1809d7fd`).
- **Pilha SysEx oficial (`app.bin`, `0x180fa830..0x180fba40`):**
  - Mensagens literais confirmam parser SysEx com validação de marcadores (`0xF0`/`0xF7`), Manufacturer ID (`Invalid manufacturer ID: %02X %02X`), checksum (`Checksum error: calc=0x%02X, recv=0x%02X`), despacho por `Component ID` e operações `SYSEX_SNAP` (`save`, `switch`, `swap`, `save+flash`).
  - No firmware customizado (`fw-mk300/`), o protocolo já padronizado com o `web-editor/` é `0xF0 0x7D 0x4D 0x4B ... 0xF7` + `CRC-16/CCITT-FALSE` via `FwTransportOps`.
- **Controles e Pedal de Expressão (`app.bin`):**
  - Strings literais: `PEDAL1`, `PEDAL2`, `Pedal 1 A/B`, `Pedal 2 A/B`, `Press PARA to start pedal calibration`, `Lift pedal fully then press PARA`, `#00FF00 Pedal Filter Threshold#`, `DBG_GPADC` (`0x18108fa1`), `Btn1..Btn5`, `Dial3`, `TAP FS4 / MIDI`.

### 3.2 `ASSUMPTION / OPEN` (`FW-09`)
- Números exatos de endpoints Bulk IN/OUT e registradores de EP/FIFO USB (`ep0 TXCSRP_TxPktRdy busy`, `RXCSRP(H)_DataError`) em `wl83_usb_midi.c` / `usb_setup.c` (necessário disassembly completo de `0x18000500..0x18001500` em `usb_hid_ota.bin` e `0x1809d700..0x1809dc00` em `app.bin`).
- Canal exato do `GPADC` / pino de `PEDAL1` e `PEDAL2` e mapeamento GPIO de `Btn1..5` / `Dial1..3` (permanece `OPEN` em `HARDWARE.md` §3 item 3).

---

## 4. Resumo de Prontidão para `FW-07..FW-09`

| Demanda | O que ficou `CONFIRMED` em `FW-06` | O que falta resolver em `FW-07..FW-09` |
|---|---|---|
| `FW-07` (Flash/SFC + Boot) | `0x000000–0x005F4F` = boot/config; `0x006000` = `SYD`; `0x81` (256 B) e `0x20` (4096 B); `VM`/`USR` múltiplos de 4096 B; MMIOs `0x00fe02xx`/`0x00fe04xx` | Disassembly completo dos comandos SFC e checagem de conflito XIP/MMU |
| `FW-08` (Startup/Clock/Áudio) | `sp`/`ssp=0x00104f2c`, `0x00fe0e00`, `48000 Hz`, `DBG_ALNK`/`AUDIO_DAC`/`AUDIO_ADC`, PLL/SDRAM via `uboot`+`isd_config` | Registradores exatos de `ALNK`/`AUDIO_DAC`/`AUDIO_ADC` + DMA/ISR |
| `FW-09` (USB-MIDI + Pedal) | Descritor `MIDIStreaming` (`01/03`, 2 EPs), `Sinco-Midi`, `VID=0x4c4a PID=0x4155` (OTA), `DBG_GPADC` | Registradores USB EP Bulk IN/OUT (`wl83_usb_midi.c`) e canal `GPADC` de `PEDAL1`/`2` |
