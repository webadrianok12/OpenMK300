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

---

## 5. Descoberta *Read-Only* Avançada (`FW-11`)

> **Escopo (`FW-11`):** Disassembly `pi32v2` (`objdump -d -mcpu=r3`) integral de `app.bin` (`0x18000120`, `485.486` linhas) e `usb_hid_ota.bin` (`0x18000000`, `15.386` linhas), além da inspeção das 8 entradas auxiliares de `MK300.fwsc`. **Zero gravação física (`NO-GO`); zero alteração em `core-dsp/`.**

### 5.1 USB-MIDI Físico (`wl83_usb_midi.c` + `midi.c`)

- **`CONFIRMED` — Endpoints Bulk IN/OUT e `wMaxPacketSize`:**
  - Tanto `usb_hid_ota.bin` (`0x18007d48`, montado em `0x18000502..0x18000576`) quanto `app.bin` (`0x180f9250..0x180f926c`, registrado em `0x1809ddbc`) usam exatamente os mesmos endpoints Bulk na interface `MIDIStreaming` (`bInterfaceClass=0x01`, `bInterfaceSubClass=0x03`):
    - **Bulk IN:** `bEndpointAddress = 0x84` (**`EP4 IN`**), `bmAttributes = 0x02` (`Bulk`), **`wMaxPacketSize = 64`** (`0x0040`), `CS_ENDPOINT`: `05 25 01 01 08` (`EmbMIDIJack = 8`).
    - **Bulk OUT:** `bEndpointAddress = 0x04` (**`EP4 OUT`**), `bmAttributes = 0x02` (`Bulk`), **`wMaxPacketSize = 64`** (`0x0040`), `CS_ENDPOINT`: `05 25 01 01 01` (`EmbMIDIJack = 1`).
- **`CONFIRMED` — Registradores USB SIE / DMA:**
  - Base USB SIE: `0x00fd1000` (`0x00fd1006`, `0x00fd1008`, `0x00fd1020` FIFO EP0).
  - Registradores de Endpoint (`0x00fd1100 + ep*0x10`, observados em `0x1809df2a` de `app.bin` e `0x18000a30`/`0x18000b76` de `usb_hid_ota.bin`):
    - **`0x00fd1142` (`EP4 TXCSR`)**
    - **`0x00fd1146` (`EP4 RXCSR`)**: bit `0` (`0x01`) = `RxPktRdy`; bit `3` (`0x08`) = `DataError` (`RXCSRP(H)_DataError`)
    - **`0x00fd1148` (`EP4 RXCOUNT`)**: contagem de bytes recebidos (`h[r0+2]`)
  - Controlador/DMA USB (`0x00fc5800`..`0x00fc5dxx` e `0x00fd2000`): **`0x00fc5d44`** (`EP4 TX DMA`, `0x18000b80`), **`0x00fc5d50`** (`EP4 RX DMA`, `0x18000a3a`/`0x18000e0c`), `0x00fd2050`/`0x00fd2054` (`0x1809dd92`).
- **`CONFIRMED` — Caminho RX/TX até `[SYSEX]` / `SYSEX_SNAP` (`app.bin`):**
  - `0x1809ddbc` (`uac midi set interface_hander`) configura `EP4 IN` (`0x84`, `64` B, buffer SRAM `0x00107550`, callback `0x1809deb4`) e `EP4 OUT` (`0x04`, `64` B, buffer SRAM `0x001075d0`, callback `0x1809e08c`).
  - `0x1809e08c` lê o pacote de `EP4 OUT` (`call 0x1809c05e`), desempacota Event Packets USB-MIDI de 4 bytes (CIN `0x00..0x0F`, tratando SysEx CIN `0x04`/`0x05`/`0x06`/`0x07`/`0x0F` e marcadores `0xF0`/`0xF7`) em fluxo MIDI contínuo e grava no `lbuf` (`0x181390d4`) em `0x1809e1aa`.
  - O despachante `[SYSEX]` (`0x1808d708`) valida marcadores, Manufacturer ID e checksum, roteando para handlers de componente como `SYSEX_SNAP` (`0x18066d00`, `ctrl_id1` `0, 1, 8, 12`).

