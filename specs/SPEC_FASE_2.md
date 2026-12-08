# SPEC_FASE_2 — Motor DSP Portável em C99 (`core-dsp`) e Protótipo UI

## Requisitos de Arquitetura (`core-dsp` + `pc-harness`)
- **`core-dsp/` (C99 freestanding `pi32v2`-ready):** headers em `core-dsp/include/`, fontes em `core-dsp/src/` e testes unitários em `core-dsp/tests/`. Compilação obrigatória em dupla via:
  1. Nativa no PC (`gcc -std=c99 -O2 -Wdouble-promotion -Wall -Wextra -Werror`) para o `pc-harness` e suíte unitária.
  2. Cruzada para o SoC alvo via `tools/jieli-toolchain/jieli-linux-toolchains-20260730.1/common/bin/clang -target pi32v2 -mcpu=r3 -std=c99 -ffreestanding -fno-builtin -O2`.
- **`DspChain`:** cadeia livre com `N = 16` slots fixos pré-alocados.
- Cada slot pode instanciar qualquer variante:
  `EMPTY`, `GAIN_EQ`, `NOISE_GATE`, `COMPRESSOR`, `SUB_OCTAVER`, `PITCH_SHIFTER`, `BASS_SYNTH`, `CAB_IR`, `AMP_NAM`, `TUNER`, `SPLIT`, `BRANCH_B`, `MERGE`.
- **Roteamento paralelo A/B:** suporte a bloco de split/merge em qualquer ponto da cadeia (ex.: `Gate -> Comp -> Split(A: Dry | B: SubOctaver) -> Merge(mix_b, invert_phase_b)`).
- **Auditoria freestanding e zero `double`/soft-float:** nenhuma função de `core-dsp/` pode conter `double`, `malloc`/`free`, libc (`<math.h>`, `<stdlib.h>`, `<stdio.h>`) ou emitir símbolos proibidos (`__adddf3`, `__muldf3`, `__addsf3`, `__mulsf3`, etc.) no `nm` do objeto `pi32v2`.

## Interface CLI do `pc-harness` (C99)
O binário `out/pc-harness` deve suportar ao menos:
```bash
pc-harness render --preset <passthrough|chain_test|gate|comp|octaver|pitch|synth|cab|nam|tuner> --in <input.wav> --out <output.wav>
pc-harness bench  --preset <octaver|chain_test|synth|cab|nam|tuner> --seconds 10
pc-harness live   --preset <octaver>   # apenas em DSP-11
```

## Especificação dos Blocos DSP e UI

### 1. `NoiseGate` (`DSP-03`)
- Histerese real: `open_threshold_db` > `close_threshold_db` (evita tremedeira no decay da nota).
- Parâmetros: `open_db`, `close_db`, `attack_ms`, `hold_ms`, `release_ms`, `floor_db`.
- Transições suavizadas em rampa linear/exponencial (zero *clicks*).

### 2. `Compressor` (`DSP-04`)
- Detector RMS/Peak com filtro passa-alta opcional no *sidechain* (`sc_hpf_hz`, ex.: 80–120 Hz) para não esmagar o ataque quando o subgrave (E1 = 41.2 Hz) bate forte.
- Parâmetros: `threshold_db`, `ratio`, `attack_ms`, `release_ms`, `makeup_db`, `sc_hpf_hz`, `mix`.

### 3. `SubOctaver` (`DSP-05` `[HITL]`) — Estilo Analógico (OC-2 / MXR)
Otimizado para contrabaixo (41 Hz a 250 Hz):
1. Ramo de detecção: filtro passa-baixa de 2ª/4ª ordem (~160–220 Hz) para isolar a fundamental.
2. Detector de cruzamento de zero (*zero-crossing*) com histerese + trava de período mínimo (evita falsos disparos em harmônicos).
3. Flip-flop digital gerando onda quadrada em `f0 / 2` (`Sub -1`) e `f0 / 4` (`Sub -2`).
4. Filtro passa-baixa musical na onda gerada (~180–350 Hz) para timbre redondo e gordo.
5. Multiplicação pelo *envelope follower* rápido do sinal seco (preserva a dinâmica da palhetada/pizzicato).
6. Parâmetros: `dry_level`, `sub1_level`, `sub2_level`, `tone_hz`.

