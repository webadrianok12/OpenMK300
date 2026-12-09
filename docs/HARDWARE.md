# HARDWARE.md — Especificação Factual de Hardware da M-VAVE MK-300

> **Escopo e Método (`HW-02`):** Este documento consolida o conhecimento factual do hardware da M-VAVE MK-300 **sem abertura física da carcaça**, exclusivamente a partir da engenharia reversa *read-only* do firmware oficial (`firmware_dump/MK300.fwsc`, `isd_config.ini`, `isd_config_offline`, `app.bin`, `usb_hid_ota.bin`), da validação da toolchain `pi32v2` (`HW-01`..`HW-01d`) e do comportamento externo observado no dispositivo.
>
> **Regra Anti-Alucinação:** Tudo o que não possui evidência literal nos artefatos analisados está marcado explicitamente na Seção 3 como **Lacuna em Aberto**. Nenhum pino, registrador, CI ou endereço não comprovado foi inferido.

---

## 1. Evidências Confirmadas no Firmware e Toolchain

### 1.1 SoC, Arquitetura e Toolchain
| Item | Evidência Factual | Fonte |
|---|---|---|
| **SoC / Plataforma** | JieLi **`AC792N`** / **`WL83`** (`WL83(AC792N) setup_arch`, `CAC792N SDK on branch [wifi_video_master] tag 2024-09-24`) | `app.bin`, `JLUFW` |
| **ISA / CPU** | **`pi32v2` (`q32s`)**, dual-core ativo (`cpu0` + `cpu1`), caches `L1`/`L2` (`l1i`, `l1d`, `l2i`, `l2d`), MMU Flash (`sfc0`/`sfc1`) | `app.bin`, `usb_hid_ota.bin` |
| **FPU em Hardware** | **`fprev1`** (`float` / `f32` nativo em hardware, ex.: `r0 = r0 * r1 (f)`, handlers `fpu_*_err`). `double` gera *soft-double* em `-mcpu=r3` | `app.bin`, `HW-01d` |
| **Toolchain Validada (GO)** | `tools/jieli-toolchain/jieli-linux-toolchains-20260730.1/` (`Clang/LLVM 4.0.1`, GNU `ld 2.26.51`) com `-target pi32v2 -mcpu=r3 -std=c99 -ffreestanding -fno-builtin` | `docs/TOOLCHAIN_REPORT.md` |
| **RTOS do Firmware Oficial** | **`uC/OS`** (`os_core.c`, `os_task.c`, `os_api.c`) | `app.bin` |

### 1.2 Clocks e Mapa de Memória (`isd_config.ini` / `isd_config_offline`)
- **Clocks configurados:**
  - Cristal/Oscilador (`OSC_FREQ`): **`24 MHz`** (`24000000`)
  - Clock do sistema (`SYS_CLK`): **`360 MHz`** (`360000000`)
  - Clock de barramento lento (`LSB_CLK`): **`60 MHz`** (`60000000`, `HSB_DIV = 2`)
  - Clock do controlador Flash SPI (`SFC_CLK`): **`96 MHz`** (`96000000`)
- **Memória RAM / SDRAM:**
  - **SDRAM habilitada (`ENABLE_SDRAM=1`):** **`SDRAM_MODE=1` (DDR1)** a **`250 MHz`** (`SDRAM_CLK=250000000`), tamanho **`8 MiB`** (`SDRAM_SIZE=8388608`).
  - **Endereçamento observado:** SDRAM mapeada em **`0x18000000`** (`ENTRY=0x18000120` para `app.bin`; `usb_hid_ota.bin` carregado em `0x18000000`).
  - **SRAM interna:** stacks iniciais (`usp`/`ssp`) de `app.bin` apontam para **`0x00104f2c`**; periféricos/MMIO observados na faixa **`0x00fe0xxx`**.
- **Flash SPI NOR (`FLASH_SIZE=8M`, `NEW_FLASH_FS=YES [单备份模式]`):**
  - Espaço total de **`8 MiB`** (`0x000000`–`0x7fffff`), partições declaradas:
    - `PRCT`: `0x000000` (`1,327,104` B / `0x144000`) — contém `uboot.boot`, `isd_config.ini`, `app.bin`, `cfg_tool.bin`
    - `VM`: `0x146000` (`344,064` B) — armazenamento não-volátil (variáveis/configurações)
    - `BTIF`: `0x19a000` (`4,096` B)
    - `SNAPSHOT`: `0x19b000` (`294,912` B)
    - `GAME`: `0x1e3000` (`135,168` B)
    - `USR`: `0x204000` (`2,863,104` B) — recursos/arquivos do usuário
    - `STYLEUSER`: `0x4bf000` (`131,072` B)
    - `DRUMUSER`: `0x4df000` (`131,072` B)
    - `DRUMNOTE`: `0x4ff000` (`3,145,728` B)
    - `key_mac`: `0x7ff000` (`4,096` B)