### 5.2 Subsistemas de Áudio (`ALNK`, `AUDIO_ADC`, `AUDIO_DAC`) e Periféricos Auxiliares

- **`CONFIRMED` — Taxa `48000 Hz` em FPU HW, I2C (`IIC`) e `GPADC`:**
  - `app.bin` usa `48000.0f` (`0x473b8000`, ex. `0x18075586`, `0x18076c4c`) e `1/48000.0f` (`0x37aec33e` em `0x18076bb2`) em rotinas DSP com FPU hardware `(f)`, além da tabela `44100`/`48000`/`16000`/`32000` (`0x18109ddc`) e `12288000`/`11289600` (`0x18109ddf`/`0x18109df3`).
  - **I2C (`IIC`) ativo:** controlador em **`0x00fc3a00`** com ISR dedicada em `0x1808bd5a` (estados `2..6`, registradores `+12`, `+16` buffer, `+20` len).
  - **`GPADC` ativo:** controlador em **`0x00fc4000`** (`+4` dado) com ISR em `0x1808be9e` (varredura de canais `0..7`, filtragem exponencial `x - (x>>4)`, salvando canais `3` e `6` em `[r6+r5<<2]`).
  - **Outros blocos MMIO mapeados:** `0x00fc1900` (UART ISR `0x1809d800`), `0x00fc2600`/`0x00fc2700`/`0x00fc2800` (SPI0/1/2; ISR `0x180a5894`), `0x00fc7300` (varredura de matriz de teclas ISR `0x1808cd40`), `0x00fc7400`/`0x00fc7500` (GPIO), `0x00fc3900` (LEDC + `0x00fc7504`), `0x00fc4900` (CRC-16 HW), `0x00fe0900`/`0x00fe0b00` (clocks `360/240 MHz`), `0x00fe1500` (AES HW), `0x00fc7100` (NVIC/IRQ), `0x00fc0300` (WDT ISR `0x180bf78c`), `0x00fc0800` (Timers ISRs `0x180bfa50`..`0x180bfd6e`).
- **`OPEN` — Caminho Físico de Áudio (`ALNK` vs. `AUDIO_ADC`/`AUDIO_DAC`):**
  - Varredura exaustiva das 59 páginas MMIO (`0x00fc0000..0x00ffffff`) e de `0x00e00000..0x00fbffff` em `app.bin` **não** identificou endereços MMIO literais nem ISR atribuíveis a `ALNK`, `AUDIO_ADC` ou `AUDIO_DAC` (`DBG_ALNK`/`DBG_AUDIO_DAC`/`DBG_AUDIO_ADC` em `0x18108f0c..0x18108f23` pertencem apenas à tabela de debug do barramento `WL83`).
  - Permanece **`OPEN`** se o áudio da MK-300 usa conversores internos ou codec externo via `ALNK`/I2S + I2C (`0x00fc3a00`), bem como os registradores DMA/ISR e pinos/MCLK exatos.

### 5.3 `SFC` / `XIP`, `.fwsc` (8 Entradas Auxiliares) e Rota de Recuperação OTA (`usb_hid_ota.bin`)