### 4. `PitchShifter` (`DSP-06` `[HITL]`) — Monofônico (YIN + PSOLA)
- Detecção de período via algoritmo **YIN** (ou CMNDF) em janela adequada a graves (suportar até ~40 Hz).
- Síntese por overlap-add síncrono ao pitch (PSOLA / WSOLA) com janela Hann.
- Suporte a deslocamento em semitons (`-12` a `+12`, foco em `+12` oitava acima e `-1` a `-5` drop tuning) + controle `mix`.

### 5. `BassSynth` (`DSP-07` `[HITL]`) — Monofônico Analógico Virtual
- Tracking de fundamental + envelope do sinal de entrada.
- Oscilador Saw/Square com anti-aliasing **PolyBLEP** + sub-oscilador `-1` oitava (`-12` semitons).
- Filtro **Ladder** ressonante (4 polos, saturação suave) com cutoff modulado por envelope dedicado (`cutoff_hz`, `resonance`, `env_mod`, `decay_ms`, `sub_level`, `mix`).

### 6. `CabIR` (`DSP-08`) — Convolução de IR 48 kHz
- Motor de convolução particionada em `f32` (C99 freestanding, `48000 Hz`, compatível com `clang -target pi32v2 -mcpu=r3`).
- Baseado em **KissFFT** (C puro com buffers estáticos pré-alocados, zero `malloc`).
- Suporte a arquivos `.wav` de gabinetes do Tone3000 (ex.: `1024` a `2048` amostras em `48 kHz`).

### 7. `AmpNAM` (`DSP-09` `[HITL]`) — Inferência `.nam` Lite / Feather / Nano (Tone3000)
- Kernel enxuto em C99 puro (`f32`, zero `malloc`, zero `Eigen`, freestanding, compatível com `clang -target pi32v2 -mcpu=r3`).
- Compatível com arquiteturas leves do Tone3000 (**WaveNet / LSTM Lite/Nano**).
- Carregamento de pesos convertidos em array/binário compacto para teste no `pc-harness`.

### 8. `Tuner` (`DSP-10`) — Afinador Cromático de Alta Precisão para Contrabaixo
- Detector **YIN / MPM** em C99 puro (`f32`, zero `malloc`, freestanding, compatível com `clang -target pi32v2 -mcpu=r3`).
- Faixa de detecção: **28 Hz a 1000 Hz** (precisão `< ±1 cent` no `E1 = 41.2 Hz` e `B0 = 30.8 Hz`).
- Retorno de nota + desvio em *cents* + confiança (*confidence*).
- Modo `Mute / Bypass` e calibração `A4` (`432..445 Hz`).

### 9. Modo Live (`DSP-11`)
- Áudio em tempo real no PC (`48 kHz` / `64` samples) com seleção de cadeia (`Gate -> Comp -> SubOctaver`) e troca de parâmetros via terminal.

### 10. Protótipo de Interface (`UI-01` `[HITL]`) — Estilo Darkglass Anagram
- Simulador LVGL/SDL2 no PC exibindo visão geral do pedalboard + zoom realista do pedal selecionado com 3 knobs alinhados aos 3 Dials físicos da MK-300.

## Critérios Numéricos de Aceitação (`scripts/verify_dsp.py`)
Rodando sobre `fixtures/bass_test.wav` / `fixtures/bass_a1_55hz.wav` (48 kHz, mono, `f32`):
- **Integridade:** 0 ocorrências de `NaN`/`Inf`; pico máximo `<= 0.99`; RMS > `0.0001`.
- **Latência do `SubOctaver`:** `<= 3.0 ms` (medida no envelope).
- **Tracking `SubOctaver` (`Sub -1` em 100% wet):** razão `f0_wet / f0_dry` entre **0.48 e 0.52** (±4%).
- **Tracking `PitchShifter` (+12 semitons, 100% wet):** razão `f0_wet / f0_dry` entre **1.92 e 2.08**.
- **Performance (CPU):** `pc-harness bench --seconds 10` (480.000 amostras em blocos de 64) concluído em **< 200 ms** no PC.