### 1.3 Subsistemas de Áudio, USB, Gráficos e Controles
- **Áudio e DSP no SoC (`app.bin`):**
  - Módulos integrados confirmados na tabela `DBG_*` do `WL83`: `DBG_AUDIO_DAC`, `DBG_AUDIO_ADC`, `DBG_ALNK` (Audio Link / I2S), `DBG_TDM`, `DBG_PLNK`, `DBG_HADC`, `DBG_ANC`, `DBG_FFT`, `DBG_EQ`, `DBG_SRC`, `DBG_SRC_SYNC`, `DBG_DMA_COPY`.
  - Taxas de amostragem presentes no binário: **`48000 Hz`** (`0xbb80`, `4x`) e **`44100 Hz`** (`0xac44`, `9x`).
  - Driver USB Audio: `wl83_usb_audio.c`.
- **USB-MIDI, BLE e Wi-Fi:**
  - Driver USB-MIDI: `wl83_usb_midi.c`; descritores UTF-16LE **`Sinco-Midi`**, **`Jieli Technology`**, **`USB Composite Device`**; interface `MIDIStreaming` (`bInterfaceClass=0x01`, `bInterfaceSubClass=0x03`, `bNumEndpoints=2`, `VID=0x4c4a`, `PID=0x4155` no loader OTA), **Bulk IN `EP4` (`0x84`, `wMaxPacketSize=64`)** e **Bulk OUT `EP4` (`0x04`, `wMaxPacketSize=64`)**, SIE/DMA `0x00fd1142..0x00fd1148` / `0x00fc5d44..0x00fc5d50` (detalhes em `docs/FW_DRIVER_DISCOVERY.md` §5).
  - Pilha Bluetooth/BLE (`DBG_BT`, `DBG_BT_BLE`, `DBG_BT_BREDR`) e Wi-Fi (`DBG_WF_SDC`, `DBG_WF_SDD`).
- **Gráficos e Display:**
  - Pilha gráfica: **`LVGL`** + **`JLVG`** (GPU) + **`DMA2D`** + barramentos **`IMB` / `IMD` / `PAP`** (`ctrl_display`).
- **Controles e Funcionalidades Externas Observadas:**
  - Strings confirmadas em `app.bin`: `Btn1`..`Btn5`, `Dial3`, `PEDAL1`, `PEDAL2`, `TAP FS4 / MIDI`, `Comb Key`, `[NAM] boot A2-Lite`, `tuner_task`, `LOOPER`, `MIDI CC GUIDE`.
  - Comportamento externo observado no equipamento: tela LCD colorida de 3.5", 3 encoders/dials giratórios sob a tela, botões/footswitches frontais, entradas de pedal de expressão e porta USB-C com enumeração `Sinco-Midi` + USB Audio.

### 1.4 Empacotamento `.fwsc` / `JLUFW` e Loader OTA (`usb_hid_ota.bin`)
- **Formato `.fwsc`:** container `JLUFW` (`1,359,648` B) precedido por um wrapper de **20 bytes** inseridos nos offsets `47 + 48*k` (`k = 0..19`).
- **Ofuscação e CRC:** cabeçalho e payloads ofuscados por LFSR de 16 bits (`0x1021`) com seed `0xFFFF` (diretórios) e `((addr >> 2) ^ 0x980F)` (blocos de 32 B em `app_area_head` / `app.bin`), validados por **CRC-16/XMODEM** (`scripts/unpack_jlufw.py` validou 10/10 entradas do `JLUFW`).
- **Segurança no loader OTA (`usb_hid_ota.bin`, `39,200` B via 10 chunks LZ4):** valida entradas por **CRC-16**, **chave de 16 bits (`user key`)** e **`VID`/`PID`** (`ufw_head_check` + `flash.bin`); rotina de apagamento/escrita SPI NOR (`0x00fe0280`/`0x00fe0228`/`0x00fe0414` + `vm_sfc` `0x00fe0200`) confirmada usando `WREN` (`0x06`), `RDSR1` (`0x05`) e comandos `0x81` (**página `256` B**), `0x20` (**setor `4096` B**), `0xD8` (`64 KiB`) e `0xC7`. **Zero** ocorrências de strings `RSA`, `ECDSA`, `ED25519`, `SIGN`, `CERT`, `EFUSE`, `AES` ou `SHA` no binário do loader OTA. Enumera como `Sinco-Midi` (`VID=0x4C4A`, `PID=0x4155`, `EP4 IN 0x84` / `EP4 OUT 0x04`).