- **`CONFIRMED` — Controlador `SFC` / `SPI0` (`0x00fe0200`..`0x00fe0414`):**
  - Tabela de bases SPI em `usb_hid_ota.bin` (`0x18007840`): `[0]=0x00fe0280` (`SPI0/SFC`), `[1]=0x00fc2600`, `[2]=0x00fc2700`, `[3]=0x00fc2800`.
  - Em `usb_hid_ota.bin` (`0x1800197e..0x18001b40` e `0x180026b4`):
    - **`0x00fe0280`** (`+0` CON: `0x28` enable, `0x8000` `PENDING`, `0x4000` `CLR_PND`, `0x1000` `DIR`; `+4` BAUD `div-1`; `+8` BUF).
    - **`0x00fe0228`** (`0x1800194e`, `0x18001ae2`): porta I/O da Flash (`+0` OUT, `+4` DIR, `+8` DIE, `+16` PU, `+24` PD; bits `0=CS`, `1=DO`, `4=CLK`, `5=DI`).
    - Sequência de escrita/apagamento: `WREN` (`0x06`, `0x180019f0`), comando (`0x81` página `256` B, `0x20` setor `4096` B, `0xD8` bloco `64 KiB`, `0xC7` chip) + endereço 24-bit, seguido de polling `RDSR1` (`0x05`, bit `0` BUSY em `0x18001a26`).
  - Em `app.bin` (`vm_sfc.c` `0x1805e17c..0x1805e1ca`):
    - **`0x00fe0200`** (`SFC0_CON`): limpa bit `3` (`&= ~0x8`), grava `[0x00fe0210]` e `[0x00fe0214] = 0x0bffffff`, e restaura bit `3` (`|= 0x8`), protegido por trava entre núcleos (`cnum` + `0x00103ee8`) para evitar conflito XIP/cache entre `cpu0` e `cpu1`.
    - **`0x00fe0404`** (`0x1805e038`: `|= 0x800`, `|= 0x10`) e **`0x00fe0414`** (`usb_hid_ota.bin` `0x18005bce`: desloca/insere bits `[31:3]`).
- **`CONFIRMED` — Validação `.fwsc` / `.ufw` e Papel das 8 Entradas Auxiliares:**
  - `ufw_head_check` (`0x18007530`, `0x1800894a`) valida CRC-16 do header `JLUFW`, `user key` de 16 bits (`0x18006d40`), `VID`/`PID` (`0x180080d9`/`0x18008059`), `fs_version`, `flash_sec_align` (`offset_coeff_4k`), `flash.bin` head CRC, posição/head de `uboot`, `sys_cfg` (`isd_config.ini`) e `app_dir_head`/`app.bin` CRC (`0x180096f0`).
  - Das 10 entradas do `.fwsc` oficial, `usb_hid_ota.bin` (`05_ota.bin`, carregado em `0x18000000` para executar o OTA) consome `00_flash.bin` (e `user_api.bin` / `otp_cfg` se presentes); as demais auxiliares (`02_uboot.version`, `03_isd_config_offli`, `04_v_ota.bin` [`OTA_LOADER-@20240806`], `06_script.ver` [`AC792N-v0.01-cfg_tool-v0.10`], `07_farg.cfg`, `08_blimit.bin` [`JLe...`], `09_tail.bin` [`JLUFW`]) são metadados/verificadores do empacotador host (`JLUFW`).
- **`CONFIRMED` / `OPEN` — Rota de Recuperação OTA (`VID=0x4C4A`, `PID=0x4155`):**
  - `CONFIRMED`: `usb_hid_ota.bin` (`midi.c` `0x18008cd2`, `usb_setup.c` `0x1800981c`) enumera com `VID=0x4C4A`, `PID=0x4155`, string `Sinco-Midi` (`0x18007be2`) e endpoints **`EP4 IN (0x84)` / `EP4 OUT (0x04)`** de `64` B (`0x18007d48`). Em `app.bin`, `usb_hid_ota.bin` integra a tabela de loaders de `update.c` (`0x180ff2b6`).
  - `OPEN`: O gatilho físico exato de entrada no modo OTA sem abrir a carcaça (`Comb Key` / `POWER_PIN` em `0x18007942` no `uboot.boot`) permanece **`OPEN`** pois `uboot.boot` segue ofuscado.

---

## 6. Descoberta *Read-Only* de Caminho de Áudio Indireto e Gatilho OTA (`FW-12`)

> **Escopo (`FW-12`):** Auditoria estática *read-only* sobre tabelas de ponteiros em `rodata`, callers de `IIC`/`GPADC`, código copiado para SRAM interna (`0x18139334` → `0x00100000`), `00_flash.bin`, `uboot.boot.raw`, `isd_config.bin`/`03_isd_config_offli` e `update.c` em `app.bin`. **Zero gravação física (`NO-GO`); zero alteração em `core-dsp/`.**

### 6.1 Caminho de Áudio / Tabelas Indiretas (`app.bin`)

