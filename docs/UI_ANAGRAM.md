# UI_ANAGRAM.md — Especificação da UI Minimalista Estilo Anagram para a MK-300 (`UI-01`)

> **Status de Hardware:** Gravação física na MK-300 mantida em **`NO-GO`**. Este documento define a especificação e a base de software da UI embarcada (`fw-mk300/include/fw_ui.h`, `fw-mk300/src/fw_ui.c`) **sem assumir controlador LCD, resolução física fixa ou pinos GPIO/ADC ainda não confirmados** (`docs/HARDWARE.md`, Seção 3).

---

## 1. Princípios de Design (Estilo Anagram Minimalista)

1. **Estética Escura de Alto Contraste para Palco:**
   - Fundo escuro profundo (`#0B0D10`), superfícies discretas (`#161A22`), tipografia clara (`#F4F6FA`) e destaque ativo em verde-menta (`#00E5A8`).
   - Foco em leitura instantânea a distância de palco, sem gradientes decorativos, sombras pesadas ou elementos supérfluos.
2. **Fluxo de Sinal Real (Somente Efeitos Ativos na Cadeia, com Bifurcação `A/B`):**
   - A tela principal (`FW_UI_VIEW_CHAIN`) exibe **exclusivamente** os blocos de efeito presentes na cadeia, omitindo `DSP_SLOT_EMPTY`, `DSP_SLOT_SPLIT`, `DSP_SLOT_MERGE` e `DSP_SLOT_TUNER` da lista de cards.
   - O afinador (`TUNER`) só aparece na visualização dedicada sob demanda (`FW_UI_VIEW_TUNER`).
   - Quando há divisão paralela `A/B`, ela é desenhada como **bifurcação visual real da linha de sinal** (trilha `A` paralela à trilha `B` entre linhas conectoras de entrada e soma), e não como blocos de texto `SPLIT` / `MERGE`.
3. **Cards Minimalistas (Sem Texto `ON`/`BYP`) + Preset e Cena (`1` a `4`):**
   - Cada card exibe o visual do bloco/pedal com estado **ATIVO** vs. **BYPASS** comunicado pela borda/LED de destaque (`#00E5A8`) e opacidade, sem textos redundantes `ON`/`BYP`.
   - O cabeçalho destaca o **Preset** (número + nome) e as cenas **`S1`..`S4`** integradas de forma limpa em moldura proporcional a `480×320`.
4. **Mapeamento dos 4 Footswitches e Janela Adaptativa:**
   - **Pontas (`FS1` / `FS4`):** navegam horizontalmente entre as janelas da cadeia exibida.
   - **Meio (`FS2` / `FS3`):** alternam `Active / Bypass` dos blocos em foco na janela atual, com indicação explícita `FS2`/`FS3` no bloco correspondente.
   - **Enquadramento por tipo/largura:**
     - **Blocos compactos/padrão:** **2 blocos** lado a lado (`FS2` = esquerdo, `FS3` = direito).
     - **Bloco longo (ex.: `Bass Synth`):** **1 bloco** em destaque para preservar legibilidade.
     - **Combo `AMP` + `CAB`:** `AMP` posicionado em cima (`FS2`) e `CAB` embaixo (`FS3`).
     - **Trecho `Split A/B`:** sempre pareado com **trilha A em cima** e **trilha B embaixo** (incluindo linha limpa `Direct A`/`Direct B` quando vazia), escalando de **`1+1`** (quando há blocos largos) ou **`2+2`** até o máximo de **`4+4`** blocos por janela sem barra de rolagem.
4. **Zero Indicador de Volume na Tela:**
   - **Proibido** exibir barra, medidor ou número de volume na tela da pedaleira.
   - O volume pós-cadeia é controlado exclusivamente pelo **pedal físico de expressão** (`fw_control_set_expr_pedal()`), mantendo a interface limpa.
5. **Afinador Sob Demanda (`TUNER_TELEMETRY`):**
   - A leitura do afinador (`tuner_freq_hz`, `tuner_cents`, `tuner_confidence`, `tuner_midi_note`, `tuner_active`) fica isolada na visualização dedicada **`FW_UI_VIEW_TUNER`**.
   - Acesso direto pelo **atalho `TUNER` no cabeçalho** da tela (ao lado de `S1..S4`) ou por **hold / long-press no footswitch** (`FS4` hold), com botão claro para retornar à cadeia.
   - Na tela principal da cadeia (`FW_UI_VIEW_CHAIN`), nenhum dado do afinador é desenhado, evitando poluição visual.

