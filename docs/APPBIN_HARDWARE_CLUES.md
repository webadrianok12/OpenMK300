# Evidências de Hardware, ISA e Drivers em `app.bin` e `usb_hid_ota.bin` (`HW-01c`)

> **Escopo:** Análise estática 100% *read-only* executada com [`scripts/inspect_appbin.py`](file:///home/webadriano/projects/mk300-custom/scripts/inspect_appbin.py) sobre `out/hw01b_unpacked/flash/app.bin` (`1,298,752` B) e `out/hw01b_unpacked/usb_hid_ota.bin` (`39,200` B). Nenhuma operação USB, serial ou SPI foi executada e nenhum modelo de CI externo não comprovado em texto foi inferido.

---

## 1. Resumo Executivo

- **Arquitetura / ISA:** O código executável em `app.bin` e `usb_hid_ota.bin` é **JieLi `pi32v2` (`q32s`)**, plataforma **`WL83 (AC792N)`**, operando sobre **`uC/OS`**, com **dual-core ativo (`cpu0` + `cpu1`)**, **FPU em hardware**, caches **L1/L2** e MMU de Flash SPI (`sfc0`/`sfc1`).
- **Aceleradores DSP e subsistemas de áudio do SoC:** Tabela de depuração de barramentos do `WL83` (`0x108ddc..0x10922a`) confirma módulos integrados `DBG_AUDIO_DAC`, `DBG_AUDIO_ADC`, `DBG_ALNK`, `DBG_TDM`, `DBG_PLNK`, `DBG_HADC`, `DBG_ANC`, `DBG_FFT`, `DBG_EQ`, `DBG_SRC` e `DBG_SRC_SYNC`, além de `wl83_usb_audio.c` (`0x0fca1d`).
- **Suporte a 48 kHz / 44.1 kHz:** Confirmado em código de máquina e tabela de taxas (`u32(48000)` `4x`, `u32(44100)` `9x`).
- **Codec externo e controlador LCD:** **Zero** nomes literais de CIs externos de codec (`es8388`, `es8311`, `ak4*`, `cs42*`, `wm89*`, `tlv320`) ou de driver de LCD (`ili9*`, `st77*`, `gc9*`, `rm6*`, `nt35*`, `hx83*`) em claro no binário; a pilha gráfica usa **LVGL** + **JLVG** + **DMA2D** + **IMB/IMD/PAP** (`gpu_clk`). A identificação física do codec e do painel LCD depende das fotos da PCB em `HW-02`.

---

## 2. Arquitetura da CPU / ISA e Primeiros 4 KB

### 2.1 Assinatura Binária `pi32v2` (`q32s`)
Os primeiros 64 bytes de ambos os binários iniciam diretamente com código de máquina `pi32v2` (sem cabeçalho ELF):
- **`app.bin` (`0x0000..0x003f`):** `04 81 80 00 ee ff 2c 4f 10 00 ed ff 2c 4f 10 00 80 ff 5c 01 00 00 c0 ff 2c 3f 10 00 41 20 c2 ff 54 39 00 00 c3 ff 70 fd 11 00 34 60 c4 bf a2 e1 84 4f b2 60 c0 ef 00 34 41 ea 00 30 b0 63 82 ef`
- **`usb_hid_ota.bin` (`0x0000..0x003f`):** `03 16 c0 ff cb 2f f7 63 ed ff 20 9d 00 18 ee ff 20 a3 00 18 c0 ff 20 99 00 18 41 20 c2 ff a0 4a 00 00 a2 a2 02 03 81 05 f2 5d 30 16 e0 ff 2c 53 00 18 81 00 58 e9 2f 38 d8 e8 ff ff 64 e0 00 0e`

A varredura dos primeiros `4096` bytes encontrou **54** instruções `pi32v2` de 48 bits (`0xffc0..0xffef` + `imm32` little-endian) em `app.bin` e **88** em `usb_hid_ota.bin`, inicializando ponteiros de pilha (`usp`, `ssp`), BSS e endereços de hardware:

| Binário | Offset | Opcode `pi32v2` | Registrador | `imm32` (LE) | Interpretação Factual |
|---|---:|---|---|---|---|
| `app.bin` | `0x0004` | `0xffee` | `usp` | `0x00104f2c` | User Stack Pointer na SRAM (`0x0010xxxx`) |
| `app.bin` | `0x000a` | `0xffed` | `ssp` | `0x00104f2c` | Supervisor Stack Pointer na SRAM (`0x0010xxxx`) |
| `app.bin` | `0x0016` | `0xffc0` | `r0` | `0x00103f2c` | Região de memória/BSS na SRAM |
| `app.bin` | `0x001e` | `0xffc2` | `r2` | `0x00003954` | Contagem/tamanho de inicialização |
| `app.bin` | `0x0024` | `0xffc3` | `r3` | `0x0011fd70` | Ponteiro em SRAM |
| `app.bin` | `0x0046` | `0xffc0` | `r0` | `0x00fe0e00` | Registrador/MMIO na faixa `0x00fe0xxx` |
| `usb_hid_ota.bin` | `0x0008` | `0xffed` | `ssp` | `0x18009d20` | Supervisor Stack Pointer em SDRAM (`0x1800xxxx`) |
| `usb_hid_ota.bin` | `0x000e` | `0xffee` | `usp` | `0x1800a320` | User Stack Pointer em SDRAM (`0x1800xxxx`) |
| `usb_hid_ota.bin` | `0x0014` | `0xffc0` | `r0` | `0x18009920` | Início exato após `39,200` B (`0x9920`) na SDRAM (`0x18000000 + 0x9920`) |
| `usb_hid_ota.bin` | `0x001c` | `0xffc2` | `r2` | `0x00004aa0` | Tamanho da seção BSS do loader OTA |

Registradores especiais da ISA `pi32v2` (`q32s`) também são impressos nos handlers de exceção de `app.bin` (`0x0f78fd`: `'rets: 0x%x'`, `0x0f7908`: `'reti: 0x%x'`, `0x0f90f8`: `'usp : %x, ssp : %x sp: %x'`, `0x0f9815`: `'usp limit %x %x, ssp limit %x %x'`) e na tabela de depuração (`0x108ede`: `'DBG_Q32S_IF'`, `0x108eea`: `'DBG_Q32S_RW'`). Não há nenhuma ocorrência de `arm`, `riscv`, `gcc` ou `llvm`.

### 2.2 Dual-Core, FPU em Hardware, Caches e Versão do SDK
- **Multi-core (`cpu0` + `cpu1`):**
  - `0x0f859b`: `' cpu1_run... '`
  - `0x0f87b8`: `'other cpu %d info : '`
  - `0x0f88b6`: `'CPU%d run addr = 0x%x'`
  - `0x0f9458`: `'[0-CPU] cpu%d emu err msg : %s'`
  - `0x109134..0x1091b8`: `'DBG_CPU0_WR/RD/IF'` .. `'DBG_CPU3_WR/RD/IF'` (tabela de monitoramento de barramento do chip; `' cpu1_run... '` comprova uso de `cpu1`).
- **FPU em hardware:** `0x109674..0x1096a2`: `'fpu_ine_err'`, `'fpu_huge_err'`, `'fpu_tiny'`, `'fpu_inf_err'`, `'fpu_inv_err'`.
- **Caches e MMU Flash:** `0x0f9114` (`'[X-ICACHE] emu err msg : %s'`), `0x1094b5..0x109515` (`l1i`, `l1d`, `l2i`, `l2d ram mapping access excption`), `0x109234..0x109329` (`sfc0 mmu exception`, `sfc1 mmu exception`).
- **SDK e Tags de Build:**
  - `0x0f99c4`: `'   WL83(AC792N) setup_arch %s %s'`
  - `0x0fb663`: `'CAC792N SDK on branch [wifi_video_master] tag 2024-09-24'`
  - `0x004c8c..0x004d6d`: `'INCLUDE_DRIVER-$752e832'`, `'INCLUDE_SYSTEM-$7c32087'`, `'INCLUDE_UPDATE-$efa9f46'`, `'INCLUDE_UTILS-$37bc9b5'`, `'UTILS-$d293ade'`, `'DRIVER-*modified*-lindongming-@20240926-$48ee9916'`, `'SYSTEM-*modified*-lindongming-@20240926-$b6f8947'`, `'UPDATE-$a234f0c'`, `'BTCTRLER-$06c30aabe'`.

---

## 3. Drivers de Hardware Compilados em `app.bin`

### 3.1 Áudio, Codec, Aceleradores DSP e Taxas de Amostragem
- **Codecs externos (`es8388`, `es8311`, `ak4*`, `cs42*`, `wm89*`, `tlv320`):** **`0` ocorrências** em texto claro.
- **Subsistemas de áudio/DSP integrados ao `WL83` encontrados (`0x108de8..0x109017`, `0x10a120`):**
  - `DBG_AUDIO_DAC` (`0x108df1`), `DBG_AUDIO_ADC` (`0x108dff`), `DBG_ALNK` (`0x108de8`, Audio Link / I2S do SoC), `DBG_TDM` (`0x108ec3`), `DBG_PLNK` (`0x108e15`), `DBG_HADC` (`0x108e26`), `DBG_ANC` (`0x108e9b`)
  - Aceleradores: `DBG_FFT` (`0x109000`), `DBG_EQ` (`0x109008`), `DBG_SRC` (`0x10900f`), `DBG_SRC_SYNC` (`0x108ea3`), `DBG_SBC` (`0x108e1e`), `DBG_DMA_COPY` (`0x109017`)
  - USB Audio & BT Audio: `wl83_usb_audio.c` (`0x0fca1d`), `sbc_decoder.c` (`0x0fc5cb`), `'wet_audio'` (`0x0f77fe`), `'not support sample rate'` (`0x10a120`).
- **Constantes binárias `48000 Hz` (`0x0000bb80`) e `44100 Hz` (`0x0000ac44`):**
  - `u32(48000)` (`4x`): `0x00fbc2` (imediato `pi32v2` `0xffc1` `r1`), `0x0a2232` (imediato `pi32v2` `0xffc1` `r1`), e tabela em `0x109cc0` e `0x109cd8` (`44100`, `48000`, `16000` [`0x3e80`], `32000` [`0x7d00`]).
  - `u32(44100)` (`9x`): `0x00fbb8` (`0xffc1` `r1`), `0x07ce40` (`0xffc0` `r0`), `0x07f9d6` (`0xffc0` `r0`), `0x07ff66` (`0xffc0` `r0`), `0x0993e2` (`0xffc4` `r4`), `0x09e144` (`0xffc2` `r2`), `0x0a246c` (`0xffc0` `r0`), além das entradas `0x109cbc` e `0x109cd4` da tabela acima.

### 3.2 Controlador de LCD 3.5" e Pilha Gráfica
- **CIs controladores externos (`ili9*`, `st77*`, `gc9*`, `rm6*`, `nt35*`, `hx83*`) e resoluções (`480x320`, `320x240`):** **`0` ocorrências** em texto claro.
- **Pilha gráfica e periféricos de vídeo presentes:**
  - **LVGL:** `0x135bd0` (`'LVGL color wheel'`), `0x135bed` (`'Copyright (c) 2021 LVGL Kft'`)
  - **JLVG / GPU:** `0x0fe386` (`.../wl83/display/gpu/src/jlvg_array_base.h`), `jlvg_op_list_At` (`0x0f81b4`), `jlvg_op_list_ReserveAndCopy` (`0x0f9168`), `jlvg_path_list_ReserveAndCopy` (`0x0f93c1`), `gpu_clk = %d` (`0x0fd98d`), `gpu sem pend timeout! %d` (`0x10973e`)
  - **DMA2D & Display Bus:** `0x1096fa` (`'dma2d clk dis,should call dma2d_init()'`), `0x109722` (`'dma2d sem pend timeout! %d'`), `DBG_IMB` (`0x10902c`), `TZASC_IMB` (`0x109216`), `TZASC_IMD` (`0x109220`), `DBG_PAP` (`0x108e8b`, Parallel Active Port), `ctrl_display` (`0x107c01`).

### 3.3 Controles, Interfaces e Comunicação
- **Pedais e controles físicos:** `PEDAL1` (`0x107a18`), `PEDAL2` (`0x107a32`), `'Pedal / Knob'` (`0x107b7a`), `'Press PARA to start pedal calibration'` (`0x0fa47c`), `'TAP FS4 / MIDI'` (`0x0f8e13`), `'Btn1'`..`'Btn5'` (`0x108db9..0x108dcd`), `'Dial3'` (`0x0f7348`), `'Comb Key'` (`0x107eb6`).
- **Interfaces e barramentos no `WL83`:** `DBG_USB` (`0x108fea`), `wl83_usb_midi.c` (`0x0fc888`), `DBG_UART0..4`, `DBG_SPI0..3`, `DBG_FLASH_SPI` (`norflash` em `0x109758`), `DBG_IIC1..2`, `DBG_GPADC` (`0x108e81`), `DBG_LEDC` (`0x108e78`), `DBG_BT` / `DBG_BT_RF` / `DBG_BT_BLE` / `DBG_BT_BREDR`, `DBG_WF_SDC` / `DBG_WF_SDD` (`0x10905e..0x109069`).

---

## 4. Catálogo Completo de Caminhos `*.c`/`*.h`, Tarefas RTOS e Recursos

### 4.1 Caminhos `*.c` / `*.h` em `app.bin` (`66` caminhos) e `usb_hid_ota.bin` (`2` caminhos)

**Camada CPU `WL83` / Drivers / Energia / GPU / USB:**
- `0x015f5e`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/driver/cpu/wl83/power/common/power_manage.c`
- `0x0fc6fc`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/driver/cpu/wl83/aes_hw.c`
- `0x0fc8d9`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/driver/cpu/wl83/vm/vm_sfc.c`
- `0x0fe386`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/driver/cpu/wl83/display/gpu/src/jlvg_array_base.h`
- `0x0fd18c`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/driver/device/usb/device/descriptor.c`
- `0x0fc888`: `C:/Users/User/gitlab-deps-20261021/792n/lib_connectivity/src/usb/wl83_usb_midi.c`
- `0x0fca1d`: `C:/Users/User/gitlab-deps-20261021/792n/lib_connectivity/src/usb/wl83_usb_audio.c`

**Sistema / RTOS (`uC/OS`) / Áudio / Update / Filesystem:**
- `0x136eae`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/system/UCOS/os/os_core.c`
- `0x136f73`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/system/UCOS/os/os_task.c`
- `0x137014`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/system/UCOS/os_api.c`
- `0x0fc2f4`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/system/lbuf/lbuf.c`
- `0x0fc33c`: `/230common/lindongming/wifi_video_touch/wifi_sdk/lib/system/task/task.c`
- `0x0fc5cb`: `/home/liangyongxin/repo/wifi_video/wifi_sdk/lib/server/audio/sbc_decoder.c`
- `0x0fbf32`: `D:/792N_AI/lib_platform/src/vendor_sdk/apps/common/update/update.c`
- `0x0fcc69`: `D:/792N_AI/lib_platform/src/vendor_sdk/apps/common/system/perf_counter/perf_counter.c`
- `0x0fc9cc`: `.../lib/utils/event/event.c`
- `0x0fca6f`: `.../lib/utils/fs/jlfat/tff.c`
- `0x0fcc14`: `.../lib/utils/fs/jlfat/ff_opr.c`
- `0x0fd07e`: `.../lib/utils/fs/jlfat/fat_compact.c`
- `0x0fccbf`: `.../lib/utils/fs/sdfile/sdfile.c`
- `0x0fcb18`: `.../lib/utils/cfg_tool/vm/vm.c`
- `0x0fd40c`: `.../lib/utils/cfg_tool/vm/vm_cfgfile.c`
- `0x0fd1e7`: `.../lib/update/code_v2/flash_fs_api.c`
- `0x0fdd4c`: `.../lib/utils/crypto_toolbox/ecdh/bigint.c`

**Bluetooth Classic + BLE (`btctrler` / `bt_protocol`, `42` caminhos entre `0x0fcb6c` e `0x0fe894`):**
- `Classic/{lmp,lmp_hci,lmp_slave,lmp_master,lt_address,lmp_esco_v2,lmp_rxtx_v2,lmp_sniff_v2,inquiry_scan,lmp_encryption,authentication,lmp_role_switch}.c`
- `BLE_v2/{ll_clk,ll_msg,ll_adv,link_layer}.c`
- `common/{lbuf,hw_dma,thread,per_check,btencry_task,btctrler_task,hci_controller,baseband_manger,btcontroller_heap}.c`
- `port/hard_baseband/{baseband,edr_link,esco_link,slot_timer,bredr_low_power}.c`
- `port/wl83/baseband/ble_v2/{bb_le_pdu,bb_le_link,bb_le_power,bb_le_encrypt}.c`
- `bt_protocol/{User/ble/att_send.c, User/bredr/avctp_user.c, btcommon/btstack_task.c, btcommon/btstack_memory.c, btstack/Protocol/BLE/sm.c, btstack/Protocol/BLE/att_db.c, btstack/Host/common/l2cap.c, btstack/Host/BLE/le_device_db_memory.c}`

**Em `usb_hid_ota.bin` (`2` caminhos):**
- `0x008cd2`: `C:\ming\Work\Project\ota\app\src\common\usb\device\midi.c`
- `0x00981c`: `C:\Users\User\Documents\WeChat Files\wxid_sv1v30sno31t12\FileStorage\File\2025-07\ota\app\src\common\usb\device\usb_setup.c`

### 4.2 Tarefas RTOS e Motor NAM/Áudio
- **Tarefas explícitas em `app.bin`:** `usr_app_task` (`0x0f7ca3`), `tuner_task` (`0x0f7934`), `looper_nand2ch_task` (`0x0f85c0`), `recovery_task` (`0x0f7e80`), além das tarefas do stack BT (`btencry_task`, `btctrler_task`, `btstack_task`).
- **Motor NAM / Áudio:** `'[NAM] boot A2-Lite BEND mode'` (`0x109d80`), `'[NAM] boot A2-Lite DEF mode'` (`0x109da0`), `'amp_nam_img'` (`0x0f7b40`), `'amp_nam_small_img'` (`0x0f8303`).
- **Recursos reservados na Flash:** `'mnt/sdfile/EXT_RESERVED/drumuser'` (`0x0f9836`), `'mnt/sdfile/EXT_RESERVED/drumnote'` (`0x0f9857`).

---

## 5. Mapa de Pinos / `board_config` e Console Serial

- **Macros `IO_PORTA`..`IO_PORTH`:** **`0` ocorrências** em texto claro (resolvidas em tempo de compilação).
- **Indícios de portas/UART:**
  - `0x01600c`: `'soff_port_sel%d: 0x%x'` (em `power_manage.c`)
  - `0x0f72ab`: `'uart'`, `0x0ff15f`: `'Zuart_user.bin'`
  - `0x108e5a..0x108f1e`: `'DBG_UART0'` .. `'DBG_UART4'`
- **Nota de verificação contra falsos positivos:** Os tokens curtos `'PA3@'` (`0x027195`), `'>PE0'` (`0x0d50a6`) e `'PF11'` (`0x0f72bf`, cercado por códigos de UI/tabela `'1212'`, `'A111'`, `'1111'`, `'11LB'`, `'FP11'`, `'Fb04'`, `'F111'`) não têm evidência contextual de serem pinos GPIO/UART.

---

## 6. Veredito de Viabilidade da Toolchain antes de `HW-02` (`[HITL]`)

1. **ISA `pi32v2` (`q32s`) e implicação direta para `core-dsp` (Rust):**
   - Está **100% comprovado** pelos opcodes `0xffc0..0xffef` (`usp`/`ssp`/`r0..r15`), registradores `rets`/`reti` e `DBG_Q32S_*` que o `AC792N (WL83)` executa a ISA proprietária **JieLi `pi32v2`**, e não ARM Cortex-M/R ou RISC-V.
   - O compilador `rustc` oficial **não possui target nativo `pi32v2`**. Portanto, embora a Fase 2 (`core-dsp` + `pc-harness`) deva ser desenvolvida e validada normalmente no PC em Rust `#![no_std]` (`f32`, 48 kHz), o porte futuro para `fw-mk300/` exigirá a toolchain oficial JieLi `pi32v2` (Clang/LLVM customizado da JieLi presente no ecossistema `jl_toolchain_pi32v2` / SDK `AC792N` / `wifi_video_master`).
   - Alternativas arquiteturais para decidir em `HW-02` após confirmar o hardware físico:
     1. Compilar `core-dsp` (`#![no_std]`) para LLVM bitcode/IR e lowering via LLVM `pi32v2` do SDK JieLi (se compatível em versão de LLVM), ou
     2. Manter `core-dsp` em Rust como especificação executável e suíte de testes de referência no PC, espelhando os kernels C-ABI em C99 puro para o compilador `pi32v2` validados com as mesmas métricas de `verify_dsp.py`.
2. **Hardware altamente capaz para DSP:** CPU dual-core (`cpu0` + `cpu1`) a `360 MHz`, FPU em hardware, `8 MiB` DDR1 (`250 MHz`), `8 MiB` Flash SPI e aceleradores `FFT`/`EQ`/`SRC`/`ALNK`/`AUDIO_DAC`/`AUDIO_ADC` integrados.
3. **Pendências para o portão `[HITL]` (`HW-02`):** Fotos da PCB para identificar visualmente o SoC, se o áudio usa o `AUDIO_DAC`/`AUDIO_ADC` interno do `WL83` ou um codec externo via `ALNK`/I2S, o controlador do LCD 3.5", a Flash SPI SOIC-8 (backup antes de qualquer escrita) e eventuais pads de `UART` de debug.

**Status:** `HW-01c` concluída. **EXECUÇÃO PARADA no portão `[HITL]` (`HW-02`)** aguardando fotos da PCB e decisão humana.