---

## 2. Decisão de Arquitetura e Toolchain (`Go/No-Go`)

- **Veredito:** **GO** para **`core-dsp/` em C99 freestanding** compilado nativamente para o `pc-harness` e de forma cruzada com `clang -target pi32v2 -mcpu=r3` para `fw-mk300/`.
- **Evidência:** `core-dsp/` já compila 9 objetos `pi32v2` (`scripts/verify.sh`) com **0 símbolos indefinidos**, **0 chamadas libc/malloc** e **0 instruções soft-float/soft-double** (FPU hardware `f32` ativa).

---

## 3. Lacunas Sem Evidência Literal (Sem Abertura da PCB)

Os itens abaixo **não possuem evidência textual** nos binários analisados e permanecem desconhecidos sem inspeção física da placa ou engenharia reversa profunda de código de máquina/MMIO:

1. **Codec de Áudio (Externo vs. Interno):** Há **0** menções literais a CIs externos (`es8388`, `es8311`, `ak4*`, `cs42*`, `wm89*`, `tlv320`). Em `FW-11`/`FW-12`, a varredura exaustiva das páginas MMIO, das `33` tabelas de ponteiros em `rodata`, da seção SRAM (`0x18139334` → `0x00100000`) e dos callers de `IIC` (`0x00fc3a00`, usado no display `480×320×2` `0x4B000`) e `GPADC` (`0x00fc4000`) não localizou endereços MMIO literais ou ISRs de `ALNK`, `AUDIO_ADC` ou `AUDIO_DAC`. Permanece `OPEN` se a MK-300 usa conversores internos ou codec externo via `ALNK`/I2S, bem como os pinos/MCLK/DMA de áudio.
2. **Controlador e Pinagem do LCD 3.5":** Há **0** menções literais a controladores (`ili9*`, `st77*`, `gc9*`, `rm6*`, `nt35*`, `hx83*`) ou resolução literal (`480x320`, `320x240`). Sabe-se apenas o uso de `LVGL` + `JLVG` + `DMA2D` + `IMB`/`PAP`.
3. **Mapeamento de GPIOs e ADC:** Há **0** ocorrências literais de `IO_PORT*`. Não há pinout confirmado de `Btn1..5`, footswitches (`FS1..FS4`), `Dial1..3`, `PEDAL1/2` (`GPADC`) ou LEDs.
4. **Identificação Física de Memórias:** Part numbers reais do chip Flash NOR SPI (8 MiB) e da DDR1 (8 MiB, integrada ou externa) não são identificáveis sem leitura física/JEDEC ID.
5. **Mask-ROM e `uboot.boot`:** `uboot.boot` (`23,552` B) usa máscara LFSR variável por bloco e não foi deofuscado. A ausência total de trava de eFuse/Secure Boot em Mask-ROM ou `uboot.boot` só pode ser confirmada após deofuscação de `uboot.boot` ou teste controlado com confirmação explícita.

---

## 4. Regras Obrigatórias para a Frente de Firmware (`fw-mk300/`)

1. **Bloqueio de Flash/Escrita:** **NUNCA** executar gravação ou flash via USB, serial ou SPI sem confirmação humana explícita.
2. **Restrições de Áudio em Tempo Real:** `48000 Hz`, `f32` estrito, blocos de 32 ou 64 amostras, zero `malloc`/locks/I/O dentro de `process` / `process_sample`.
3. **Orçamento de Memória:** Respeitar a separação entre SRAM interna (caminhos críticos de áudio e stacks `uC/OS`) e SDRAM DDR1 (`0x18000000`, `8 MiB`, modelos `.nam` / IRs / buffers gráficos), medindo consumo real antes de linkar a imagem final.
4. **Requisito Futuro — Roteamento / Mixer de Áudio (`XLR L/R`, `P10 L/R` e Áudio `USB`):**
   - **Objetivo funcional:** Permitir roteamento independente ou mixagem/balanço interno entre fontes e saídas físicas (por exemplo, áudio `USB` direcionado para `P10 L/R` e sinal do instrumento processado direcionado para `XLR L/R`, ou mistura configurável tipo mixer).
   - **Condicionante de silício (`OPEN`):** A separação independente entre `XLR L/R` e `P10 L/R` depende da confirmação futura de canais DAC/`ALNK`/DMA independentes no hardware da MK-300 (se compartilham o mesmo par estéreo analógico na PCB ou se possuem canais/codecs separados).
   - **Status:** Caminho físico de áudio permanece **`OPEN`** (`FW-11`/`FW-12`) e gravação física permanece **`NO-GO`**; nenhuma alteração em `core-dsp/` ou `fw-mk300/` de áudio será feita antes dessa confirmação.