---

## 2. Arquitetura Desacoplada (C99 Freestanding + Backend Isolado)

A lógica da UI reside em `fw-mk300/` (`fw_ui.h` / `fw_ui.c`) compilada em **C99 freestanding** (`-target pi32v2 -mcpu=r3`, zero `malloc`, zero `libc`, zero *soft-float*), totalmente isolada de:
- `core-dsp/` (permanece intacto; a UI apenas lê `DspChain` e `FwAudioStats` e aciona `fw_control_*`).
- Drivers físicos de display e entrada (`LVGL` / `JLVG` / `DMA2D` / `IMB` / `PAP` ou simulador SDL2 no PC).

### 2.1 Abstração de Display (`FwUiDisplayOps`)
Qualquer backend (seja `LVGL`/`JLVG` no `AC792N` após confirmação de hardware, seja `SDL2`/framebuffer no PC) implementa apenas primitivas geométricas e de texto, informando `width` e `height` em tempo de execução:
- `begin_frame(ctx)`
- `fill_rect(ctx, x, y, w, h, rgb888)`
- `draw_rect(ctx, x, y, w, h, rgb888)`
- `draw_text(ctx, x, y, text, rgb888)`
- `end_frame(ctx)`

### 2.2 Abstração de Entrada (`FwUiInputEvent`)
Em vez de referenciar registradores ou pinos `IO_PORT*` não confirmados, botões físicos, encoders (`Dial1..3`) e footswitches enviam eventos lógicos para `fw_ui_handle_event(FwUiInputEvent evt)`:
- `FW_UI_EVT_PREV_BLOCK` / `FW_UI_EVT_NEXT_BLOCK` — navega apenas entre blocos não vazios.
- `FW_UI_EVT_TOGGLE_BYPASS` — alterna ativo/bypass do bloco selecionado via `fw_control_set_slot_bypass()`.
- `FW_UI_EVT_PREV_SCENE` / `FW_UI_EVT_NEXT_SCENE` / `FW_UI_EVT_SELECT_SCENE_1..4` — alterna Cena `1..4`.
- `FW_UI_EVT_PREV_PRESET` / `FW_UI_EVT_NEXT_PRESET` — alterna o índice/rótulo do Preset exibido.
- `FW_UI_EVT_TOGGLE_TUNER` — alterna entre `FW_UI_VIEW_CHAIN` e `FW_UI_VIEW_TUNER`.

---

## 3. Paleta de Referência (RGB888)

| Token | Hex | Uso |
|---|---|---|
| `FW_UI_COLOR_BG` | `0x0B0D10` | Fundo principal da tela |
| `FW_UI_COLOR_SURFACE` | `0x161A22` | Cartão de bloco / barra superior |
| `FW_UI_COLOR_TEXT` | `0xF4F6FA` | Texto primário (alto contraste) |
| `FW_UI_COLOR_MUTED` | `0x6E7787` | Texto secundário / bloco em bypass |
| `FW_UI_COLOR_ACTIVE` | `0x00E5A8` | Destaque de bloco ativo / cena ativa |
| `FW_UI_COLOR_BYPASS` | `0x2A313D` | Borda de bloco em bypass |
| `FW_UI_COLOR_SPLIT_A` | `0x38BDF8` | Indicador da via paralela `A` |
| `FW_UI_COLOR_SPLIT_B` | `0xF59E0B` | Indicador da via paralela `B` |
| `FW_UI_COLOR_TUNER_OK` | `0x22C55E` | Afinação centrada (`|cents| <= 2.0`) |
| `FW_UI_COLOR_TUNER_OFF` | `0xEF4444` | Afinação fora do centro |

---

## 4. Lacunas Pendentes para Ativação Física (`NO-GO`)

Antes de conectar esta camada ao LCD real da MK-300, permanecem pendentes (conforme `docs/HARDWARE.md`):
1. Confirmação do controlador LCD (`ILI9xxx` / `ST77xx` / etc.) e resolução física exata.
2. Mapeamento físico de pinos `IO_PORT*` para `Btn1..5`, `Dial1..3`, `FS1..4` e backlight.
3. Implementação do adaptador `FwUiDisplayOps` sobre `LVGL` / `JLVG` + `DMA2D` no `AC792N`.