- **`CONFIRMED` — Tabelas de Ponteiros e Rotinas em SRAM (`0x00100000`):**
  - Varredura de `rodata` (`0x180f7000..0x18138000`) identificou **`33` tabelas de ponteiros de função** (`>= 4` entradas):
    - **`0x180ff73c..0x180ff870`** (`12` tabelas de `5` entradas): *vtables* dos blocos DSP de áudio em software (`0x180b08e0..0x180b4858` e `0x180e5120..0x180e52d0`, operando com `44100.0f`/`48000.0f` e FPU HW `(f)`).
    - **`0x180f8ca8`** (`0x180a1ae4`): ringbuffer / `DBG_SRC_SYNC` de `1024` amostras com ajuste adaptativo de taxa (`r0 += r0 >> 8`).
  - **Callers de `IIC` (`0x00fc3a00`) e `GPADC` (`0x00fc4000`):**
    - `IIC` (`0x00fc3a00`) é chamado por `0x1808d3d8..0x1808d464` (`0x1808d01c` tabela de init `0x18100ff8` [`35` cmds] / `0x1808cfee` escrita de `0x4B000` = `307.200` B [`480×320×2` RGB565]), confirmando uso em **display/painel** e não em codec de áudio.
    - `GPADC` (`0x00fc4000`) é inicializado no canal `7` em `0x180984a0` (junto ao `SPI2` `0x00fc2800` em `0x180984be`) e varre canais `0..7` na ISR `0x1808be9e`.
  - **Código em SRAM (`0x18139334..0x1813d260` → `0x00100000`):** contém apenas `SFC`/`SPI0` (`0x00fe0200`/`0x00fe0280`/`0x00fe0228`), DDR1 (`0x00fc6814`), cache (`0x00ff0500`/`0x00ffe400`) e energia (`0x00fc0100`).
- **`OPEN` — `ALNK`, `AUDIO_ADC` e `AUDIO_DAC`:**
  - Não há evidência literal de registradores MMIO, DMA ou ISR para `ALNK`, `AUDIO_ADC` ou `AUDIO_DAC` nem em `app.bin` nem na seção copiada para SRAM (`0x00100000`); o caminho físico de áudio (codec externo vs. interno) permanece **`OPEN`**.

### 6.2 Gatilho de Entrada no Modo OTA (`uboot.boot` / `00_flash.bin` / `app.bin`)

- **`CONFIRMED` — Estrutura `00_flash.bin`, `isd_config` e `update.c` (`app.bin`):**
  - `00_flash.bin`: cabeçalho Flash de `32` B (`0x0000..0x001F`: `0.01`, `AC792N_STORY`), bloco `0x0020..0x009F` (`128` B) e `uboot.boot.raw` a partir de `0x00a0`.
  - `03_isd_config_offli`: `PID=AC792N_STORY;`, `VID=0.01;`, `FORCE_4K_ALIGN=YES;`, `DOWNLOAD_MODEL=SERIAL;`, `SERIAL_SEND_KEY=YES;`, `BEFORE_LOADER_WAIT_TIME=150;`.
  - `app.bin` (`0x1805f4d6..0x1805f52e`, `update.c`): percorre tabela de `11` entradas de `18` B (`[u16 type_id][char name[16]]`) em **`0x180ff200`** buscando **`0x5a0d` (`"usb_hid_ota.bin"` em `0x180ff2b4`)** no cabeçalho de `512` B (validado por `crc16` de `30` B + `memcmp` de `16` B).
  - `usb_hid_ota.bin` (`0x18005b5a..0x18005b9a`): executa atraso de `200.000` (`0x18005b60`), `"update_reset"` (`0x18007a39`) e `cpu_reset` (`0x180004a2`).
- **`OPEN` — Gatilho Físico em `uboot.boot`:**
  - `uboot.boot.raw` (`23.552` B em `00_flash.bin +0x00a0`) segue ofuscado com máscara variável por bloco; a condição física exata (`POWER_PIN` em `0x18007942`, `Comb Key` ou flag em RAM/RTC) que força o `uboot.boot` a entrar diretamente em `usb_hid_ota.bin` (`VID=0x4C4A`, `PID=0x4155`) sem carregar `app.bin` permanece **`OPEN`**.
